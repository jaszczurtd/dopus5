/*

Directory Opus 5
AxRT (Linux) port: the Trash of the desktop (freedesktop.org Trash
specification 1.0), host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_TRASH_HOST_H
#define LINUX_TRASH_HOST_H

#include <time.h>

/* The share of the file system DOpus keeps free by emptying the Trash */
#define TRASH_MIN_FREE 0.20

/* How often the Trash is checked without a Delete, in seconds */
#define TRASH_CHECK_INTERVAL 300

typedef struct
{
	char dir[4096]; /* the trash directory: files/, info/, directorysizes */
	char top[4096]; /* its top directory, "" for the trash in the home directory */
} TrashPlace;

/* The trash of the file at host path: the trash in the home directory
   ($XDG_DATA_HOME/Trash, else ~/.local/share/Trash) for a file on its file
   system, else on the file system of the file (of its directory when the
   file is gone) $topdir/.Trash/<uid> (when
   .Trash is a directory with the sticky bit, not a link) or
   $topdir/.Trash-<uid>. Makes the directories it needs (mode 0700); a
   directory of another user or a link is refused. Returns 0 or an errno
   (EACCES: no trash can be made there). */
int trashhost_find(const char *path, TrashPlace *place);

/* Moves path into the trash of place: info/<name>.trashinfo first (Path
   percent-encoded, absolute in the home trash, relative to the top
   directory elsewhere; DeletionDate local time of now), then the rename to
   files/<name>. A name taken in the trash gets a number (name.2.ext ...);
   a long name is shortened. Returns 0 or an errno (EXDEV: the file is on
   another file system than the trash). now 0: the time of the host. */
int trashhost_move(const char *path, const TrashPlace *place, time_t now);

/* trashhost_move(), and for a file on another file system the trash
   trashhost_find() gives for it */
int trashhost_trash(const char *path, const TrashPlace *place, time_t now);

/* An errno of the functions above as the kind of the fault, for the
   requesters of AmigaDOS: errno values of the runtime may differ */
enum {
	TRASH_FAULT_NONE,
	TRASH_FAULT_NOT_FOUND,
	TRASH_FAULT_PROTECTED,
	TRASH_FAULT_READ_ONLY,
	TRASH_FAULT_FULL,
	TRASH_FAULT_IN_USE,
	TRASH_FAULT_NAME,
	TRASH_FAULT_DEVICE,
	TRASH_FAULT_MEMORY,
	TRASH_FAULT_OTHER
};
int trashhost_fault(int err);

/* The free share of the file system of path, 0 to 1 (statvfs, the blocks
   available to the user); -1 when unknown */
double trashhost_free_share(const char *path, void *data);

typedef double (*TrashFreeShare)(const char *path, void *data);

/* Empties trash from its oldest item (DeletionDate, then the name) while
   free_share(trash, data) is below min_free and items are left; an item
   without a valid date counts as the oldest. Returns the number of items
   removed. */
int trashhost_purge(const char *trash, double min_free, TrashFreeShare free_share, void *data);

/* Brings directorysizes of trash up to date: a line "size mtime name" for
   each directory in files/ that has its .trashinfo (size in bytes of the
   blocks used, as du -B1; mtime of the .trashinfo), no line for an item
   that is gone. Written through a new file and a rename. */
void trashhost_update_sizes(const char *trash);

/* The files/ of the trash in the home directory (made by the first
   Delete); 0 when the path does not fit */
int trashhost_home_files(char *out, size_t len);

/* Calls fn for each existing trash directory of the user: the trash in the
   home directory, then those at the top of the block devices mounts lists
   (a file in the form of /proc/self/mounts; NULL for that one) */
void trashhost_each(const char *mounts, void (*fn)(const char *trash, void *data), void *data);

/* A thread that empties the oldest items of each trash while its file
   system has less than min_free free: at the start, every interval seconds
   and after trashhost_watch_kick(), which also brings directorysizes up to
   date. mounts as for trashhost_each(). Returns 0 or an errno. */
int trashhost_watch_start(double min_free, unsigned interval, const char *mounts);
void trashhost_watch_kick(void);
void trashhost_watch_stop(void);

#endif
