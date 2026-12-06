/* Directory Opus 5, AROS Public License version 1.1. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "linux_icon_temp.h"

void icon_cache_mkdirs(const char *path)
{
	char tmp[PATH_MAX], *p;

	if (path[0] != '/' || strlen(path) >= sizeof(tmp))
		return;
	strcpy(tmp, path);
	for (p = tmp + 1; *p; p++)
		if (*p == '/')
		{
			*p = 0;
			mkdir(tmp, 0700);
			*p = '/';
		}
	mkdir(tmp, 0700);
}

char *icon_temp_create(const char *directory, const char *kind)
{
	static _Atomic unsigned long serial;
	if (directory[0] != '/')
		return NULL;
	/* icon.library's in-memory cache uses the name even after unlink.
	   Never reuse a transfer name while this process is running. */
	for (;;)
	{
		char *path;
		if (asprintf(&path, "%s/%s-p%ld-%lu.info", directory, kind, (long)getpid(), ++serial) < 0)
			return NULL;
		int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
		if (fd >= 0)
		{
			close(fd);
			return path;
		}
		int error = errno;
		free(path);
		if (error != EEXIST)
			return NULL;
	}
}

/* Reap transfers left by a dead DOpus, including the old render-counter-pid
   form. Old shared content-addressed previews may still serve an older build. */
void icon_temp_prune(const char *directory, const char *kind, int include_self)
{
	DIR *dir = directory[0] == '/' ? opendir(directory) : NULL;
	if (!dir)
		return;
	size_t prefix = strlen(kind);
	struct dirent *entry;
	time_t now = time(NULL);
	while ((entry = readdir(dir)))
	{
		const char *name = entry->d_name;
		if (strncmp(name, kind, prefix) || name[prefix] != '-')
			continue;
		const char *p = name + prefix + 1;
		struct stat st;
		if (fstatat(dirfd(dir), name, &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode) || st.st_uid != geteuid())
			continue;
		if (!strcmp(kind, "preview") && strspn(p, "0123456789abcdef") == 64 && !strcmp(p + 64, ".info"))
		{
			if (difftime(now, st.st_mtime) > 30 * 86400)
				unlinkat(dirfd(dir), name, 0);
			continue;
		}
		char *end;
		long owner;
		if (p[0] == 'p' && p[1] >= '1' && p[1] <= '9')
		{
			owner = strtol(p + 1, &end, 10);
			if (*end != '-' || end[1] < '0' || end[1] > '9' || strcmp(end + 1 + strspn(end + 1, "0123456789"), ".info"))
				continue;
		}
		else if (!strcmp(kind, "render"))
		{
			size_t digits = strspn(p, "0123456789");
			if (!digits || p[digits] != '-' || p[digits + 1] < '1' || p[digits + 1] > '9')
				continue;
			owner = strtol(p + digits + 1, &end, 10);
			if (strcmp(end, ".info"))
				continue;
		}
		else
			continue;
		if ((include_self && owner == getpid()) ||
			(owner > 0 && owner <= INT_MAX && kill((pid_t)owner, 0) < 0 && errno == ESRCH))
			unlinkat(dirfd(dir), name, 0);
	}
	closedir(dir);
}
