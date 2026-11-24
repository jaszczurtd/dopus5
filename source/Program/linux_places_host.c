/*
Directory Opus 5
AxRT (Linux) port: XDG user directories and RAM:, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc). The environment of the process, not the HOME: assign of
 * the runtime (which comes from the password database), names the user's
 * directories, as for any Linux program of the session.
 */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "linux_places_host.h"

int placeshost_user_dir(const char *key, char *out, int len)
{
	const char *home = getenv("HOME"), *config = getenv("XDG_CONFIG_HOME");
	char path[PATH_MAX], line[1024], *value, *end;
	size_t keylen = strlen(key);
	int found = 0;
	FILE *file;

	if (!home || !*home)
		return 0;
	if (config && *config)
		snprintf(path, sizeof(path), "%s/user-dirs.dirs", config);
	else
		snprintf(path, sizeof(path), "%s/.config/user-dirs.dirs", home);

	/* XDG_DESKTOP_DIR="$HOME/Desktop" or "/absolute/path" */
	if ((file = fopen(path, "r")))
	{
		while (!found && fgets(line, sizeof(line), file))
		{
			if (strncmp(line, "XDG_", 4) || strncmp(line + 4, key, keylen) || strncmp(line + 4 + keylen, "_DIR=", 5) ||
				!(value = strchr(line, '"')) || !(end = strchr(++value, '"')))
				continue;
			*end = 0;
			if (!strncmp(value, "$HOME", 5) && (value[5] == '/' || !value[5]))
				found = snprintf(out, len, "%s%s", home, value + 5) < len;
			else if (value[0] == '/')
				found = snprintf(out, len, "%s", value) < len;
		}
		fclose(file);
	}

	/* The default of the specification */
	if (!found && !strcmp(key, "DESKTOP"))
		found = snprintf(out, len, "%s/Desktop", home) < len;

	/* One slash between the parts ($HOME may end in one): "//" would be the
	   parent directory in the AmigaDOS path made from it */
	if (found)
	{
		char *src = out, *dst = out;

		for (; *src; src++)
			if (*src != '/' || dst == out || dst[-1] != '/')
				*dst++ = *src;
		if (dst > out + 1 && dst[-1] == '/')
			dst--;
		*dst = 0;
	}
	return found;
}

int placeshost_ram_dir(char *out, int len)
{
	const char *dir = getenv("AXRT_RAM_MOUNT");

	if (!dir || dir[0] != '/' || strlen(dir) >= (size_t)len)
		return 0;
	strcpy(out, dir);
	return 1;
}
