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

#endif
