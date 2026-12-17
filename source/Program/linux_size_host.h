/*

Directory Opus 5
AxRT (Linux) port: the size of what Copy will read, counted before it starts

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_SIZE_HOST_H
#define DOPUS_LINUX_SIZE_HOST_H

/* Adds to *total the bytes of the regular files at and below a host path:
   symbolic links count as links, mounted file systems inside a directory
   do not count. Returns 1, or 0 when the size stays unknown: the path is on
   a network or FUSE file system, cannot be read, or the count goes past
   *entries_left entries (which it lowers by those it saw). */
int sizehost_add(const char *path, unsigned long long *total, unsigned long *entries_left);

#endif
