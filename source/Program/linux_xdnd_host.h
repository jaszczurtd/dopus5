/*

Directory Opus 5
AxRT (Linux) port: dropping files on windows of Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_XDND_HOST_H
#define LINUX_XDND_HOST_H

/* Results of xdndhost_drop() */
#define XDNDHOST_TAKEN 1	/* the program took the files */
#define XDNDHOST_REFUSED 0	/* no drop target there, or it refused them */
#define XDNDHOST_NO_X11 -1	/* libX11 or the display is not available */

/* Drops files (absolute host paths) on the window of another X11 program at
   root position x,y, as a Linux file manager does (XDND version 5,
   text/uri-list). With Shift held, the target can move the files itself. */
int xdndhost_drop(int x, int y, const char *const *paths, int count);

typedef void (*ClipboardFile)(const char *path, int directory, int link, void *data);

/* Reads local file URIs from the X11 clipboard. Returns 1 for cut, 0 for copy,
   or -1 if the clipboard contains no file list. */
int xdndhost_clipboard_files(ClipboardFile add, void *data, unsigned long *owner);

int xdndhost_can_paste(void);
int xdndhost_offer(const char *dir, const char *const *names, int count, int cut);
int xdndhost_cut(const char *dir, const char *name);
int xdndhost_consume(unsigned long owner);

/* The session task answers requests even when no lister is open. */
int xdndhost_clipboard_init(void);
int xdndhost_clipboard_poll(void);
void xdndhost_clipboard_stop(void);

#endif
