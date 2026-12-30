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

/* Whether dest is source itself, by the same path or another one (a hard
   link, a directory reached through a link or mounted twice). A link at the
   end of source counts as itself and as what it leads to; one at the end of
   dest as what it leads to only with follow. 1, 0, or -1 when one of them
   is not there or cannot be told */
int copyhost_same(const char *source, const char *dest, int follow);

/* Makes dest a symbolic link with the target of the link source as it is:
   relative, leading nowhere or to itself. Returns 0 or an errno (EEXIST:
   dest is there). */
int copyhost_copy_link(const char *source, const char *dest);

#endif
