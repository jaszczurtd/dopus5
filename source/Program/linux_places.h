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

// Make assigns for the XDG user directories and mounted media, remove stale ones
void places_sync(void);

#define PLACES_NAME_LEN 32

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

// The kind of drive of a volume of the desktop (device_name: its name with
// the colon): PLACESHOST_USB, _OPTICAL or _REMOVABLE (linux_places_host.h)
// for a medium (by its device in /sys/block), PLACESHOST_DISK for the rest
// (ROOT:, RAM Disk:)
short places_media_kind(const char *device_name);

// Is this entry of the DOS list (type LDF_DEVICES, LDF_VOLUMES or
// LDF_ASSIGNS; name without the colon) shown in the device list?
BOOL places_shown(ULONG type, struct DosList *entry, const char *name);
#endif

#endif
