/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; linux_launch.c sees these functions through
 * linux_launch_host.h. A double-click on a file that no DOpus filetype claims
 * hands it to the Linux desktop: a program or script the user may run starts
 * as a Linux process, anything else goes to xdg-open, which starts the
 * program the desktop has for its type. AxRT programs are told apart from
 * Linux ones by the __startup_entry symbol that AxRT's LoadSeg() runs.
 */

#define _GNU_SOURCE /* posix_spawn_file_actions_addchdir_np, _addclosefrom_np, POSIX_SPAWN_SETSID */
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "linux_launch_host.h"

extern char **environ;

#if defined(__SANITIZE_THREAD__) || defined(__SANITIZE_ADDRESS__)
#define CHILD_DROPS_PRELOAD 1
#endif

#define HOST_PREFIX "DOPUS_HOST_"
#define HOST_PREFIX_LEN (sizeof(HOST_PREFIX) - 1)

/* Upper limit for the symbol tables read from one file */
#define ELF_TABLE_MAX (64 * 1024 * 1024)

/************************************ ELF files ***********************************/

/* Reads a table of the file into a new buffer; 0 when it does not fit */
static void *read_table(int fd, uint64_t offset, uint64_t size)
{
	void *buf;

	if (size == 0 || size > ELF_TABLE_MAX || offset > (uint64_t)INT64_MAX - size)
		return 0;
	if (!(buf = malloc(size)))
		return 0;
	if (pread(fd, buf, size, (off_t)offset) != (ssize_t)size)
	{
		free(buf);
		return 0;
	}
	return buf;
}

/* Does a dynamic symbol table of the file define __startup_entry? */
static int elf_has_startup_entry(int fd, const Elf64_Ehdr *eh)
{
	static const char want[] = "__startup_entry";
	Elf64_Shdr *sh;
	int found = 0;
	unsigned int i;

	if (eh->e_shentsize != sizeof(Elf64_Shdr) || eh->e_shnum == 0 ||
		!(sh = read_table(fd, eh->e_shoff, (uint64_t)eh->e_shnum * sizeof(Elf64_Shdr))))
		return 0;

	for (i = 0; i < eh->e_shnum && !found; i++)
	{
		Elf64_Sym *sym;
		char *str;
		uint64_t count, strsize, n;

		if (sh[i].sh_type != SHT_DYNSYM || sh[i].sh_entsize != sizeof(Elf64_Sym) || sh[i].sh_link >= eh->e_shnum)
			continue;
		strsize = sh[sh[i].sh_link].sh_size;
		if (!(sym = read_table(fd, sh[i].sh_offset, sh[i].sh_size)))
			continue;
		if (!(str = read_table(fd, sh[sh[i].sh_link].sh_offset, strsize)))
		{
			free(sym);
			continue;
		}
		count = sh[i].sh_size / sizeof(Elf64_Sym);
		for (n = 0; n < count; n++)
		{
			if (sym[n].st_shndx == SHN_UNDEF || sym[n].st_name >= strsize ||
				strsize - sym[n].st_name < sizeof(want))
				continue;
			if (!memcmp(str + sym[n].st_name, want, sizeof(want)))
			{
				found = 1;
				break;
			}
		}
		free(str);
		free(sym);
	}

	free(sh);
	return found;
}

/* Has the file a program interpreter, as Linux programs have and shared
   libraries do not? */
static int elf_has_interpreter(int fd, const Elf64_Ehdr *eh)
{
	Elf64_Phdr *ph;
	int found = 0;
	unsigned int i;

	if (eh->e_phentsize != sizeof(Elf64_Phdr) || eh->e_phnum == 0 ||
		!(ph = read_table(fd, eh->e_phoff, (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr))))
		return 0;
	for (i = 0; i < eh->e_phnum; i++)
		if (ph[i].p_type == PT_INTERP)
			found = 1;
	free(ph);
	return found;
}

/* Kind of an executable ELF file */
static int elf_kind(int fd)
{
	Elf64_Ehdr eh;

	if (pread(fd, &eh, sizeof(eh), 0) != (ssize_t)sizeof(eh) || eh.e_ident[EI_CLASS] != ELFCLASS64)
		return LAUNCH_DOCUMENT;
	if (elf_has_startup_entry(fd, &eh))
		return LAUNCH_AXRT;
	if (eh.e_type == ET_EXEC || (eh.e_type == ET_DYN && elf_has_interpreter(fd, &eh)))
		return LAUNCH_NATIVE;
	return LAUNCH_DOCUMENT;
}

int launchhost_kind(const char *path)
{
	unsigned char head[SELFMAG];
	struct stat st;
	int fd, kind = LAUNCH_DOCUMENT;

	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
		return LAUNCH_NONE;

	// Media such as FAT mark every file executable: only programs and
	// scripts run
	if (access(path, X_OK) != 0)
		return LAUNCH_DOCUMENT;
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return LAUNCH_DOCUMENT;
	if (pread(fd, head, sizeof(head), 0) == (ssize_t)sizeof(head))
	{
		if (head[0] == '#' && head[1] == '!')
			kind = LAUNCH_NATIVE;
		else if (!memcmp(head, ELFMAG, SELFMAG))
			kind = elf_kind(fd);
	}
	close(fd);
	return kind;
}

/********************************** Environment ***********************************/

/* Does entry ("NAME=value") set the variable name of length len? */
static int env_is(const char *entry, const char *name, size_t len)
{
	return !strncmp(entry, name, len) && entry[len] == '=';
}

/* Is the variable of entry kept in a DOPUS_HOST_ variable? */
static int env_saved(const char *entry)
{
	size_t len = strcspn(entry, "=");
	char **e;

	for (e = environ; *e; e++)
		if (!strncmp(*e, HOST_PREFIX, HOST_PREFIX_LEN) && env_is(*e + HOST_PREFIX_LEN, entry, len))
			return 1;
	return 0;
}

static int env_dropped(const char *entry)
{
#ifdef CHILD_DROPS_PRELOAD
	if (env_is(entry, "LD_PRELOAD", 10))
		return 1;
#endif
	return 0;
}

char **launchhost_environ(void)
{
	char **env, **e;
	size_t count = 0, n = 0;

	for (e = environ; *e; e++)
		count++;
	if (!(env = calloc(count + 1, sizeof(char *))))
		return 0;

	for (e = environ; *e; e++)
	{
		char *entry = *e, *copy;

		// A saved session value replaces the variable
		if (!strncmp(entry, HOST_PREFIX, HOST_PREFIX_LEN))
		{
			char *name = entry + HOST_PREFIX_LEN, *value = strchr(name, '=');

			if (!value || value == name || value[1] != '+')
				continue;
			if (!(copy = malloc(strlen(entry) - HOST_PREFIX_LEN)))
				goto fail;
			memcpy(copy, name, value - name + 1);
			strcpy(copy + (value - name) + 1, value + 2);
			if (env_dropped(copy))
			{
				free(copy);
				continue;
			}
			env[n++] = copy;
			continue;
		}
		if (env_saved(entry) || env_dropped(entry))
			continue;
		if (!(env[n++] = strdup(entry)))
			goto fail;
	}
	return env;

fail:
	launchhost_environ_free(env);
	return 0;
}

void launchhost_environ_free(char **env)
{
	char **e;

	if (!env)
		return;
	for (e = env; *e; e++)
		free(*e);
	free(env);
}

/************************************ Starting ************************************/

static void *reaper(void *arg)
{
	pid_t pid = (pid_t)(intptr_t)arg;
	int status;

	while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	return 0;
}

int launchhost_spawn(const char *dir, char *const argv[])
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	pthread_attr_t tattr;
	pthread_t thread;
	sigset_t none, all;
	char **env;
	pid_t pid;
	int err;

	if (!(env = launchhost_environ()))
		return ENOMEM;

	// A DOpus task may block signals; the program starts with none blocked,
	// default handlers and in its own session, so it outlives DOpus
	sigemptyset(&none);
	sigfillset(&all);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setsigmask(&attr, &none);
	posix_spawnattr_setsigdefault(&attr, &all);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSID);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
	// AxRT opens files without close-on-exec: the program must not keep the
	// files DOpus has open (a copy target, a medium to unmount)
	posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif
	if (dir && *dir)
		posix_spawn_file_actions_addchdir_np(&fa, dir);

	err = posix_spawnp(&pid, argv[0], &fa, &attr, argv, env);

	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	launchhost_environ_free(env);
	if (err)
		return err;

	// A thread collects the exit status, so that no zombie stays behind;
	// without the thread it stays until DOpus quits
	pthread_attr_init(&tattr);
	pthread_attr_setdetachstate(&tattr, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&tattr, 64 * 1024);
	(void)pthread_create(&thread, &tattr, reaper, (void *)(intptr_t)pid);
	pthread_attr_destroy(&tattr);
	return 0;
}
