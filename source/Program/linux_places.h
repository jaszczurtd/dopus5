/*

Directory Opus 5
AxRT (Linux) port: places of the Linux desktop as assigns

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_PLACES_H
#define DOPUS_LINUX_PLACES_H

#ifdef DOPUS_AXRT
// Call once from the main process before other processes start
void places_init(void);

// Make assigns for the places (the list of the Environment, else the home and
// XDG directories) and the mounted media, remove the stale ones
void places_sync(void);

// Update the links if the expanded path names the Recent directory.
void places_prepare_recent(BPTR lock, char *name);

	#define PLACES_MAX 512
	#define PLACES_NAME_LEN 32
	#define PLACES_PATH_LEN 512

// A place of the Environment (Cfg_Environment.places, the PLCE chunks of the
// environment file): after its node, the name of the assign without the
// colon, a zero, its AmigaDOS path (HOME:Music, ROOT:mnt/data) and a zero
static inline const char *places_entry_name(const struct MinNode *node)
{
	return (const char *)(node + 1);
}

static inline const char *places_entry_path(const struct MinNode *node)
{
	const char *name = places_entry_name(node);
	return name + strlen(name) + 1;
}

// The bytes of a place after its node
static inline ULONG places_entry_size(const char *name, const char *path)
{
	return (ULONG)(strlen(name) + 1 + strlen(path) + 1);
}

// Can the len bytes at name be the name of a place: 1 to PLACES_NAME_LEN - 1
// bytes without a colon, a slash or a control character? The same rule as
// the place list of the Environment editor (Library/linux_dialog_helper.c),
// which refuses the whole form for a row that breaks it
static inline BOOL places_name_valid(const char *name, size_t len)
{
	size_t num;

	if (!len || len >= PLACES_NAME_LEN)
		return FALSE;
	for (num = 0; num < len; num++)
		if (name[num] == ':' || name[num] == '/' || (unsigned char)name[num] < ' ')
			return FALSE;
	return TRUE;
}

// Is this directory of the Linux file system (an absolute path) where the
// desktop mounts removable and extra media: under /media, /run/media or
// /mnt? Also used by the Environment editor (configopus), which lists the
// media assigns for the hidden list of the desktop.
static inline BOOL places_media_dir(const char *path)
{
	return !strncmp(path, "/media/", 7) || !strncmp(path, "/run/media/", 11) || !strncmp(path, "/mnt/", 5);
}

// Names (without colon) of the assigns made for mounted media, at most max;
// the desktop shows them as disks (backdrop_devices.c)
short places_media(char names[][PLACES_NAME_LEN], short max);
// Pick the icon without opening a network location.
enum { PLACE_DIRECTORY, PLACE_MEDIUM, PLACE_GVFS };
short places_assign_kind(const char *name);

// Copy To lists the visible places in order, except the desktop which
// already has an item of its own.
short places_copy_targets(char names[][PLACES_NAME_LEN], short max);

// The kind of drive of a volume of the desktop (device_name: its name with
// the colon): PLACESHOST_USB, _OPTICAL or _REMOVABLE (linux_places_host.h)
// for a medium (by its device in /sys/block when it was mounted),
// PLACESHOST_DISK for the rest (ROOT:, RAM Disk:). Nothing on the medium is
// read
short places_media_kind(const char *device_name);

	// The icon of a volume of the desktop (device_name with the colon):
	// PLACES_ICON_LOCAL for all but a network share and an automount point.
	// These show the image of the icon theme (PLACES_ICON_THEME), a share
	// unless a thread found a Disk.info at its top: then PLACES_ICON_OWN or
	// more, another number for each new copy of it in the cache of DOpus,
	// with icon (len bytes, may be NULL) the path of the copy without its
	// .info. With look, the thread looks at the share again
	// (sharehost_icon()). Nothing on the share is read here
	#define PLACES_ICON_LOCAL 0
	#define PLACES_ICON_THEME 1
	#define PLACES_ICON_OWN 2
ULONG places_medium_icon(const char *device_name, BOOL look, char *icon, size_t len);

// Is this entry of the DOS list (type LDF_DEVICES, LDF_VOLUMES or
// LDF_ASSIGNS; name without the colon) shown in the device list?
BOOL places_shown(ULONG type, struct DosList *entry, const char *name);

// The position of an assign (name with or without the colon) among the
// places of the device list, from 0; -1 when it is none of them
short places_index(const char *name);

// The open device lists read the places again (after places_sync())
void places_refresh_device_lists(void);
#endif

#endif
