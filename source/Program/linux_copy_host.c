/*

Directory Opus 5
AxRT (Linux) port: what Copy and Move find on the host, and the soft links
they copy

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_copy_host.h"

int copyhost_kind(const char *path)
{
	struct stat st;

	if (!lstat(path, &st))
		return S_ISLNK(st.st_mode) ? COPYHOST_LINK : COPYHOST_OTHER;
	return (errno == ENOENT || errno == ENOTDIR) ? COPYHOST_NONE : COPYHOST_UNKNOWN;
}

static int same_inode(const struct stat *a, const struct stat *b)
{
	return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

int copyhost_same(const char *source, const char *dest, int follow)
{
	struct stat from, to;

	if (lstat(source, &from) || (follow ? stat(dest, &to) : lstat(dest, &to)))
		return -1;
	return same_inode(&from, &to) || (S_ISLNK(from.st_mode) && !stat(source, &from) && same_inode(&from, &to));
}

int copyhost_copy_link(const char *source, const char *dest)
{
	/* The caller runs on the small stack of an AxRT task */
	char *target = malloc(PATH_MAX);
	ssize_t len;
	int err = 0;

	if (!target)
		return ENOMEM;
	if ((len = readlink(source, target, PATH_MAX)) < 0)
		err = errno;
	else if (len >= PATH_MAX)
		err = ENAMETOOLONG;
	else
	{
		target[len] = 0;
		if (symlink(target, dest))
			err = errno;
	}
	free(target);
	return err;
}
