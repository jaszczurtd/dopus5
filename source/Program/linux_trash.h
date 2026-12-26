/*

Directory Opus 5
AxRT (Linux) port: Delete into the Trash of the desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_TRASH_H
#define DOPUS_LINUX_TRASH_H

#ifdef DOPUS_AXRT
	#include "linux_trash_host.h"

// The trash of a file or drawer (a DOpus name), for the moves of a Delete;
// 0 when it has none: no host path (RAM Disk:), no trash on its file system
TrashPlace *linux_trash_for(const char *name);

// Moves name into the trash, an error requester of the function when that
// fails: 1 moved (or gone already), 0 skipped, -1 aborted
short linux_trash_move(FunctionHandle *handle, FunctionEntry *entry, const char *name, TrashPlace *place);

// The end of the moves of a Delete: the thread of the Trash checks the
// free space at once
void linux_trash_done(TrashPlace *place);

// The AmigaDOS error of an errno of the functions of the host here and of
// Copy (linux_copy_host.h); 0 for none and for a fault AmigaDOS has no
// code for
LONG linux_host_error(int err);

// The thread that keeps TRASH_MIN_FREE of each file system with a trash
// free and removes the files older than the age of the Environment, from
// the start of DOpus to its end
void linux_trash_start(void);
void linux_trash_stop(void);

// The age of the Environment changed: the thread checks the Trash at once
void linux_trash_retention(void);

	// The Trash of the desktop (an icon next to the disks)
	#define LINUX_TRASH_EMPTY 1
	#define LINUX_TRASH_FULL 2

// The DOpus path of the trash in the home directory (made when missing) and
// whether a trash of the user holds files: LINUX_TRASH_EMPTY or
// LINUX_TRASH_FULL; 0 when there is none (the path does not fit len)
short linux_trash_desktop(char *name, size_t len);

// From the task of the session every 2 s: TRUE when a trash filled or
// emptied since the last look (also at the first)
BOOL linux_trash_changed(void);

// Empty Trash of the icon: the thread of the Trash empties each trash
void linux_trash_empty(void);

// Trashes are being emptied: the desktop shows on its Trash how far that is
// (MAINCMD_TRASH_EMPTYING, linux_trash_progress())
void linux_trash_emptying(void);

// How far, per mille; -1 when none is being emptied
short linux_trash_progress(void);
#endif

#endif
