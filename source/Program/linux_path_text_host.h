/*
Directory Opus 5
AxRT (Linux) port: paths of listers in the notation of Linux, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_PATH_TEXT_HOST_H
#define LINUX_PATH_TEXT_HOST_H

#include <stddef.h>

/* The path field of a lister and its history show the paths on ROOT: (the
   Linux root) as Linux paths and take Linux paths typed in. Other volumes
   (RAM Disk:, assigns) and paths of handlers (ftp://) stay as they are. */

/* What the title of a lister and the device list add to the name of the
   volume ROOT:, which is the root of Linux and has nothing to do with the
   user root */
#define PATHTEXT_ROOT_MARK " (/)"

/* The length of the volume part of an AmigaDOS path on ROOT: ("ROOT:x",
   also by the name of its device, "EMU:x", as DevNameFromLock() gives it);
   0 for any other path */
size_t pathtext_on_root(const char *path);

/* path (AmigaDOS) as it shows: a path on ROOT: (pathtext_on_root()) as
   "/x", each U+F03A of its names (a ':' of a Linux name, <dos/hostnames.h>)
   as ':', any other path as it is.
   Returns the length of the text in out, or -1 when it does not fit in
   size bytes (out is then empty). */
int pathtext_shown(const char *path, char *out, size_t size);

/* A path typed in (or taken from the history) as AmigaDOS: an absolute
   Linux path ("/x"), "~" and "~/x" (in home, an absolute Linux path; not
   used when 0) as "ROOT:x", cleaned up as Linux would: repeated "/", "."
   and ".." components (".." of "/" stays "/"); a trailing "/" stays; each
   ':' of a name as U+F03A. Any
   other text as it is, so "ROOT:x", "RAM Disk:x" and "ftp://" work as
   before. out is not text. Returns the length of the text in out, or -1
   when it does not fit in size bytes (out is then empty). */
int pathtext_entered(const char *text, const char *home, char *out, size_t size);

/* For the lister: pathtext_shown() into buffer, and pathtext_entered()
   with the home directory of the session (HOME). They return buffer, or
   the path or text itself when the result does not fit. */
const char *pathtext_show(const char *path, char *buffer, size_t size);
const char *pathtext_read(const char *text, char *buffer, size_t size);

#endif
