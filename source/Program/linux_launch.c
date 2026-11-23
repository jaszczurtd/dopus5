/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A double-click on a file that no DOpus filetype claims opens it the way a
 * Linux file manager does (linux_launch_host.c): a program or script the
 * user may run starts as a Linux process in the file's drawer, a document
 * goes to the desktop's program for its type. "Run" on a Linux program does
 * the same instead of LoadSeg(), which only loads AxRT programs.
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_launch_host.h"

#define LAUNCH_PATH_LEN 1024

BOOL linux_host_path(const char *name, char *out, LONG len)
{
	char *buf;
	BPTR lock;
	BOOL ok = FALSE;

	if (!(buf = AllocVec(LAUNCH_PATH_LEN, 0)))
		return FALSE;

	// The Linux root is the volume ROOT:; assigns resolve to it
	if ((lock = Lock((STRPTR)name, ACCESS_READ)))
	{
		if (NameFromLock(lock, buf, LAUNCH_PATH_LEN) && !strnicmp(buf, "ROOT:", 5) &&
			strlen(buf + 5) + 2 <= (size_t)len)
		{
			out[0] = '/';
			strcpy(out + 1, buf + 5);
			ok = TRUE;
		}
		UnLock(lock);
	}

	FreeVec(buf);
	return ok;
}

// Starts a Linux program in the drawer of the file, or xdg-open on it
static BOOL linux_launch(const char *name, BOOL documents)
{
	char *path, *dir, *slash;
	char *argv[3];
	int kind;
	BOOL ok = FALSE;

	if (!(path = AllocVec(LAUNCH_PATH_LEN * 2, 0)))
		return FALSE;
	dir = path + LAUNCH_PATH_LEN;

	if (linux_host_path(name, path, LAUNCH_PATH_LEN))
	{
		// Drawer of the file ("/" for a file in the root)
		strcpy(dir, path);
		if ((slash = strrchr(dir, '/')))
			slash[(slash == dir) ? 1 : 0] = 0;

		kind = launchhost_kind(path);
		if (kind == LAUNCH_NATIVE)
		{
			argv[0] = path;
			argv[1] = 0;
			ok = (launchhost_spawn(dir, argv) == 0);
		}
		else if (kind == LAUNCH_DOCUMENT && documents)
		{
			argv[0] = "xdg-open";
			argv[1] = path;
			argv[2] = 0;
			ok = (launchhost_spawn(dir, argv) == 0);
		}
	}

	FreeVec(path);
	return ok;
}

BOOL linux_open_file(const char *name)
{
	return linux_launch(name, TRUE);
}

BOOL linux_run_native(const char *name)
{
	return linux_launch(name, FALSE);
}
