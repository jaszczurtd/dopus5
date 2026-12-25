/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

#ifndef DOPUS_CLEANUP_PATHS_H
#define DOPUS_CLEANUP_PATHS_H

// Is the volume or device of the path in the DOS list (flags LDF_VOLUMES or
// LDF_DEVICES)? The list stays locked only for the search: a packet to a
// handler under the lock would wait for a handler that needs the list itself
// (a disk change)
static BOOL cleanup_mounted(const char *path, ULONG flags)
{
	struct DosList *dos;
	char name[40], *ptr;
	BOOL found;

	stccpy(name, path, 39);
	if ((ptr = strchr(name, ':')))
		*ptr = 0;
	dos = LockDosList(flags | LDF_READ);
	found = FindDosEntry(dos, name, flags) != 0;
	UnLockDosList(flags | LDF_READ);
	return found;
}

// A record of something on a mounted volume or device that is not there any
// more
static BOOL cleanup_stale(const char *path, ULONG flags)
{
	BPTR lock;
	LONG error;

	if (!cleanup_mounted(path, flags))
		return FALSE;
	if ((lock = Lock((STRPTR)path, ACCESS_READ)))
	{
		UnLock(lock);
		return FALSE;
	}

	// A lock may also fail for lack of access, or when the volume went away.
	error = IoErr();
	return (error == ERROR_OBJECT_NOT_FOUND || error == ERROR_DIR_NOT_FOUND) && cleanup_mounted(path, flags);
}

#endif
