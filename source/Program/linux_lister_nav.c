/*

Directory Opus 5
AxRT (Linux) port: Back and Forward of a lister

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

The lister keeps the directories it showed, as a browser does: Back goes
to the one before the current one, Forward to the one after it, and a
directory opened otherwise drops those after the current one. The function
that reads a directory adds it (lister_add_history()) from its own process,
so the list is under the lock of the path history.

*/

#include "dopus.h"
#include "linux_lister_nav.h"

static void nav_drop(Lister *lister, short from)
{
	while (lister->nav_count > from)
	{
		FreeVec(lister->nav_path[--lister->nav_count]);
		lister->nav_path[lister->nav_count] = 0;
	}
}

void lister_nav_visit(Lister *lister, const char *path)
{
	char *copy;

	if (!lister->path_history || !path || !*path)
		return;
	LockAttList(lister->path_history, TRUE);
	if (!lister->nav_count || stricmp(lister->nav_path[lister->nav_pos], path) != 0)
	{
		// The directories after the current one go
		nav_drop(lister, lister->nav_count ? lister->nav_pos + 1 : 0);

		// A full list loses its oldest directory
		if (lister->nav_count == LISTER_NAV_MAX)
		{
			FreeVec(lister->nav_path[0]);
			memmove(lister->nav_path, lister->nav_path + 1, (LISTER_NAV_MAX - 1) * sizeof(lister->nav_path[0]));
			lister->nav_path[--lister->nav_count] = 0;
		}
		if ((copy = AllocVec(strlen(path) + 1, MEMF_ANY)))
		{
			strcpy(copy, path);
			lister->nav_path[lister->nav_count] = copy;
			lister->nav_pos = lister->nav_count++;
		}
	}
	UnlockAttList(lister->path_history);
}

BOOL lister_nav_can(Lister *lister, short step)
{
	BOOL can;

	if (!lister->path_history)
		return FALSE;
	LockAttList(lister->path_history, FALSE);
	can = lister->nav_count && lister->nav_pos + step >= 0 && lister->nav_pos + step < lister->nav_count;
	UnlockAttList(lister->path_history);
	return can;
}

BOOL lister_nav_go(Lister *lister, short step)
{
	char *path = 0;

	// Not while the lister is busy, nor in a lister of a handler (FTP)
	if ((lister->flags & LISTERF_LOCK) || lister->cur_buffer->buf_CustomHandler[0] || !lister_nav_can(lister, step))
		return FALSE;

	// The current directory moves first: reading the other one adds nothing
	LockAttList(lister->path_history, TRUE);
	if (lister->nav_pos + step >= 0 && lister->nav_pos + step < lister->nav_count &&
		(path = AllocVec(strlen(lister->nav_path[lister->nav_pos + step]) + 1, MEMF_ANY)))
	{
		lister->nav_pos += step;
		strcpy(path, lister->nav_path[lister->nav_pos]);
	}
	UnlockAttList(lister->path_history);
	if (!path)
		return FALSE;
	read_directory(lister, path, GETDIRF_CANCHECKBUFS | GETDIRF_CANMOVEEMPTY);
	FreeVec(path);
	return TRUE;
}

void lister_nav_free(Lister *lister)
{
	nav_drop(lister, 0);
	lister->nav_pos = 0;
}
