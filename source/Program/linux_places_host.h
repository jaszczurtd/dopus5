/*
Directory Opus 5
AxRT (Linux) port: XDG user directories and RAM:, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_PLACES_HOST_H
#define LINUX_PLACES_HOST_H

#include <stddef.h>
#include <string.h>

/* Host path of the XDG user directory of a key ("DESKTOP", "DOCUMENTS" ...)
   as the session sees it: user-dirs.dirs in $XDG_CONFIG_HOME (or
   $HOME/.config), else $HOME/Desktop for DESKTOP. 0 when there is none or
   it does not fit; the directory may not exist. */
int placeshost_user_dir(const char *key, char *out, int len);
/* Icon name of the home or an XDG user directory, NULL for an ordinary folder. */
const char *placeshost_directory_icon(const char *path);

/* Host directory of RAM: when the runtime put it on a directory of the host
   (RAM Disk: shared with Linux programs), from AXRT_RAM_MOUNT; 0 when RAM:
   is the private memory of this process or the path does not fit. */
int placeshost_ram_dir(char *out, int len);
/* The kind of drive the mounted device source (from /proc/self/mounts, e.g.
   /dev/sdb1) is on, from /sys/block: USB, optical, another removable one,
   or a fixed disk; a source that is no block device counts as removable */
#define PLACESHOST_DISK 0
#define PLACESHOST_USB 1
#define PLACESHOST_OPTICAL 2
#define PLACESHOST_REMOVABLE 3
int placeshost_media_kind(const char *source);
/* The names of the theme icons for a volume of the desktop without an icon
   of its own on a drive of that kind (PLACESHOST_*), in the order the
   theme is asked for them: *names gets them, the result is their number.
   The desktop (Program/backdrop.c) and the icon editor of the volume
   (Modules/icon/icon.c) show the same image */
int placeshost_volume_icon_names(int kind, const char *const **names);

/* The mounted device source (the first field of a line of
   /proc/self/mounts, len bytes) is a network share: //server/share (SMB)
   or server:path (NFS, SSHFS). The desktop and the Trash
   (linux_trash_host.c) tell the shares so */
static inline int placeshost_remote_source(const char *source, size_t len)
{
	return (len >= 2 && source[0] == '/' && source[1] == '/') || memchr(source, ':', len) != NULL;
}

/* A line of /proc/self/mounts (device mountpoint type ...) of a file system
   that DOpus never looks at by itself: a network share, or an automount
   point (type autofs), where a look mounts what it stands for. Either one
   waits for a server, and the one task of the file system of the runtime
   would hold every file of DOpus meanwhile. */
static inline int placeshost_quiet_mount(const char *line)
{
	const char *point = strchr(line, ' '), *type;

	if (!point || !(type = strchr(point + 1, ' ')))
		return 0;
	type++;
	return placeshost_remote_source(line, (size_t)(point - line)) ||
		   (!strncmp(type, "autofs", 6) && (type[6] == ' ' || type[6] == '\n' || !type[6]));
}

/* path is the directory dir or lies in it. Both paths have the same
   notation; a dir that ends in '/' or ':' holds every path that starts with
   it. */
static inline int placeshost_path_in(const char *path, const char *dir)
{
	size_t len = strlen(dir);

	return len && !strncmp(path, dir, len) &&
		   (!path[len] || path[len] == '/' || dir[len - 1] == '/' || dir[len - 1] == ':');
}

/* The mount table read line by line: path takes the mount at point (quiet
   as placeshost_quiet_mount() of its line) when point is the longest mount
   point path lies in so far, or the same one again (the later mount covers
   the earlier one). *cover is the length of the point taken, -1 before
   any; *quiet is its quiet. */
static inline void placeshost_cover(const char *path, const char *point, int quiet, int *cover, int *is_quiet)
{
	int len = (int)strlen(point);

	if (len >= *cover && placeshost_path_in(path, point))
	{
		*cover = len;
		*is_quiet = quiet;
	}
}

#endif
