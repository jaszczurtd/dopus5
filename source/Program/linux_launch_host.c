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
 * Linux ones by the __startup_entry symbol that AxRT's LoadSeg() runs. A
 * Windows program (a PE executable) goes to Wine when it is installed.
 */

#define _GNU_SOURCE /* posix_spawn_file_actions_addchdir_np, _addclosefrom_np, POSIX_SPAWN_SETSID */
#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <dos/hostnames.h>
#include "linux_launch_host.h"
#include "../Library/linux_host_env.h"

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

/********************************* Windows programs *******************************/

/* Little-endian fields of a PE file */
static unsigned int pe_word(const unsigned char *p)
{
	return p[0] | (p[1] << 8);
}

static uint32_t pe_long(const unsigned char *p)
{
	return (uint32_t)pe_word(p) | ((uint32_t)pe_word(p + 2) << 16);
}

/* Is the file a Windows program: a PE image marked executable, not a DLL,
   for the GUI or console subsystem (no driver, EFI or DOS program)? */
static int pe_windows_program(int fd)
{
	/* "PE\0\0", the COFF header (20 bytes), then the optional header up to
	   its Subsystem field (offset 68, the same in PE32 and PE32+) */
	unsigned char dos[64], pe[4 + 20 + 70];
	unsigned int characteristics, optional, magic, subsystem;
	uint32_t offset;

	if (pread(fd, dos, sizeof(dos), 0) != (ssize_t)sizeof(dos) || dos[0] != 'M' || dos[1] != 'Z')
		return 0;
	offset = pe_long(dos + 0x3c);
	if (offset < sizeof(dos) || pread(fd, pe, sizeof(pe), (off_t)offset) != (ssize_t)sizeof(pe) ||
		memcmp(pe, "PE\0\0", 4))
		return 0;
	characteristics = pe_word(pe + 4 + 18);
	optional = pe_word(pe + 4 + 16);
	magic = pe_word(pe + 24);
	subsystem = pe_word(pe + 24 + 68);
	return (characteristics & 0x0002) && !(characteristics & 0x2000) && optional >= 70 &&
		   (magic == 0x10b || magic == 0x20b) && (subsystem == 2 || subsystem == 3);
}

int launchhost_kind(const char *path)
{
	unsigned char head[SELFMAG];
	struct stat st;
	int fd, kind = LAUNCH_DOCUMENT;

	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
		return LAUNCH_NONE;
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return LAUNCH_DOCUMENT;

	// Windows does not use the execute bit: its programs count without it.
	// Media such as FAT mark every file executable: only programs and
	// scripts run
	if (pe_windows_program(fd))
		kind = LAUNCH_WINDOWS;
	else if (access(path, X_OK) == 0 && pread(fd, head, sizeof(head), 0) == (ssize_t)sizeof(head))
	{
		if (head[0] == '#' && head[1] == '!')
			kind = LAUNCH_NATIVE;
		else if (!memcmp(head, ELFMAG, SELFMAG))
			kind = elf_kind(fd);
	}
	close(fd);
	return kind;
}

int launchhost_has_program(const char *name)
{
	/* The search of posix_spawnp(): PATH of DOpus, glibc's default without it */
	const char *dirs = getenv("PATH"), *dir, *end;
	char file[PATH_MAX];
	struct stat st;

	if (!dirs || !*dirs)
		dirs = "/bin:/usr/bin";
	for (dir = dirs;; dir = end + 1)
	{
		int len;

		end = strchrnul(dir, ':');
		len = (int)(end - dir);

		/* An empty entry is the current directory */
		if (snprintf(file, sizeof(file), "%.*s/%s", len ? len : 1, len ? dir : ".", name) < (int)sizeof(file) &&
			stat(file, &st) == 0 && S_ISREG(st.st_mode) && access(file, X_OK) == 0)
			return 1;
		if (!*end)
			return 0;
	}
}

/************************************ Starting ************************************/

/* 0 when there is the program posix_spawnp() starts by name in dir, else an
   errno: a program of the user found missing before the programs that go in
   front of it (hostenv_user_argv()) start */
static int program_error(const char *dir, const char *name)
{
	char file[PATH_MAX];

	if (!strchr(name, '/'))
		return launchhost_has_program(name) ? 0 : ENOENT;
	if (name[0] != '/' && dir && *dir)
	{
		if (snprintf(file, sizeof(file), "%s/%s", dir, name) >= (int)sizeof(file))
			return ENAMETOOLONG;
		name = file;
	}
	return access(name, X_OK) == 0 ? 0 : errno;
}

/* The command line and environment of a program: for the user (user), as
   the session would run it; for a helper, as DOpus runs. 0 or an errno */
static int command_for(const char *dir, char *const argv[], char *const vars[], int user, char ***run, char ***env)
{
	int err;

	*run = (char **)argv;
	*env = 0;
	if (!user)
		return (*env = hostenv_with(vars)) ? 0 : ENOMEM;
	if (!(*run = hostenv_user_argv(argv)))
		return ENOMEM;
	if (*run != argv && (err = program_error(dir, argv[0])))
		return err;
	return (*env = hostenv_user_env(vars)) ? 0 : ENOMEM;
}

/* launchhost_spawn() with vars set in the environment of the program, for
   the user or for DOpus (user 0: a helper); with wait, returns when the
   program has ended */
static int spawn_env(const char *dir, char *const argv[], char *const vars[], int user, int wait, int *exit_ok)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	sigset_t none, all;
	char **run, **env;
	pid_t pid;
	int err;

	if ((err = command_for(dir, argv, vars, user, &run, &env)))
	{
		if (run != argv)
			free(run);
		hostenv_free(env);
		return err;
	}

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

	err = posix_spawnp(&pid, run[0], &fa, &attr, run, env);

	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	if (run != argv)
		free(run);
	hostenv_free(env);
	if (err)
		return err;
	if (wait)
	{
		int status;
		pid_t waited;

		do
			waited = waitpid(pid, &status, 0);
		while (waited < 0 && errno == EINTR);
		if (exit_ok)
			*exit_ok = waited == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
		return 0;
	}

	// A thread collects the exit status, so that no zombie stays behind;
	// without the thread it stays until DOpus quits
	hostenv_reap(pid);
	return 0;
}

int launchhost_spawn_wait(const char *dir, char *const argv[], int *exit_ok)
{
	*exit_ok = 0;
	return spawn_env(dir, argv, 0, 1, 1, exit_ok);
}

int launchhost_missing(int err)
{
	return err == ENOENT;
}

int launchhost_spawn(const char *dir, char *const argv[])
{
	return spawn_env(dir, argv, 0, 1, 0, 0);
}

int launchhost_spawn_helper(const char *dir, char *const argv[])
{
	return spawn_env(dir, argv, 0, 0, 0, 0);
}

/************************************ Shell and terminal ************************************/

// Directory for a command: the given one, else the home directory
static const char *start_dir(const char *dir)
{
	const char *home;

	if (dir && *dir)
		return dir;
	return ((home = getenv("HOME")) && *home) ? home : "/";
}

// Is the program in PATH and executable? full receives its path
static int in_path(const char *name, char *full, size_t len)
{
	const char *path = getenv("PATH"), *p, *end;

	for (p = (path && *path) ? path : "/usr/local/bin:/usr/bin:/bin"; *p; p = end + (*end ? 1 : 0))
	{
		size_t n;

		end = strchr(p, ':');
		if (!end)
			end = p + strlen(p);
		n = (size_t)(end - p);
		if (n && n + 1 + strlen(name) < len)
		{
			memcpy(full, p, n);
			full[n] = '/';
			strcpy(full + n + 1, name);
			if (access(full, X_OK) == 0)
				return 1;
		}
	}
	return 0;
}

// The terminal of the desktop: x-terminal-emulator, which Debian-based
// systems (Ubuntu, Mint) point to the terminal of the desktop, then
// xdg-terminal-exec, then known terminals. 0 when there is none
static const char *terminal_program(char *full, size_t len)
{
	static const char *const names[] = {"x-terminal-emulator",
										"xdg-terminal-exec",
										"mate-terminal",
										"gnome-terminal",
										"xfce4-terminal",
										"konsole",
										"lxterminal",
										"xterm",
										0};
	int i;

	for (i = 0; names[i]; i++)
		if (in_path(names[i], full, len))
			return names[i];
	return 0;
}

// argv[0..n-1], then args (0, or a list ending with 0); free() the result
static char **with_args(char *const head[], int n, char *const args[])
{
	char **argv;
	int count = 0, i;

	while (args && args[count])
		count++;
	if (!(argv = malloc(sizeof(char *) * (n + count + 1))))
		return 0;
	for (i = 0; i < n; i++)
		argv[i] = head[i];
	if (count)
		memcpy(argv + i, args, sizeof(char *) * count);
	argv[n + count] = 0;
	return argv;
}

int launchhost_shell(const char *dir, const char *command, char *const args[], char *const vars[])
{
	char *const head[] = {"/bin/sh", "-c", (char *)command, "sh"};
	char **argv;
	int err;

	if (!(argv = with_args(head, 4, args)))
		return ENOMEM;
	err = spawn_env(start_dir(dir), argv, vars, 1, 0, 0);
	free(argv);
	return err;
}

/* The terminal with a command (or a shell without one): program, the
   terminal of the settings ("<program> <option that runs a command>", e.g.
   "xterm -e"; 0, "" or "CON:" for the terminal of the desktop). With
   keep_open it shows the exit status and stays open until Enter is pressed,
   with wait it returns when the terminal program has ended */
static int terminal_run(const char *program,
						const char *dir,
						const char *command,
						char *const args[],
						char *const vars[],
						int keep_open,
						int wait)
{
	// The command line runs in a shell of its own, so that the end runs
	// also when the line has a syntax error
	static char keep[] =
		"l=$1; shift; /bin/sh -c \"$l\" sh \"$@\"; status=$?; echo; "
		"printf '[%d] Press Enter to close ' \"$status\"; read _";
	static char run[] = "l=$1; shift; exec /bin/sh -c \"$l\" sh \"$@\"";
	// (the setting has at most 79 characters: 40 words; the command adds 6)
	char full[1024], *copy = 0, *word, *save, *head[48], **argv;
	const char *name = 0;
	int i = 0, n = 0, err;

	if (program && *program && strcasecmp(program, "CON:"))
	{
		// The words of the settings; without a command, not the option that
		// runs one
		if (!(copy = strdup(program)))
			return ENOMEM;
		for (word = strtok_r(copy, " \t", &save); word && n < 40; word = strtok_r(0, " \t", &save))
			head[n++] = word;
		if (!(command && *command) && n > 1 && head[n - 1][0] == '-')
			n--;
		i = n;
	}
	if (!i)
	{
		if (!(name = terminal_program(full, sizeof(full))))
		{
			free(copy);
			return ENOENT;
		}
		head[i++] = full;
	}
	if (command && *command)
	{
		// How each terminal of the desktop takes a command with arguments
		if (name && !strcmp(name, "gnome-terminal"))
			head[i++] = "--";
		else if (name && (!strcmp(name, "xfce4-terminal") || !strcmp(name, "mate-terminal")))
			head[i++] = "-x";
		else if (name && strcmp(name, "xdg-terminal-exec"))
			head[i++] = "-e";
		head[i++] = "/bin/sh";
		head[i++] = "-c";
		head[i++] = (keep_open) ? keep : run;
		head[i++] = "sh";
		head[i++] = (char *)command;
	}
	else
		args = 0;
	if (!(argv = with_args(head, i, args)))
		err = ENOMEM;
	else
	{
		err = spawn_env(start_dir(dir), argv, vars, 1, wait, 0);
		free(argv);
	}
	free(copy);
	return err;
}

int launchhost_terminal(const char *program,
						const char *dir,
						const char *command,
						char *const args[],
						char *const vars[],
						int keep_open)
{
	return terminal_run(program, dir, command, args, vars, keep_open, 0);
}

int launchhost_script(const char *program,
					  const char *script,
					  char *const vars[],
					  int terminal,
					  int keep_open,
					  int wait)
{
	char *line, *argv[] = {"/bin/sh", (char *)script, 0};
	const char *p;
	size_t n = 0;
	int err;

	if (!terminal)
		return spawn_env(0, argv, vars, 1, wait, 0);

	// "/bin/sh '<script>'" for the terminal's shell, the name quoted
	for (p = script; *p; p++)
		n += (*p == '\'') ? 4 : 1;
	if (!(line = malloc(n + 12)))
		return ENOMEM;
	strcpy(line, "/bin/sh '");
	for (p = script, n = strlen(line); *p; p++)
	{
		if (*p == '\'')
		{
			memcpy(line + n, "'\\''", 4);
			n += 4;
		}
		else
			line[n++] = *p;
	}
	strcpy(line + n, "'");
	err = terminal_run(program, 0, line, 0, vars, keep_open, wait);
	free(line);
	return err;
}

int launchhost_full_name(const char *dir, const char *cut, long position, char *out, int size)
{
	size_t n = strlen(cut);
	struct dirent *d;
	DIR *dp;
	// names as AmigaDOS has them, each ':' as U+F03A
	char amiga[NAME_MAX * HOSTNAME_COLON_SIZE + 1], match[sizeof(amiga)];
	int found = -1;

	if (!n || !(dp = opendir(dir)))
		return -1;
	errno = 0;
	while ((d = readdir(dp)))
	{
		size_t len = HostNameToAmiga(amiga, sizeof(amiga), d->d_name);

		if (len < n || strncmp(amiga, cut, n) != 0)
			continue;
		if (position && telldir(dp) != position)
			continue;
		if (found >= 0 || size <= 0)
		{
			found = -1;
			break;
		}
		// Longer than out with its ':' as three bytes each: the entry keeps
		// its cut name, which the handler takes back to the whole name
		if (len >= sizeof(amiga) || len >= (size_t)size)
			found = 0;
		else
		{
			memcpy(match, amiga, len + 1);
			found = len != n;
		}
		if (position)
			break;
	}
	if (!d && errno)
		found = -1;
	closedir(dp);
	if (found > 0)
		strcpy(out, match);
	return found;
}

int launchhost_directory_exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
