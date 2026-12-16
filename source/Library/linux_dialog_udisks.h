/*

Directory Opus 5
AxRT (Linux) port: the name of a mounted file system through UDisks2, in
the forms of dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_DIALOG_UDISKS_H
#define DOPUS_LINUX_DIALOG_UDISKS_H

#include <glib.h>

/* The name (label, UTF-8) of the file system on device, a device file such
   as /dev/sdb1, when UDisks2 on the system bus can change it while it is
   mounted: a file system UDisks2 knows of a type it renames in place (vfat,
   ext2, ext3, ext4, btrfs, xfs) on a device that is not read-only. The name
   is a new string and *object the object of UDisks2 (free both with
   g_free()); NULL and *object NULL when not, or when UDisks2 does not
   answer within a few seconds. */
char *dialog_udisks_label(const char *device, char **object);

/* Called on the main loop when a new name is set: error NULL, or the
   message of UDisks2 why it is not */
typedef void (*DialogUdisksDone)(const char *error, gpointer data);

/* Sets the name of the file system of object (from dialog_udisks_label())
   to name (UTF-8). UDisks2 may ask for a password through polkit first,
   so the answer may take a while; done gets it. */
void dialog_udisks_set_label(const char *object, const char *name, DialogUdisksDone done, gpointer data);

#endif
