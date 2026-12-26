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
	case TRASH_FAULT_EXISTS:
		return ERROR_OBJECT_EXISTS;
	}
	return 0;
}

LONG linux_host_error(int err)
{
	return trash_error(trashhost_fault(err));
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

// The age at which files leave the Trash, in seconds; 0: they stay
static long trash_max_age(void)
{
	CFG_ENVR *env = environment->env;

	if (env->env_flags & ENVF_LINUX_TRASH_KEEP)
		return 0;
	return (long)(env->env_trash_days ? env->env_trash_days : ENV_TRASH_DAYS) * 24 * 60 * 60;
}

void linux_trash_start(void)
{
	trashhost_watch_max_age(trash_max_age());
	trashhost_watch_start(TRASH_MIN_FREE, TRASH_CHECK_INTERVAL, TRASH_FIRST_DELAY, 0);
}

void linux_trash_retention(void)
{
	trashhost_watch_max_age(trash_max_age());
}

void linux_trash_stop(void)
{
	trashhost_watch_stop();
}

// The trashes as their threads saw them: the tasks of DOpus do not look
// into them
static short trash_state(void)
{
	return trashhost_watch_used(TRASH_ALL, NULL, 0) ? LINUX_TRASH_FULL : LINUX_TRASH_EMPTY;
}

short linux_trash_desktop(char *name, size_t len)
{
	char *host = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY);
	short state = 0;

	if (host && !trashhost_home_make(host, DOPUS_PATH_SIZE) && linux_root_path(name, len, host))
		state = trash_state();
	FreeVec(host);
	return state;
}

BOOL linux_trash_changed(void)
{
	static short seen;
	short state = trash_state();

	if (state == seen)
		return FALSE;
	seen = state;
	return TRUE;
}

void linux_trash_empty(void)
{
	trashhost_watch_empty();
	linux_trash_emptying();
}

void linux_trash_emptying(void)
{
	IPC_Command(&main_ipc, MAINCMD_TRASH_EMPTYING, 0, 0, 0, 0);
}

short linux_trash_progress(void)
{
	return trashhost_empty_progress();
}
