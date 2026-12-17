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

// The thread that keeps TRASH_MIN_FREE of each file system with a trash
// free, from the start of DOpus to its end
void linux_trash_start(void);
void linux_trash_stop(void);
#endif

#endif
