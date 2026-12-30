/*

Directory Opus 5
AxRT (Linux) port: names on the Linux file system as Copy and Move see them

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * The runtime finds a name in any case (Lock(), Open() of an existing file)
 * and follows a soft link wherever it is, as AmigaDOS does. Linux keeps
 * Makefile and makefile apart, and a link is an object of its own that may
 * lead nowhere. Copy asks the host what is at a name and copies a link as
 * a link. Paths of the host live on the heap: functions run in AxRT tasks
 * with small stacks.
 */

#include "dopus.h"
#include "linux_copy.h"
#include "linux_launch.h"
#include "linux_trash.h"

int linux_name_kind(const char *name)
{
	char *host = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY);
	int kind = COPYHOST_UNKNOWN;

	if (host && linux_host_name(name, host, DOPUS_PATH_SIZE))
		kind = copyhost_kind(host);
	FreeVec(host);
	return kind;
}

// The host paths of two names, that of dest DOPUS_PATH_SIZE bytes after that
// of source; 0 with IoErr() on failure. Free with FreeVec()
static char *host_names(const char *source, const char *dest)
{
	char *host = AllocVec(DOPUS_PATH_SIZE * 2, MEMF_ANY);

	if (!host)
		SetIoErr(ERROR_NO_FREE_STORE);
	else if (!linux_host_name(source, host, DOPUS_PATH_SIZE) ||
			 !linux_host_name(dest, host + DOPUS_PATH_SIZE, DOPUS_PATH_SIZE))
	{
		FreeVec(host);
		host = 0;
		SetIoErr(ERROR_OBJECT_NOT_FOUND);
	}
	return host;
}

int linux_same_object(const char *source, const char *dest, BOOL follow)
{
	char *host = host_names(source, dest);
	int same;

	if (!host)
		return -1;
	same = copyhost_same(host, host + DOPUS_PATH_SIZE, follow);
	FreeVec(host);
	return same;
}

BOOL linux_copy_link(const char *source, const char *dest)
{
	char *host = host_names(source, dest);
	int err;

	if (!host)
		return FALSE;
	err = copyhost_copy_link(host, host + DOPUS_PATH_SIZE);
	FreeVec(host);
	if (err)
		SetIoErr(linux_host_error(err));
	return !err;
}

LONG linux_examine_child(BPTR lock,
						 const char *dir_name,
						 const char *leaf,
						 struct FileInfoBlock *fib,
						 char *full,
						 BOOL exact)
{
	struct FileInfoBlock *scan = AllocDosObject(DOS_FIB, 0);
	char *whole = AllocVec(MAX_FILENAME_LEN, MEMF_ANY);
	BOOL found = FALSE;
	LONG error;

	if (!scan || !whole)
		error = ERROR_NO_FREE_STORE;
	else if (!Examine(lock, scan))
		error = IoErr();
	else
	{
		error = ERROR_OBJECT_NOT_FOUND;
		for (;;)
		{
			if (!ExNext(lock, scan))
			{
				LONG end = IoErr();
				if (end != ERROR_NO_MORE_ENTRIES)
					error = end;
				break;
			}
			char *name = (char *)scan->fib_FileName;
			if (strnicmp(name, leaf, strlen(name)))
				continue;
			int match = linux_full_name(lock, dir_name, name, scan->fib_DiskKey, whole, MAX_FILENAME_LEN);
			if (match < 0)
			{
				error = ERROR_OBJECT_NOT_FOUND;
				break;
			}
			if (match)
				name = whole;
			if (stricmp(name, leaf))
				continue;

			// Prefer the exact spelling, otherwise accept one case-insensitive match.
			BOOL same = !strcmp(name, leaf);
			if (!same && exact)
				continue;
			error = !same && found ? ERROR_OBJECT_NOT_FOUND : 0;
			found = TRUE;
			*fib = *scan;
			strcpy(full, name);
			if (same)
				break;
		}
	}
	FreeVec(whole);
	if (scan)
		FreeDosObject(DOS_FIB, scan);
	return (error || found) ? error : ERROR_OBJECT_NOT_FOUND;
}

BOOL linux_examine_name(const char *name, struct FileInfoBlock *fib, BPTR *parent)
{
	char *dir = AllocVec(DOPUS_PATH_SIZE + MAX_FILENAME_LEN * 2, MEMF_ANY), *leaf;
	BOOL ok = FALSE;
	BPTR lock;

	if (dir && strlen(name) < DOPUS_PATH_SIZE)
	{
		char *own = dir + DOPUS_PATH_SIZE, *full = own + MAX_FILENAME_LEN;

		strcpy(dir, name);
		leaf = FilePart(dir);
		if (*leaf && strlen(leaf) < MAX_FILENAME_LEN)
		{
			strcpy(own, leaf);
			*leaf = 0;
			if ((lock = Lock(dir, ACCESS_READ)))
			{
				LONG error = linux_examine_child(lock, dir, own, fib, full, TRUE);

				if ((ok = !error) && parent)
					*parent = lock;
				else
					UnLock(lock);
				SetIoErr(error);
			}
		}
		else
			SetIoErr(ERROR_INVALID_COMPONENT_NAME);
	}
	else
		SetIoErr(dir ? ERROR_LINE_TOO_LONG : ERROR_NO_FREE_STORE);
	FreeVec(dir);
	return ok;
}
