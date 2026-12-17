/*

Directory Opus 5
AxRT (Linux) port: Delete into the Trash of the desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Delete moves the selected files and drawers whole into the trash of the
 * desktop (Program/linux_trash_host.c), where file managers show them and
 * can put them back; a file system without a trash of the user, RAM Disk:
 * (also on a directory of the host) and the Environment option for
 * permanent deletes keep the deletes of DOpus. Paths of the host live on the heap: a Delete runs in an AxRT task
 * with a small stack.
 */

#include "dopus.h"
#include "linux_trash.h"
#include "linux_launch.h"
#include "linux_places_host.h"

// Whether the host path is on RAM Disk:, which the runtime may put on a
// directory of the host (ram: room for its path)
static BOOL trash_on_ram(const char *host, char *ram)
{
	size_t len;

	if (!placeshost_ram_dir(ram, DOPUS_PATH_SIZE))
		return FALSE;
	len = strlen(ram);
	while (len > 1 && ram[len - 1] == '/')
		--len;
	return !strncmp(host, ram, len) && (host[len] == '/' || !host[len]);
}

TrashPlace *linux_trash_for(const char *name)
{
	TrashPlace *place;
	char *host;

	if (!(host = AllocVec(DOPUS_PATH_SIZE * 2, MEMF_ANY)))
		return 0;
	if ((place = AllocVec(sizeof(TrashPlace), MEMF_ANY)) &&
		(!linux_host_name(name, host, DOPUS_PATH_SIZE) || trash_on_ram(host, host + DOPUS_PATH_SIZE) ||
		 trashhost_find(host, place)))
	{
		FreeVec(place);
		place = 0;
	}
	FreeVec(host);
	return place;
}

// The AmigaDOS error of a fault of the host
static LONG trash_error(int fault)
{
	switch (fault)
	{
	case TRASH_FAULT_NOT_FOUND:
		return ERROR_OBJECT_NOT_FOUND;
	case TRASH_FAULT_PROTECTED:
		return ERROR_WRITE_PROTECTED;
	case TRASH_FAULT_READ_ONLY:
		return ERROR_DISK_WRITE_PROTECTED;
	case TRASH_FAULT_FULL:
		return ERROR_DISK_FULL;
	case TRASH_FAULT_IN_USE:
		return ERROR_OBJECT_IN_USE;
	case TRASH_FAULT_NAME:
		return ERROR_INVALID_COMPONENT_NAME;
	case TRASH_FAULT_DEVICE:
		return ERROR_RENAME_ACROSS_DEVICES;
	case TRASH_FAULT_MEMORY:
		return ERROR_NO_FREE_STORE;
	}
	return 0;
}

short linux_trash_move(FunctionHandle *handle, FunctionEntry *entry, const char *name, TrashPlace *place)
{
	char *host;
	short ret;

	if (!(host = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)))
		return function_error(handle, entry->name, MSG_TRASHING, ERROR_NO_FREE_STORE) == -1 ? -1 : 0;
	for (;;)
	{
		int fault = linux_host_name(name, host, DOPUS_PATH_SIZE) ? trashhost_fault(trashhost_trash(host, place, 0))
																 : TRASH_FAULT_NAME;

		// Gone already: as a delete of a file that is not there
		if (fault == TRASH_FAULT_NONE || fault == TRASH_FAULT_NOT_FOUND)
		{
			ret = 1;
			break;
		}

		// Try again, skip or abort
		if ((ret = function_error(handle, entry->name, MSG_TRASHING, trash_error(fault))) != 1)
			break;
	}
	FreeVec(host);
	return ret;
}

void linux_trash_done(TrashPlace *place)
{
	if (place)
	{
		FreeVec(place);
		trashhost_watch_kick();
	}
}

void linux_trash_start(void)
{
	trashhost_watch_start(TRASH_MIN_FREE, TRASH_CHECK_INTERVAL, 0);
}

void linux_trash_stop(void)
{
	trashhost_watch_stop();
}
