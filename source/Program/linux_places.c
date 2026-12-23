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
 * Linux file system, the places and the mounted removable media.
 * The volumes on the Linux file system are those of emul-handler: ROOT: and
 * RAM Disk:, which the runtime puts on a directory in the memory of Linux,
 * shared by the AxRT programs of the user. When the runtime could not use
 * that directory, RAM Disk: is memory of this process that no Linux program
 * sees, and stays hidden.
 * The places are the list of the user in the Environment (ENVF_LINUX_PLACES,
 * Cfg_Environment.places), else those of the system: the home directory,
 * the XDG user directories (Desktop, Documents ... under their localised
 * names), the bookmarks of GTK, Recent, a directory of links to the
 * recently used files of the desktop, and Trash, the files in the Trash of
 * the home directory (once a Delete made it). The network locations GVfs mounted
 * follow the media. The places and the media become assigns here, so that
 * the rest of DOpus can use them like any other device: non-binding assigns,
 * which keep no directory open. A place named like an assign of the runtime shows that
 * assign when it names the assign itself (HOME: for HOME); another place and
 * a medium of such a name stay out, so that the device list never shows a
 * directory of the runtime (C: for a medium on /mnt/c). The media stay
 * assigns when the Environment leaves them out of the device list
 * (ENVF_LINUX_NO_MEDIA): the desktop shows them.
 * A place on a network share or an automount point, and a GVfs location,
 * is taken as the mount table or the GVfs directory gives it: a look there
 * would mount it or wait for a server, and every file of DOpus waits for
 * the one task of the file system of the runtime meanwhile.
 */

#include "dopus.h"
#include "linux_places.h"
#include <dopus/linux_mounts.h>
#include "linux_places_host.h"
#include "linux_places_desktop_host.h"
#include "linux_trash_host.h"
#include "linux_share_host.h"
#include "linux_launch.h"

#define MAX_HOST_PORTS 8
#define PLACE_NAME_LEN PLACES_NAME_LEN
#define PLACE_PATH_LEN PLACES_PATH_LEN

// A medium: its mount point on the host, the kind of its drive
// (PLACESHOST_*) and whether it is a network share. quiet, for any place:
// it lies on a network share or an automount point, or GVfs mounted it,
// and DOpus does not look at it by itself (placeshost_quiet_mount())
typedef struct
{
	char host[PLACE_PATH_LEN];
	short kind;
	BOOL remote, gvfs, quiet;
} PlaceMedium;

// A place to show: of the list, of the system or a medium; cover is the
// length of the mount point it lies on (placeshost_cover())
typedef struct
{
	char name[PLACE_NAME_LEN];
	char path[PLACE_PATH_LEN];
	BOOL media;
	int cover;
	PlaceMedium medium;
} Place;

// The places of one synchronisation in their order, allocated as they come
typedef struct
{
	Place *list;
	short count, size;
} PlaceList;

// A place of the device list: an assign made here, or the assign of the
// runtime of that name; hidden: a medium the device list leaves out
typedef struct
{
	char name[PLACE_NAME_LEN];
	BOOL made, media, hidden, desktop;
	PlaceMedium medium;
} PlaceShown;

enum { PLACE_FREE, PLACE_ASSIGN, PLACE_DEVICE, PLACE_CURRENT };

// places_lock guards the table of the places shown for readers that may hold
// the DOS list (the device list); it is never held while the DOS list is
// taken. places_sync_lock keeps one synchronisation at a time, around the
// assigns; only a synchronisation changes the table.
static struct SignalSemaphore places_lock, places_sync_lock;
static BOOL places_ready;
static PlaceShown *places_table;  // In the order of the device list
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

// Add a place unless the name is wrong or an earlier one has it: the new
// place, else NULL
static Place *places_add(PlaceList *places, const char *name, const char *path, BOOL media)
{
	Place *place;
	short num;

	if (!places_name_valid(name, strlen(name)) || !*path || strlen(path) >= PLACE_PATH_LEN)
		return 0;
	for (num = 0; num < places->count; num++)
		if (!stricmp(places->list[num].name, name))
			return 0;
	if (places->count == places->size)
	{
		short size = places->size ? places->size * 2 : 16;
		Place *list;

		if (size > PLACES_MAX || !(list = AllocVec(sizeof(Place) * size, MEMF_ANY)))
			return 0;
		if (places->count)
			CopyMem(places->list, list, sizeof(Place) * places->count);
		FreeVec(places->list);
		places->list = list;
		places->size = size;
	}
	place = &places->list[places->count++];
	strcpy(place->name, name);
	strcpy(place->path, path);
	place->media = media;
	place->cover = -1;
	memset(&place->medium, 0, sizeof(place->medium));
	return place;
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
static void places_read_xdg(PlaceList *places)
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
		{
			if (!linux_amiga_path(path, sizeof(path), "HOME:", value + 6))
				continue;
		}
		else if (value[0] != '/' || !value[1] || !linux_root_path(path, sizeof(path), value))
			continue;

		// Assign name: the directory's own (localised) name
		stccpy(name, places_basename(path), sizeof(name));
		if ((end = name + strlen(name) - 1) >= name && *end == '/')
			*end = 0;
		places_add(places, name, path, FALSE);
	}

	Close(file);
}

// The medium of a line of the mount table under /media, /run/media or /mnt
// (point: its mount point, ended and unescaped; path: that on ROOT:). A
// later line at the same point is the mount over the earlier one (a share
// over its automount point) and takes over the medium. From the line only:
// nothing on the medium is read here
static void places_read_medium(PlaceList *places, char *line, char *point, const char *path)
{
	Place *place;
	short num;

	if (!places_media_dir(point) || strlen(point) >= PLACE_PATH_LEN)
		return;
	if (!(place = places_add(places, places_basename(point), path, TRUE)))
	{
		for (num = 0; num < places->count; num++)
			if (places->list[num].media && !strcmp(places->list[num].path, path))
				break;
		if (num == places->count)
			return;
		place = &places->list[num];
	}
	strcpy(place->medium.host, point);
	place->medium.remote = placeshost_remote_source(line, point - 1 - line);
	point[-1] = 0;
	place->medium.kind = (short)placeshost_media_kind(line);
}

// Each place so far takes the mount at point (on ROOT:) when it lies on it
// (placeshost_cover())
static void places_cover(PlaceList *places, const char *point, BOOL quiet)
{
	short num;

	for (num = 0; num < places->count; num++)
	{
		Place *place = &places->list[num];
		int is_quiet = place->medium.quiet;

		placeshost_cover(place->path, point, quiet, &place->cover, &is_quiet);
		place->medium.quiet = (BOOL)is_quiet;
	}
}

// Removable and extra media from the mount table, and the mount each place
// lies on
static void places_read_mounts(PlaceList *places)
{
	char line[600], path[PLACE_PATH_LEN];
	BPTR file;

	if (!(file = Open("ROOT:proc/self/mounts", MODE_OLDFILE)))
		return;

	while (FGets(file, line, sizeof(line)))
	{
		char *point, *end;
		BOOL quiet = placeshost_quiet_mount(line);

		// device mountpoint type options ...
		if (!(point = strchr(line, ' ')) || !(end = strchr(++point, ' ')))
			continue;
		*end = 0;
		linux_mount_unescape(point);
		if (!linux_root_path(path, sizeof(path), point))
			continue;
		places_read_medium(places, line, point, path);
		places_cover(places, path, quiet);
	}

	Close(file);
}

// Validate the target before making a non-binding assign. AxRT assumes
// the target exists. Remember the desktop here so opening Copy To never
// needs to resolve an assign (it may be slow or already gone).
static BOOL places_assign(const Place *place, short taken, BPTR desktop, BOOL *is_desktop)
{
	BPTR lock;

	// The mount table and the GVfs directory confirm shares and automount
	// points; a look there would wait for a server or mount a share.
	if (!place->medium.quiet)
	{
		if (!(lock = Lock((char *)place->path, ACCESS_READ)))
			return taken == PLACE_ASSIGN;
		*is_desktop = desktop && SameLock(lock, desktop) == LOCK_SAME;
		UnLock(lock);
	}
	return taken != PLACE_FREE || AssignPath(place->name, place->path) != 0;
}

// Did we make the assign of that name? Under places_sync_lock or places_lock
static BOOL places_is_ours(const char *name)
{
	short num;

	for (num = 0; num < places_count; num++)
		if (places_table[num].made && !stricmp(places_table[num].name, name))
			return TRUE;
	return FALSE;
}

// Leave a matching assign in place. AssignPath replaces the DOS entry
// under an exclusive lock, even if its path has not changed.
static short places_taken(const Place *place)
{
	const char *name = place->name;
	struct DosList *dos, *entry;
	short taken = PLACE_FREE;

	if ((dos = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ)))
	{
		if (FindDosEntry(dos, (STRPTR)name, LDF_DEVICES | LDF_VOLUMES))
			taken = PLACE_DEVICE;
		else if ((entry = FindDosEntry(dos, (STRPTR)name, LDF_ASSIGNS)))
		{
			if (!places_is_ours(name))
				taken = PLACE_ASSIGN;
			else if (entry->dol_Type == DLT_NONBINDING &&
					 !strcmp((char *)entry->dol_misc.dol_assign.dol_AssignName, place->path))
				taken = PLACE_CURRENT;
		}
		UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
	}
	return taken;
}

// Is the path of a place the assign of its name itself ("HOME:" for HOME)?
static BOOL places_path_is_assign(const char *name, const char *path)
{
	size_t len = strlen(name);

	return strlen(path) == len + 1 && path[len] == ':' && !strnicmp(path, name, len);
}

// A place at a host path (from the desktop's file managers)
static Place *places_host_entry(void *data, const char *name, const char *path)
{
	char amiga[PLACE_PATH_LEN];

	return linux_root_path(amiga, sizeof(amiga), path) ? places_add(data, name, amiga, FALSE) : NULL;
}

static void places_add_host(void *data, const char *name, const char *path)
{
	places_host_entry(data, name, path);
}

static void places_add_gvfs(void *data, const char *name, const char *path)
{
	Place *place = places_host_entry(data, name, path);

	if (place)
		place->medium.gvfs = place->medium.quiet = TRUE;
}

// Rebuild the links only on entering Recent. Checking the targets can
// involve a network share, even when the device list has only local rows.
void places_prepare_recent(BPTR lock, char *name)
{
	char dir[PLACE_PATH_LEN], path[PLACE_PATH_LEN];
	BPTR recent;

	if (strcmp(FilePart(name), "recent") || !placeshost_recent_dir(NULL, dir, sizeof(dir)) ||
		!linux_root_path(path, sizeof(path), dir) || !(recent = Lock(path, ACCESS_READ)))
		return;
	if (SameLock(lock, recent) == LOCK_SAME)
		placeshost_recent(NULL, dir, 50, path, sizeof(path));
	UnLock(recent);
}

// The places of the system: the home directory, the XDG user directories,
// the bookmarks of GTK, then Recent and Trash
static void places_read_system(PlaceList *places)
{
	char path[PLACE_PATH_LEN];

	places_add(places, "HOME", "HOME:", FALSE);
	places_read_xdg(places);
	placeshost_bookmarks(NULL, places_add_host, places);
	if (placeshost_recent_dir(NULL, path, sizeof(path)))
		places_add_host(places, "Recent", path);
	if (trashhost_home_files(path, sizeof(path)))
		places_add_host(places, "Trash", path);
}

// The places of the list of the user in the Environment
static void places_read_user(PlaceList *places)
{
	struct MinNode *node;

	GetSemaphore(&environment->lock, SEMF_SHARED, 0);
	for (node = environment->places.mlh_Head; node->mln_Succ; node = node->mln_Succ)
		places_add(places, places_entry_name(node), places_entry_path(node), FALSE);
	FreeSemaphore(&environment->lock);
}

// The places of the system for the Environment editor
// (Cfg_Environment.places_system), when they changed
static void places_store_system(const PlaceList *places)
{
	struct MinNode *node;
	short num = 0;
	BOOL same;

	GetSemaphore(&environment->lock, SEMF_SHARED, 0);
	for (node = environment->places_system.mlh_Head; node->mln_Succ; node = node->mln_Succ, num++)
		if (num >= places->count || strcmp(places_entry_name(node), places->list[num].name) ||
			strcmp(places_entry_path(node), places->list[num].path))
			break;
	same = !node->mln_Succ && num == places->count;
	FreeSemaphore(&environment->lock);
	if (same)
		return;

	GetSemaphore(&environment->lock, SEMF_EXCLUSIVE, 0);
	env_free_desktop(&environment->places_system);
	for (num = 0; num < places->count; num++)
	{
		const Place *place = &places->list[num];

		if ((node = AllocMemH(environment->desktop_memory,
							  sizeof(struct MinNode) + places_entry_size(place->name, place->path))))
		{
			char *text = (char *)(node + 1);

			strcpy(text, place->name);
			strcpy(text + strlen(place->name) + 1, place->path);
			AddTail((struct List *)&environment->places_system, (struct Node *)node);
		}
	}
	FreeSemaphore(&environment->lock);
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
	PlaceList list = {0}, system = {0};
	PlaceShown *table = 0, *old;
	short count, num, done = 0, host_count;
	struct MsgPort *host_ports[MAX_HOST_PORTS];
	BPTR desktop;
	ULONG flags;

	if (!places_ready || !environment)
		return;

	flags = environment->env->env_flags;
	places_read_system(&system);
	places_store_system(&system);
	if (flags & ENVF_LINUX_PLACES)
	{
		places_read_user(&list);
		FreeVec(system.list);
	}
	else
		list = system;
	places_read_mounts(&list);
	placeshost_gvfs(NULL, places_add_gvfs, &list);
	host_count = places_host_handlers(host_ports, MAX_HOST_PORTS);
	if (list.count && !(table = AllocVec(sizeof(PlaceShown) * list.count, MEMF_CLEAR)))
	{
		FreeVec(list.list);
		return;
	}

	ObtainSemaphore(&places_sync_lock);
	desktop = Lock(environment->env->desktop_location, ACCESS_READ);

	// Make or refresh our assigns (the table only changes below, by us).
	// Non-binding: an assign to a lock keeps its directory open in
	// emul-handler (opendir()), and the kernel then refuses to unmount the
	// medium (EBUSY) as long as DOpus runs
	for (num = 0; num < list.count; num++)
	{
		const Place *place = &list.list[num];
		short taken = places_taken(place);

		// An assign of the runtime only for a place that names it: not for
		// a medium or another directory (C: for a medium on /mnt/c)
		if (taken == PLACE_DEVICE ||
			(taken == PLACE_ASSIGN && (place->media || !places_path_is_assign(place->name, place->path))))
			continue;
		if (!places_assign(place, taken, desktop, &table[done].desktop))
			continue;
		strcpy(table[done].name, place->name);
		table[done].made = (taken != PLACE_ASSIGN);
		table[done].media = place->media;
		table[done].medium = place->medium;
		table[done].hidden = place->media && (flags & ENVF_LINUX_NO_MEDIA);
		done++;
	}
	if (desktop)
		UnLock(desktop);

	// Remove the ones that are gone (unmounted media, removed directories,
	// places taken off the list)
	for (num = 0; num < places_count; num++)
	{
		short look;

		if (!places_table[num].made)
			continue;
		for (look = 0; look < done; look++)
			if (table[look].made && !stricmp(table[look].name, places_table[num].name))
				break;
		if (look == done)
			AssignLock(places_table[num].name, BNULL);
	}

	ObtainSemaphore(&places_lock);
	old = places_table;
	places_table = table;
	places_count = done;
	for (count = 0; count < host_count; count++)
		places_host_ports[count] = host_ports[count];
	places_host_count = host_count;
	ReleaseSemaphore(&places_lock);

	ReleaseSemaphore(&places_sync_lock);
	FreeVec(old);
	FreeVec(list.list);
}

// The position of the place of that name (with or without the colon) in the
// table, -1 for none; under places_lock
static short places_find(const char *name)
{
	short num;
	size_t len = strlen(name);

	if (len && name[len - 1] == ':')
		len--;
	for (num = 0; num < places_count; num++)
		if (strlen(places_table[num].name) == len && !strnicmp(places_table[num].name, name, len))
			return num;
	return -1;
}

short places_index(const char *name)
{
	short index;

	if (!places_ready)
		return -1;
	ObtainSemaphoreShared(&places_lock);
	index = places_find(name);
	ReleaseSemaphore(&places_lock);
	return index;
}

short places_assign_kind(const char *name)
{
	short index;
	short kind = PLACE_DIRECTORY;

	if (!places_ready || !name)
		return kind;
	ObtainSemaphoreShared(&places_lock);
	index = places_find(name);
	if (index >= 0)
	{
		if (places_table[index].media)
			kind = PLACE_MEDIUM;
		else if (places_table[index].medium.gvfs)
			kind = PLACE_GVFS;
	}
	ReleaseSemaphore(&places_lock);
	return kind;
}

// The medium of the table of that name (with or without the colon) into
// medium; FALSE for none
static BOOL places_medium(const char *name, PlaceMedium *medium)
{
	short index;
	BOOL found = FALSE;

	if (!places_ready || !name)
		return FALSE;
	ObtainSemaphoreShared(&places_lock);
	if ((index = places_find(name)) >= 0 && places_table[index].media)
	{
		*medium = places_table[index].medium;
		found = TRUE;
	}
	ReleaseSemaphore(&places_lock);
	return found;
}

short places_media_kind(const char *device_name)
{
	PlaceMedium medium;

	return places_medium(device_name, &medium) ? medium.kind : PLACESHOST_DISK;
}

ULONG places_medium_icon(const char *device_name, BOOL look, char *icon, size_t len)
{
	PlaceMedium medium;
	unsigned int copy;
	char *host = 0, *info;

	if (icon && len)
		icon[0] = 0;
	if (!places_medium(device_name, &medium) || !medium.quiet)
		return PLACES_ICON_LOCAL;
	// An automount point: a look for its Disk.info would mount it
	if (!medium.remote)
		return PLACES_ICON_THEME;

	// The copy as a path of DOpus, without its .info
	if (icon && len && !(host = AllocVec(len, MEMF_ANY)))
		return PLACES_ICON_THEME;
	if ((copy = sharehost_icon(medium.host, look, host, host ? len : 0)) && host)
	{
		if (linux_root_path(icon, len, host) && (info = isicon(icon)))
			*info = 0;
		else
			copy = 0;
	}
	FreeVec(host);
	return copy ? PLACES_ICON_OWN + copy - 1 : PLACES_ICON_THEME;
}

// Names of the places of the table that match, at most max
static short places_copy_names(char names[][PLACES_NAME_LEN], short max, BOOL media_only)
{
	short num, count = 0;

	if (!places_ready)
		return 0;
	ObtainSemaphoreShared(&places_lock);
	for (num = 0; num < places_count && count < max; num++)
	{
		const PlaceShown *place = &places_table[num];

		if (media_only ? place->media && place->made : !place->hidden && !place->desktop)
			strcpy(names[count++], place->name);
	}
	ReleaseSemaphore(&places_lock);
	return count;
}

short places_media(char names[][PLACES_NAME_LEN], short max)
{
	return places_copy_names(names, max, TRUE);
}

short places_copy_targets(char names[][PLACES_NAME_LEN], short max)
{
	return places_copy_names(names, max, FALSE);
}

BOOL places_shown(ULONG type, struct DosList *entry, const char *name)
{
	BOOL ok;
	short num;

	// The devices are the handlers of the runtime
	if (type == LDF_DEVICES)
		return FALSE;
	if (type == LDF_ASSIGNS)
	{
		if (!places_ready)
			return FALSE;
		ObtainSemaphoreShared(&places_lock);
		num = places_find(name);
		ok = num >= 0 && !places_table[num].hidden;
		ReleaseSemaphore(&places_lock);
		return ok;
	}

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

void places_refresh_device_lists(void)
{
	IPCData *ipc;

	// Each lister looks at its own buffer (lister_proc.c)
	lock_listlock(&GUI->lister_list, FALSE);
	for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc->node.mln_Succ; ipc = (IPCData *)ipc->node.mln_Succ)
		IPC_Command(ipc, LISTER_DEVICE_LIST, 0, 0, 0, 0);
	unlock_listlock(&GUI->lister_list);
}
