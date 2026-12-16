/*
Directory Opus 5
AxRT (Linux) port: the Information window for an object of the Linux file
system, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef ICON_INFO_HOST_H
#define ICON_INFO_HOST_H

/* Host code (glibc). The texts are UTF-8 as Linux gives them; numbers group
   their thousands with the separator DOpus uses. */

#define ICONHOST_TEXT 512
#define ICONHOST_PATH 4096

struct IconHostInfo
{
	char name[ICONHOST_TEXT];	  /* the last part of the path */
	char type[ICONHOST_TEXT];	  /* "Folder (inode/directory)": the comment of
									 shared-mime-info and the MIME type; for a
									 symbolic link "Link to " and its target's */
	char target[ICONHOST_PATH];	  /* a symbolic link: its target; else empty */
	char location[ICONHOST_PATH]; /* the directory it is in */
	char size[ICONHOST_TEXT];	  /* a file: its size; a directory: what is in it */
	char modified[ICONHOST_TEXT];
	char accessed[ICONHOST_TEXT];
	char owner[ICONHOST_TEXT];		 /* user name and number */
	char group[ICONHOST_TEXT];		 /* group name and number */
	char permissions[ICONHOST_TEXT]; /* "-rw-r--r-- (0644)" */
	char volume[ICONHOST_TEXT];		 /* the mount: "/dev/sda2 (ext4) on /" */
	char free_space[ICONHOST_TEXT];	 /* free space of that file system */
	unsigned int mode;				 /* permission bits with set-id and sticky (07777) */
	int directory;					 /* a directory (also through a link) */
	int counted;					 /* a directory: everything in it was counted */
};

/* Fills info for the object at path (an absolute host path). A symbolic link
   shows its own name and location and where it points; type, size, times,
   owner and permissions are its target's (chmod changes the target). The
   contents of a directory are counted (files, directories and the bytes of
   the files below it, as Get sizes counts them) with a budget of budget_ms
   milliseconds, checked between entries. The text says "at least" when the
   time runs out or some entries cannot be read. 0 when the object cannot be
   examined (errno tells why). */
int iconhost_info(const char *path, char separator, int budget_ms, struct IconHostInfo *info);

struct IconHostSpace
{
	char capacity[96], used[96], available[96];
	/* used of used and available together, as the Use% of df: in tenths of
	   a percent rounded up, 0 to 1000; -1 when the file system has no space
	   at all */
	int used_permille;
	int read_only;
};

/* The space of the file system path is on (statvfs()); 0 when it cannot be
   examined */
int iconhost_disk_space(const char *path, char separator, struct IconHostSpace *space);

/* Sets the permission bits (07777) of path; 1 on success, otherwise 0 and
   the reason in error (len bytes, cut to fit) */
int iconhost_set_mode(const char *path, unsigned int mode, char *error, int len);

/* A medium the desktop mounted for a user (UDisks2 mounts it at
   /media/<user>/<name> or /run/media/<user>/<name>), whose name may change:
   path is its mount point itself (slashes at the end aside), mounted from a
   device file (source begins with "/dev/") and not read-only. point is the
   mount point path is on (linux_mount_of()); user NULL means the user this
   process runs as. 1 when so; UDisks2 then decides whether the file system
   can take a new name while it is mounted. */
int iconhost_media_label(const char *path, const char *source, const char *point, int read_only, const char *user);

#endif
