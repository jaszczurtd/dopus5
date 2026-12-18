/*
Directory Opus 5
AxRT (Linux) port: paths of listers in the notation of Linux, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dos/hostnames.h>
#include "linux_path_text_host.h"

#define ROOT_VOLUME "ROOT:"
#define ROOT_LENGTH (sizeof(ROOT_VOLUME) - 1)
/* The device of AxRT whose volume is ROOT: (DevNameFromLock() names paths
   by it) */
#define ROOT_DEVICE "EMU:"
#define ROOT_DEVICE_LENGTH (sizeof(ROOT_DEVICE) - 1)

// No text that fits: out empty, -1
static int pathtext_none(char *out, size_t size)
{
	if (size)
		out[0] = 0;
	return -1;
}

// Copies len bytes of text and ends them: the length, or -1 (out empty)
static int pathtext_copy(char *out, size_t size, const char *text, size_t len)
{
	if (len >= size)
		return pathtext_none(out, size);
	memmove(out, text, len);
	out[len] = 0;
	return (int)len;
}

size_t pathtext_on_root(const char *path)
{
	if (path && !strncasecmp(path, ROOT_VOLUME, ROOT_LENGTH))
		return ROOT_LENGTH;
	if (path && !strncasecmp(path, ROOT_DEVICE, ROOT_DEVICE_LENGTH))
		return ROOT_DEVICE_LENGTH;
	return 0;
}

int pathtext_shown(const char *path, char *out, size_t size)
{
	size_t skip = pathtext_on_root(path);

	if (!path)
		path = "";
	if (!skip)
		return pathtext_copy(out, size, path, strlen(path));
	if (size < 2)
		return pathtext_none(out, size);
	out[0] = '/';
	int len = pathtext_copy(out + 1, size - 1, path + skip, strlen(path + skip));
	return len < 0 ? pathtext_none(out, size) : (int)HostNameFromAmiga(out + 1) + 1;
}

// Adds the components of an absolute Linux path to out (after "ROOT:"),
// cleaned up, each ':' of a name as U+F03A; FALSE when they do not fit
static int pathtext_add(char *out, size_t size, size_t *len, const char *path)
{
	while (*path)
	{
		size_t n;

		while (*path == '/')
			path++;
		if (!(n = strcspn(path, "/")))
			break;
		if (n == 1 && path[0] == '.')
			;
		else if (n == 2 && path[0] == '.' && path[1] == '.')
		{
			// back to the "/" before the last component, not past "ROOT:"
			while (*len > ROOT_LENGTH && out[*len - 1] != '/')
				(*len)--;
			if (*len > ROOT_LENGTH)
				(*len)--;
		}
		else
		{
			size_t need = n + (*len > ROOT_LENGTH);
			for (size_t i = 0; i < n; i++)
				need += path[i] == ':' ? HOSTNAME_COLON_SIZE - 1 : 0;
			if (*len + need >= size)
				return 0;
			if (*len > ROOT_LENGTH)
				out[(*len)++] = '/';
			for (size_t i = 0; i < n; i++)
				if (path[i] == ':')
				{
					memcpy(out + *len, HOSTNAME_COLON_UTF8, HOSTNAME_COLON_SIZE);
					*len += HOSTNAME_COLON_SIZE;
				}
				else
					out[(*len)++] = path[i];
		}
		path += n;
	}
	return 1;
}

int pathtext_entered(const char *text, const char *home, char *out, size_t size)
{
	size_t len = ROOT_LENGTH;
	const char *rest;

	if (!text)
		text = "";
	if (text[0] == '/')
		rest = text;
	else if (text[0] == '~' && (!text[1] || text[1] == '/') && home && home[0] == '/')
		rest = text + 1;
	else
		return pathtext_copy(out, size, text, strlen(text));

	if (size <= ROOT_LENGTH)
		return pathtext_none(out, size);
	memcpy(out, ROOT_VOLUME, ROOT_LENGTH);
	if ((rest != text && !pathtext_add(out, size, &len, home)) || !pathtext_add(out, size, &len, rest))
		return pathtext_none(out, size);
	// A trailing "/" stays, as directories end in buf_ExpandedPath
	if (len > ROOT_LENGTH && text[strlen(text) - 1] == '/')
	{
		if (len + 1 >= size)
			return pathtext_none(out, size);
		out[len++] = '/';
	}
	out[len] = 0;
	return (int)len;
}

const char *pathtext_show(const char *path, char *buffer, size_t size)
{
	return pathtext_shown(path, buffer, size) >= 0 ? buffer : path;
}

const char *pathtext_read(const char *text, char *buffer, size_t size)
{
	return pathtext_entered(text, getenv("HOME"), buffer, size) >= 0 ? buffer : text;
}
