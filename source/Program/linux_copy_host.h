/*

Directory Opus 5
AxRT (Linux) port: what Copy and Move find on the host, and the soft links
they copy

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_COPY_HOST_H
#define DOPUS_LINUX_COPY_HOST_H

/* What is at a host path, without following a link at its end. The host is
   case sensitive: a name that differs only in case is another object */
enum {
	COPYHOST_NONE,	  /* nothing of exactly this name */
	COPYHOST_LINK,	  /* a symbolic link, also one that leads nowhere */
	COPYHOST_OTHER,	  /* a file, a directory or another object */
	COPYHOST_UNKNOWN, /* it cannot be told (no access to the directory) */
};
int copyhost_kind(const char *path);

/* Makes dest a symbolic link with the target of the link source as it is:
   relative, leading nowhere or to itself. Returns 0 or an errno (EEXIST:
   dest is there). */
int copyhost_copy_link(const char *source, const char *dest);

#endif
