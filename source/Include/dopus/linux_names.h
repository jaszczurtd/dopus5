/*

Directory Opus 5
AxRT (Linux) port: Linux names in AmigaDOS paths

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_NAMES_H
#define DOPUS_LINUX_NAMES_H

#ifdef DOPUS_AXRT

	/* AmigaDOS reads ':' as the end of a volume name, Linux names may hold it:
	   the runtime gives each ':' of a Linux name as U+F03A and draws it as ':'
	   (<dos/hostnames.h>). A Linux path goes on a volume with linux_amiga_path()
	   or linux_root_path(); an AmigaDOS path on its way to Linux takes
	   HostNameFromAmiga() after its volume. */

	#include <string.h>
	#include <strings.h>
	#include <dos/hostnames.h>

/* volume (with its ':', "ROOT:") and the Linux path rest in out (size
   bytes), each ':' of rest as U+F03A; FALSE (out empty) when it does not fit */
static inline BOOL linux_amiga_path(char *out, size_t size, const char *volume, const char *rest)
{
	size_t len = strlen(volume);

	if (len >= size || HostNameToAmiga(out + len, size - len, rest) >= size - len)
	{
		if (size)
			out[0] = 0;
		return FALSE;
	}
	memcpy(out, volume, len);
	return TRUE;
}

/* The absolute Linux path host on ROOT: (linux_amiga_path()); FALSE also for
   a path that is not absolute */
static inline BOOL linux_root_path(char *out, size_t size, const char *host)
{
	if (!host || host[0] != '/')
	{
		if (size)
			out[0] = 0;
		return FALSE;
	}
	return linux_amiga_path(out, size, "ROOT:", host + 1);
}

/* The length of linux_root_path() for an absolute Linux path, without the 0 */
static inline size_t linux_root_length(const char *host)
{
	return sizeof("ROOT:") - 1 + HostNameAmigaLength(host + 1);
}

/* An AmigaDOS path on ROOT: (as NameFromLock() gives it) as its Linux path,
   in place: "ROOT:x" gives "/x", each U+F03A as ':'. FALSE (path as it is)
   for a path on another volume */
static inline BOOL linux_host_of_root(char *path)
{
	if (strncasecmp(path, "ROOT:", sizeof("ROOT:") - 1))
		return FALSE;
	path[0] = '/';
	memmove(path + 1, path + sizeof("ROOT:") - 1, HostNameFromAmiga(path + sizeof("ROOT:") - 1) + 1);
	return TRUE;
}

#endif
#endif
