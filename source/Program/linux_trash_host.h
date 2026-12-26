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

/* How long after the start of DOpus the Trash is first checked, in seconds:
   emptying a trash (a network share, a large tree) does not compete with
   the start for the disks */
#define TRASH_FIRST_DELAY 120

/* The nice value of the threads of the Trash: below the tasks of DOpus */
#define TRASH_NICE 10

/* How long trashhost_watch_stop() waits for a thread of the Trash, in
   seconds */
#define TRASH_STOP_WAIT 3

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
	TRASH_FAULT_EXISTS,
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

/* Removes the items of trash whose DeletionDate (local time) is max_age
   seconds or more before now; an item without a valid date stays, and so
   does every item for max_age 0. Returns the number of items removed. */
int trashhost_expire(const char *trash, time_t now, long max_age);

/* Brings directorysizes of trash up to date: a line "size mtime name" for
   each directory in files/ that has its .trashinfo (size in bytes of the
   blocks used, as du -B1; mtime of the .trashinfo), no line for an item
   that is gone. Written through a new file and a rename. */
void trashhost_update_sizes(const char *trash);

/* The files/ of the trash in the home directory (made by the first
   Delete); 0 when the path does not fit */
int trashhost_home_files(char *out, size_t len);

/* trashhost_home_files(), with the trash made when it is missing (the
   Trash of the desktop of DOpus); 0 or an errno */
int trashhost_home_make(char *out, size_t len);

/* path (a Linux path, the slashes at its end aside) is the files/ of a
   trash of the user: of the trash in the home directory, or
   $topdir/.Trash-$uid/files or $topdir/.Trash/$uid/files. Only the text
   counts: nothing on the disk is read. */
int trashhost_is_files(const char *path);

/* The kinds of trashes of trashhost_each() */
#define TRASH_LOCAL 1  /* the home directory and the block devices */
#define TRASH_REMOTE 2 /* network shares: //server/share (SMB), server:path (NFS, SSHFS) */
#define TRASH_ALL (TRASH_LOCAL | TRASH_REMOTE)

/* Calls fn for each existing trash directory of the user of kinds: the
   trash in the home directory, then those at the top of the block devices
   and of the network shares mounts lists (a file in the form of
   /proc/self/mounts; NULL for that one). An automount point is no share:
   its file system shows in mounts once it is mounted. */
void trashhost_each(const char *mounts, int kinds, void (*fn)(const char *trash, void *data), void *data);

/* A trash that holds items: its files/, its top directory ("" for the
   trash in the home directory) and the number of entries in files/ */
typedef struct
{
	char files[4096];
	char top[4096];
	long items;
} TrashUsed;

/* The trashes of trashhost_each() of kinds that hold items, in its order:
   the first max of them into used (NULL for none). Returns how many there
   are, also beyond max. */
int trashhost_used(const char *mounts, int kinds, TrashUsed *used, int max);

/* An item of a trash: its name in files/, where it was (absolute, decoded
   Path), when it was deleted (DeletionDate, seconds since 1970; -1 for
   none), and its file in files/ (lstat(): mode, size, modification time).
   The size of a directory is that of its tree from directorysizes, -1
   while that has none for it. Plain types: the tasks of DOpus read it too. */
typedef struct
{
	const char *name;
	const char *path;
	long long deleted;
	long long size;
	long long modified;
	unsigned int mode;
} TrashEntry;

/* Calls fn for each item of trash (a directory of trashhost_each()) with a
   .trashinfo that tells where it was and a file in files/; the item and its
   strings last for the call. Returns how many there were. */
int trashhost_items(const char *trash, void (*fn)(const TrashEntry *item, void *data), void *data);

/* trashhost_restore(): under a numbered name (name.2.ext) when the place is
   taken */
#define TRASH_RESTORE_NUMBER 1

/* Moves item name of trash back where its .trashinfo says it was, makes the
   directories above it when they are missing and removes the .trashinfo.
   Never replaces a file: EEXIST when the place is taken (unless
   TRASH_RESTORE_NUMBER), EXDEV for another file system (no copy), EINVAL
   for a .trashinfo that does not tell. where (len) gets the path it went
   to. Returns 0 or an errno. */
int trashhost_restore(const char *trash, const char *name, int flags, char *where, size_t len);

/* Removes item name of trash for good: its file in files/ (a directory
   with its tree) and its .trashinfo, which stays while the item does.
   Returns 0 (also for an item that was gone) or an errno. */
int trashhost_remove(const char *trash, const char *name);

/* Removes every item of trash with its .trashinfo, and the .trashinfo
   files without an item; an item that cannot be removed keeps its
   .trashinfo. Returns the number of items removed. */
int trashhost_empty(const char *trash);

/* How far Empty Trash is, of the threads (trashhost_watch_empty()) and of
   others (between trashhost_empty_begin() and trashhost_empty_end()): the
   entries dealt with, directories with all that is in them, per mille of
   those trashhost_empty_count() found before; 0 while they are counted, -1
   when no trash with items is being emptied. It never goes back. */
int trashhost_empty_progress(void);

/* For trashhost_empty() outside the threads: begin, trashhost_empty_count()
   for each trash, trashhost_empty() for each, end */
void trashhost_empty_begin(void);
void trashhost_empty_count(const char *trash);
void trashhost_empty_end(void);

/* Two threads, one for the local trashes (TRASH_LOCAL) and one for those
   of network shares (TRASH_REMOTE), so that a share that does not answer
   holds neither the local trashes nor DOpus. They remove the items of each
   trash older than the age of trashhost_watch_max_age(), and empty the
   oldest items of a trash while its file system (also a network share)
   has less than min_free free: first seconds after the start (0: at once),
   then every interval seconds and after trashhost_watch_kick(), which also
   brings directorysizes up to date (as does a removal). They run at
   TRASH_NICE. mounts as for trashhost_each(). Returns 0 or an errno.
   trashhost_watch_stop() waits at most TRASH_STOP_WAIT seconds for them: a
   thread held by a share that does not answer then ends with the
   process. */
int trashhost_watch_start(double min_free, unsigned interval, unsigned first, const char *mounts);
void trashhost_watch_kick(void);
void trashhost_watch_stop(void);

/* The threads empty each trash (trashhost_empty()), local and remote, at once */
void trashhost_watch_empty(void);

/* The trashes of kinds that held items at the last look of their thread,
   as trashhost_used() gives them: the local ones first. A thread looks at
   its start and after each pass; 0 while the threads do not run. Only the
   threads look into the trashes, so that the tasks of DOpus wait neither
   for a disk nor for a server that does not answer, and a look every few
   seconds does not keep a share of the automounter mounted. The first max
   of them go into used (NULL for none); returns how many there are, also
   beyond max. */
int trashhost_watch_used(int kinds, TrashUsed *used, int max);

/* The age for trashhost_expire() in the threads, in seconds (0: none, as at
   first); they check each trash at once when they run */
void trashhost_watch_max_age(long seconds);

/* A count of the changes of the trashes the threads made or saw, raised
   when each change is done: after a pass after trashhost_watch_kick() or
   trashhost_watch_empty(), a pass that removed items, and a look that
   found another list of trashes with items or other numbers of items (also
   the changes of other programs, at the next look). The Trash views read
   the trashes again when it changes. */
unsigned trashhost_watch_changes(void);

#endif
