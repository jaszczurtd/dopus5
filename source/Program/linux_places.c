/*

Directory Opus 5
AxRT (Linux) port: places of the Linux desktop as assigns

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * On AxRT the devices (EMU:, RAM:) and assigns (C:, LIBS:, DEVS: ...) of the
 * runtime are internal names that mean nothing to a Linux user. The device
 * list shows instead what a Linux file manager shows: the volumes on the
 * Linux file system, the home directory, the XDG user directories (Desktop,
 * Documents ... under their localised names) and the mounted removable media.
 * The volumes on the Linux file system are those of emul-handler: ROOT: and
 * RAM Disk:, which the runtime puts on a directory in the memory of Linux,
 * shared by the AxRT programs of the user. When the runtime could not use
 * that directory, RAM Disk: is memory of this process that no Linux program
 * sees, and stays hidden. The XDG directories and the media are made assigns
 * here, so that the rest of DOpus can use them like any other device:
 * non-binding assigns, which keep no directory open.
 */

#include "dopus.h"
#include "linux_places.h"
#include <dopus/linux_mounts.h>
#include "linux_places_host.h"
#include "linux_launch.h"

#define MAX_PLACES 32
#define MAX_HOST_PORTS 8
#define PLACE_NAME_LEN PLACES_NAME_LEN
#define PLACE_PATH_LEN 512

typedef struct
{
	char name[PLACE_NAME_LEN];
	char path[PLACE_PATH_LEN];
	BOOL media;
} Place;

// places_lock guards the table of our names for readers that may hold the
// DOS list (the device list); it is never held while the DOS list is taken.
// places_sync_lock keeps one synchronisation at a time, around the assigns.
static struct SignalSemaphore places_lock, places_sync_lock;
static BOOL places_ready;
static char places_ours[MAX_PLACES][PLACE_NAME_LEN];
static BOOL places_ours_media[MAX_PLACES];
static short places_count;
static struct MsgPort *places_host_ports[MAX_HOST_PORTS];  // Handlers of the Linux file system
static short places_host_count;

void places_init(void)
{
	if (!places_ready)
	{
		char dir[512];

		InitSemaphore(&places_lock);
		InitSemaphore(&places_sync_lock);
		places_ready = TRUE;

		// The directory of the host the runtime puts RAM Disk: on, for
		// <dopus/linux_mounts.h> (the device list, the Disk Info module)
		if (placeshost_ram_dir(dir, sizeof(dir)))
			SetVar("dopus/LinuxRamDisk", dir, -1, GVF_GLOBAL_ONLY);
	}
}

// Add a candidate unless the name is already taken by an earlier one
static void places_add(Place *list, short *count, const char *name, const char *path, BOOL media)
{
	short num;

	if (!*name || strlen(name) >= PLACE_NAME_LEN || strchr(name, ':') || strchr(name, '/') ||
		strlen(path) >= PLACE_PATH_LEN || *count >= MAX_PLACES)
		return;
	for (num = 0; num < *count; num++)
		if (!stricmp(list[num].name, name))
			return;
	strcpy(list[*count].name, name);
	strcpy(list[*count].path, path);
	list[*count].media = media;
	(*count)++;
}

static const char *places_basename(const char *path)
{
	const char *last = path, *ptr;

	for (ptr = path; *ptr; ptr++)
		if ((*ptr == '/' || *ptr == ':') && ptr[1])
			last = ptr + 1;
	return last;
}

// XDG user directories from ~/.config/user-dirs.dirs
static void places_read_xdg(Place *list, short *count)
{
	char line[600], path[PLACE_PATH_LEN], name[PLACE_NAME_LEN];
	BPTR file;

	if (!(file = Open("HOME:.config/user-dirs.dirs", MODE_OLDFILE)))
		return;

	while (FGets(file, line, sizeof(line)))
	{
		char *value, *end;

		// XDG_xxx_DIR="..."
		if (strncmp(line, "XDG_", 4) || !(value = strchr(line, '"')) || !(end = strchr(++value, '"')))
			continue;
		*end = 0;

		if (!strncmp(value, "$HOME/", 6) && value[6])
			lsprintf(path, "HOME:%s", value + 6);
		else if (value[0] == '/' && value[1])
			lsprintf(path, "ROOT:%s", value + 1);
		else
			continue;

		// Assign name: the directory's own (localised) name
		stccpy(name, places_basename(path), sizeof(name));
		if ((end = name + strlen(name) - 1) >= name && *end == '/')
			*end = 0;
		places_add(list, count, name, path, FALSE);
	}

	Close(file);
}

// Removable and extra media: what is mounted under /media, /run/media or /mnt
static void places_read_mounts(Place *list, short *count)
{
	char line[600], path[PLACE_PATH_LEN];
	BPTR file;

	if (!(file = Open("ROOT:proc/self/mounts", MODE_OLDFILE)))
		return;

	while (FGets(file, line, sizeof(line)))
	{
		char *point, *end;

		// device mountpoint type options ...
		if (!(point = strchr(line, ' ')) || !(end = strchr(++point, ' ')))
			continue;
		*end = 0;
		linux_mount_unescape(point);

		if (!places_media_dir(point))
			continue;

		lsprintf(path, "ROOT:%s", point + 1);
		places_add(list, count, places_basename(point), path, TRUE);
	}

	Close(file);
}

short places_media_kind(const char *device_name)
{
	char path[512], source[128];

	if (!device_name || !linux_host_path(device_name, path, sizeof(path)) || !places_media_dir(path) ||
		!linux_mount_of(path, source, sizeof(source), 0, 0, 0, 0))
		return PLACESHOST_DISK;
	return (short)placeshost_media_kind(source);
}

static BOOL places_is_ours(const char *name)
{
	short num;

	for (num = 0; num < places_count; num++)
		if (!stricmp(places_ours[num], name))
			return TRUE;
	return FALSE;
}

// Is there a device, volume or assign of that name that we did not make?
static BOOL places_taken(const char *name)
{
	struct DosList *dos;
	BOOL taken = FALSE;

	if (places_is_ours(name))
		return FALSE;
	if ((dos = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ)))
	{
		taken = (FindDosEntry(dos, (STRPTR)name, LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS) != NULL);
		UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
	}
	return taken;
}

// The handlers of the volumes on the Linux file system: the one of ROOT:
// and the emul-handler devices (RAM: when the runtime put it on a directory
// of the host). Takes the DOS list; at most max, returns the count.
static short places_host_handlers(struct MsgPort **ports, short max)
{
	struct DosList *dl;
	struct DevProc *proc;
	short count = 0, num;

	if ((proc = GetDeviceProc("ROOT:", NULL)))
	{
		ports[count++] = proc->dvp_Port;
		FreeDeviceProc(proc);
	}

	if (!(dl = LockDosList(LDF_DEVICES | LDF_READ)))
		return count;
	while (count < max && (dl = NextDosEntry(dl, LDF_DEVICES)))
	{
		BSTR handler = dl->dol_misc.dol_handler.dol_Handler;

		if (!dl->dol_Task || !handler || AROS_BSTR_strlen(handler) != 12 ||
			strnicmp((char *)AROS_BSTR_ADDR(handler), "emul-handler", 12))
			continue;
		for (num = 0; num < count; num++)
			if (ports[num] == dl->dol_Task)
				break;
		if (num == count)
			ports[count++] = dl->dol_Task;
	}
	UnLockDosList(LDF_DEVICES | LDF_READ);

	return count;
}

void places_sync(void)
{
	Place list[MAX_PLACES];
	char made[MAX_PLACES][PLACE_NAME_LEN];
	BOOL made_media[MAX_PLACES];
	short count = 0, num, done = 0, host_count;
	struct MsgPort *host_ports[MAX_HOST_PORTS];

	if (!places_ready)
		return;

	places_read_xdg(list, &count);
	places_read_mounts(list, &count);
	host_count = places_host_handlers(host_ports, MAX_HOST_PORTS);

	ObtainSemaphore(&places_sync_lock);

	// Make or refresh our assigns (the table only changes below, by us).
	// Non-binding: an assign to a lock keeps its directory open in
	// emul-handler (opendir()), and the kernel then refuses to unmount the
	// medium (EBUSY) as long as DOpus runs
	for (num = 0; num < count; num++)
	{
		BPTR lock;

		if (places_taken(list[num].name))
			continue;
		if (!(lock = Lock(list[num].path, ACCESS_READ)))
			continue;
		UnLock(lock);
		if (!AssignPath(list[num].name, list[num].path))
			continue;
		made_media[done] = list[num].media;
		strcpy(made[done++], list[num].name);
	}

	// Remove the ones that are gone (unmounted media, removed directories)
	for (num = 0; num < places_count; num++)
	{
		short look;

		for (look = 0; look < done; look++)
			if (!stricmp(made[look], places_ours[num]))
				break;
		if (look == done)
			AssignLock(places_ours[num], BNULL);
	}

	ObtainSemaphore(&places_lock);
	for (num = 0; num < done; num++)
	{
		strcpy(places_ours[num], made[num]);
		places_ours_media[num] = made_media[num];
	}
	places_count = done;
	for (num = 0; num < host_count; num++)
		places_host_ports[num] = host_ports[num];
	places_host_count = host_count;
	ReleaseSemaphore(&places_lock);

	ReleaseSemaphore(&places_sync_lock);
}

static BOOL places_is_place(const char *name)
{
	BOOL ok;

	if (!stricmp(name, "HOME"))
		return TRUE;
	if (!places_ready)
		return FALSE;

	ObtainSemaphoreShared(&places_lock);
	ok = places_is_ours(name);
	ReleaseSemaphore(&places_lock);
	return ok;
}

short places_media(char names[][PLACES_NAME_LEN], short max)
{
	short num, count = 0;

	if (!places_ready)
		return 0;
	ObtainSemaphoreShared(&places_lock);
	for (num = 0; num < places_count && count < max; num++)
		if (places_ours_media[num])
			strcpy(names[count++], places_ours[num]);
	ReleaseSemaphore(&places_lock);
	return count;
}

BOOL places_shown(ULONG type, struct DosList *entry, const char *name)
{
	BOOL ok;
	short num;

	// The devices are the handlers of the runtime
	if (type == LDF_DEVICES)
		return FALSE;
	if (type == LDF_ASSIGNS)
		return places_is_place(name);

	// Volumes on the Linux file system only; all of them while those handlers
	// are unknown, so that ROOT: never goes missing
	if (!places_ready)
		return TRUE;
	ObtainSemaphoreShared(&places_lock);
	ok = !places_host_count;
	for (num = 0; !ok && num < places_host_count; num++)
		ok = (entry->dol_Task == places_host_ports[num]);
	ReleaseSemaphore(&places_lock);
	return ok;
}
