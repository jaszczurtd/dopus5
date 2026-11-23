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
   text/uri-list, copy). Waits a few seconds at most for the program. */
int xdndhost_drop(int x, int y, const char *const *paths, int count);

#endif
