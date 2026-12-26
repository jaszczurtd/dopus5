/*

Directory Opus 5
AxRT (Linux) port: the size of what Copy will read, counted before it starts,
and of a file that another program writes

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#define _GNU_SOURCE
#include <ftw.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <time.h>
#include "linux_size_host.h"

/* The file systems whose directories cost a round trip each: Copy shows
   only what it has copied there */
static int remote_file_system(const char *path)
{
	static const unsigned long remote[] = {
		0x6969UL,	  /* NFS */
		0x517BUL,	  /* SMB */
		0xFF534D42UL, /* CIFS */
		0xFE534D42UL, /* SMB2 */
		0x65735546UL, /* FUSE (sshfs, GVfs) */
		0x01021997UL, /* 9P */
		0x00C36400UL, /* Ceph */
		0x5346414FUL, /* AFS */
		0x73757245UL, /* Coda */
	};
	struct statfs fs;
	unsigned int i;

	if (statfs(path, &fs))
		return 1;
	for (i = 0; i < sizeof(remote) / sizeof(remote[0]); i++)
		if ((unsigned long)fs.f_type == remote[i])
			return 1;
	return 0;
}

/* nftw() takes no data of the caller: the count of the thread */
static __thread unsigned long long count_bytes;
static __thread unsigned long count_left;

static int count_entry(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)path, (void)ftw;
	if (type == FTW_NS || type == FTW_DNR || !count_left)
		return 1;
	--count_left;
	if (type == FTW_F && S_ISREG(st->st_mode))
		count_bytes += (unsigned long long)st->st_size;
	return 0;
}

int sizehost_add(const char *path, unsigned long long *total, unsigned long *entries_left)
{
	int ok;

	if (remote_file_system(path))
		return 0;
	count_bytes = 0;
	count_left = *entries_left;
	ok = nftw(path, count_entry, 16, FTW_PHYS | FTW_MOUNT) == 0;
	*entries_left = count_left;
	if (ok)
		*total += count_bytes;
	return ok;
}

int sizehost_file(const char *path, unsigned long long *size, long long *modified)
{
	struct stat st;

	if (lstat(path, &st) || !S_ISREG(st.st_mode))
		return 0;
	*size = (unsigned long long)st.st_size;
	*modified = st.st_mtime;
	return 1;
}

long long sizehost_clock(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}
