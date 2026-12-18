/*

Directory Opus 5
AxRT (Linux) port: the mounts of the Linux file system

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_MOUNTS_H
#define DOPUS_LINUX_MOUNTS_H

#ifdef DOPUS_AXRT

	#include <dopus/linux_names.h>

/* Shared by the program (Program/linux_places.c, the device list, the
   launch of Linux programs) and the Disk Info and Icon modules: AxRT shows
   the Linux root as ROOT:, so the list of mounts is ROOT:proc/self/mounts.
   Needs dos.library and string.h. */

/* Undoes the octal escapes (\040 for a space) of /proc/self/mounts */
static inline void linux_mount_unescape(char *str)
{
	char *in = str, *out = str;

	while (*in)
	{
		if (in[0] == '\\' && in[1] >= '0' && in[1] <= '3' && in[2] >= '0' && in[2] <= '7' && in[3] >= '0' &&
			in[3] <= '7')
		{
			*out++ = (char)(((in[1] - '0') << 6) | ((in[2] - '0') << 3) | (in[3] - '0'));
			in += 4;
		}
		else
			*out++ = *in++;
	}
	*out = 0;
}

/* Copies at most len - 1 characters and ends the copy */
static inline void linux_mount_copy(char *to, const char *from, short len)
{
	short n = 0;

	if (!to || len < 1)
		return;
	while (n < len - 1 && from[n])
	{
		to[n] = from[n];
		n++;
	}
	to[n] = 0;
}

/* The mount of a directory of the Linux file system (absolute path): the
   longest mount point it is in (the later mount wins a tie, as it covers the
   earlier one), with the mounted device (source) and the file system type.
   Each output may be 0. FALSE when none. */
static inline BOOL
linux_mount_of(const char *path, char *source, short slen, char *type, short tlen, char *point, short plen)
{
	char line[600];
	short best = -1;
	BPTR file;

	if (!path || path[0] != '/' || !(file = Open("ROOT:proc/self/mounts", MODE_OLDFILE)))
		return FALSE;

	while (FGets(file, line, sizeof(line)))
	{
		char *mnt, *fstype, *end;
		short len;

		// device mountpoint type options ...
		if (!(mnt = strchr(line, ' ')))
			continue;
		*mnt++ = 0;
		if (!(fstype = strchr(mnt, ' ')))
			continue;
		*fstype++ = 0;
		if ((end = strchr(fstype, ' ')))
			*end = 0;
		linux_mount_unescape(line);
		linux_mount_unescape(mnt);

		len = strlen(mnt);
		if (strncmp(path, mnt, len) || (len > 1 && path[len] && path[len] != '/') || len < best)
			continue;
		best = len;
		linux_mount_copy(source, line, slen);
		linux_mount_copy(type, fstype, tlen);
		linux_mount_copy(point, mnt, plen);
	}

	Close(file);
	return (BOOL)(best >= 0);
}

/* The Linux path of an AmigaDOS name (as NameFromLock() gives it) on the
   Linux file system: "ROOT:x" gives "/x", "RAM Disk:x" the directory of the
   host that RAM Disk: is on (DOpus sets dopus/LinuxRamDisk, linux_places.c)
   and x in it, each U+F03A of x as ':' (linux_names.h). FALSE for other
   volumes */
static inline BOOL linux_mount_host_path(const char *name, char *out, short len)
{
	short n;

	if (!strncmp(name, "ROOT:", 5) || !strncmp(name, "root:", 5))
	{
		out[0] = '/';
		linux_mount_copy(out + 1, name + 5, len - 1);
		HostNameFromAmiga(out + 1);
		return TRUE;
	}
	if (strncmp(name, "RAM Disk:", 9) || GetVar("dopus/LinuxRamDisk", out, len, GVF_GLOBAL_ONLY) <= 0 || out[0] != '/')
		return FALSE;
	if (name[9] && (n = strlen(out)) + 2 < len)
	{
		out[n++] = '/';
		linux_mount_copy(out + n, name + 9, len - n);
		HostNameFromAmiga(out + n);
	}
	return TRUE;
}

/* linux_mount_host_path() with the length type of LinuxMountToHost */
static inline BOOL linux_mount_to_host(const char *name, char *out, LONG len)
{
	return len > 0 && len <= 0x7fff && linux_mount_host_path(name, out, (short)len);
}

/* A component of a path that has, as AmigaDOS has it (each ':' of a Linux
   name as U+F03A, linux_names.h), exactly the length of a name in a
   FileInfoBlock: perhaps a longer name of Linux, which the runtime cuts at
   107 bytes */
static inline BOOL linux_mount_cut_component(const char *path)
{
	while (*path)
	{
		size_t n = strcspn(path, "/"), amiga = n;

		for (size_t i = 0; i < n; i++)
			amiga += path[i] == ':' ? HOSTNAME_COLON_SIZE - 1 : 0;
		if (amiga == MAXFILENAMELENGTH - 1)
			return TRUE;
		path += n;
		if (*path)
			path++;
	}
	return FALSE;
}

/* Turns an AmigaDOS name as NameFromLock() gives it into the path of the host
   (len bytes in out); FALSE when the name is not on the Linux file system */
typedef BOOL (*LinuxMountToHost)(const char *name, char *out, LONG len);

/* Host path of an existing object, through NameFromLock() and to_host.
   NameFromLock() builds the path from the names of FileInfoBlocks, which the
   runtime cuts at 107 characters, and the names of Linux are longer (up to
   255 bytes): then the volume or assign of the name goes through
   NameFromLock() and the rest of the name stays as given. buf: buflen bytes
   to work in */
static inline BOOL linux_mount_object_path(const char *name,
										   char *buf,
										   LONG buflen,
										   char *out,
										   LONG len,
										   LinuxMountToHost to_host)
{
	const char *colon = strchr(name, ':');
	BPTR lock;
	BOOL ok;

	if (!(lock = Lock((STRPTR)name, ACCESS_READ)))
		return FALSE;
	ok = NameFromLock(lock, buf, buflen) && to_host(buf, out, len);
	UnLock(lock);

	// A path below a volume or an assign, with a cut name
	if (ok && linux_mount_cut_component(out) && colon && colon[1] && colon - name + 1 < buflen)
	{
		ok = FALSE;
		memcpy(buf, name, colon - name + 1);
		buf[colon - name + 1] = 0;
		if ((lock = Lock(buf, ACCESS_READ)))
		{
			if (NameFromLock(lock, buf, buflen) && to_host(buf, out, len) &&
				strlen(out) + 1 + strlen(colon + 1) < (size_t)len)
			{
				if (out[strlen(out) - 1] != '/')
					strcat(out, "/");
				HostNameFromAmiga(strcpy(out + strlen(out), colon + 1));
				ok = TRUE;
			}
			UnLock(lock);
		}
	}
	return ok;
}

#endif
#endif
