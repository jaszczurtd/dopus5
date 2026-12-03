/*
Directory Opus 5
AxRT (Linux) port: applications of the Linux desktop for a file
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_APPS_HOST_H
#define LINUX_APPS_HOST_H

typedef struct
{
	char name[128];	   /* Name of the desktop entry, in the language of the session */
	char desktop[512]; /* Host path of the desktop file */
} LinuxApp;

/* The applications of the Linux desktop that open the file (a host path), as
   the "Open With" list of a Linux file manager has them: the default
   application of its MIME type first (mimeapps.list), then the ones added for
   the type and the ones whose desktop entries name it (mimeinfo.cache), then
   the same for the types it is a kind of; without the removed associations,
   hidden entries and entries not to be shown. At most max; returns the count.
   mime receives the file's type when not 0. */
int appshost_for_file(const char *path, LinuxApp *apps, int max, char *mime, int mimelen);

/* Non-zero when the Linux desktop has an application for the file (a host
   path), so that xdg-open opens it: the same lookup, with the applications
   not shown in menus (NoDisplay) too */
int appshost_opens(const char *path);

/* Non-zero for a video file on the Linux file system. */
int appshost_is_video(const char *path);

/* All the applications of the Linux desktop that open files (their Exec line
   takes files or URLs), as the "other applications" of a Linux file
   manager's Open With dialog: desktop entries to be shown, the user's ones
   before the system's of the same id, sorted by name; without those in skip
   (by desktop id). At most max; returns the count. */
int appshost_all(LinuxApp *apps, int max, const LinuxApp *skip, int nskip);

/* Name of the application of a desktop file (host path) in the language of
   the session; 0 when the file has none */
int appshost_desktop_name(const char *desktop, char *name, int len);

/* Starts the application of a desktop file on a file (host paths), in the
   directory dir, through "gio launch"; 0 or an errno value */
int appshost_launch(const char *desktop, const char *dir, const char *file);

#endif
