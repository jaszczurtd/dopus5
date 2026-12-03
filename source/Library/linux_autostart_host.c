/*
Directory Opus 5
AxRT (Linux) port: start at login (XDG autostart), host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc). The environment of the process names the session's
 * XDG directories, as for any Linux program of the session; see
 * linux_autostart_host.h.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_autostart_host.h"

#define GROUP "[Desktop Entry]"
#define GROUP_LEN (sizeof(GROUP) - 1)

/* The entry run-dopus names, and its file name in *name; NULL when none */
static const char *entry_path(const char **name)
{
	const char *path = getenv("DOPUS_AUTOSTART_ENTRY");
	size_t len;

	if (!path || path[0] != '/' || strlen(path) >= PATH_MAX)
		return NULL;
	*name = strrchr(path, '/') + 1;
	len = strlen(*name);
	if (len <= 8 || strcmp(*name + len - 8, ".desktop") || access(path, R_OK))
		return NULL;
	return path;
}

/* The user's autostart directory; 0 without an absolute XDG_CONFIG_HOME or
   HOME, or when it does not fit */
static int user_dir(char *out, size_t size)
{
	const char *config = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");

	if (config && config[0] == '/')
		return (size_t)snprintf(out, size, "%s/autostart", config) < size;
	if (home && home[0] == '/')
		return (size_t)snprintf(out, size, "%s/.config/autostart", home) < size;
	return 0;
}

/* 1 for the header of the [Desktop Entry] group, 0 for that of another
   group, -1 for a line that is no header */
static int group_header(const char *line)
{
	if (line[0] != '[')
		return -1;
	return !strncmp(line, GROUP, GROUP_LEN) && !line[GROUP_LEN + strspn(line + GROUP_LEN, " \t\r\n")];
}

/* The length of the key a line "Key=value" sets (spaces may surround =), 0
   for a comment, a header or a line without =; *value is the value */
static size_t line_key(const char *line, const char **value)
{
	const char *equals = strchr(line, '='), *end;

	if (!equals || line[0] == '#' || line[0] == '[')
		return 0;
	for (end = equals; end > line && (end[-1] == ' ' || end[-1] == '\t'); --end)
		;
	*value = equals + 1 + strspn(equals + 1, " \t");
	return end - line;
}

/* Is the value (the rest of its line) the word? */
static int value_is(const char *value, const char *word)
{
	size_t len = strlen(word);

	return !strncmp(value, word, len) && !value[len + strspn(value + len, " \t\r\n")];
}

/* Does a line of the [Desktop Entry] group switch the entry (Hidden,
   X-<desktop>-Autostart-enabled)? *off tells whether it turns it off */
static int switch_line(const char *line, int *off)
{
	static const char suffix[] = "-Autostart-enabled";
	const size_t suffix_len = sizeof(suffix) - 1;
	const char *value;
	size_t len = line_key(line, &value);

	if (len == 6 && !strncmp(line, "Hidden", 6))
	{
		*off = value_is(value, "true");
		return 1;
	}
	if (len > 2 + suffix_len && !strncmp(line, "X-", 2) && !strncmp(line + len - suffix_len, suffix, suffix_len))
	{
		*off = value_is(value, "false");
		return 1;
	}
	return 0;
}

/* 1 when the session starts the entry in path, 0 when the entry is
   switched off, -1 when it cannot be read */
static int entry_state(const char *path)
{
	FILE *file = fopen(path, "r");
	char *line = NULL;
	size_t size = 0;
	int in_group = 0, on = 1, off, header;

	if (!file)
		return -1;
	while (getline(&line, &size, file) >= 0)
	{
		if ((header = group_header(line)) >= 0)
			in_group = header;
		else if (in_group && switch_line(line, &off) && off)
			on = 0;
	}
	if (ferror(file))
		on = -1;
	free(line);
	fclose(file);
	return on;
}

/* The state of the entry in the first system autostart directory that has
   it; -1 when none has */
static int system_state(const char *name)
{
	const char *dirs = getenv("XDG_CONFIG_DIRS"), *dir, *end;
	char path[PATH_MAX];
	int state;

	if (!dirs || !*dirs)
		dirs = "/etc/xdg";
	for (dir = dirs; *dir; dir = *end ? end + 1 : end)
	{
		end = dir + strcspn(dir, ":");
		if (dir[0] != '/' ||
			(size_t)snprintf(path, sizeof(path), "%.*s/autostart/%s", (int)(end - dir), dir, name) >= sizeof(path))
			continue;
		if ((state = entry_state(path)) >= 0)
			return state;
	}
	return -1;
}

int autostarthost_state(void)
{
	const char *name;
	char dir[PATH_MAX], path[PATH_MAX];
	int state;

	if (!entry_path(&name))
		return -1;
	if (user_dir(dir, sizeof(dir)) && (size_t)snprintf(path, sizeof(path), "%s/%s", dir, name) < sizeof(path) &&
		(state = entry_state(path)) >= 0)
		return state;
	return system_state(name) > 0;
}

/* The reason of a failure, from errno */
static int fail(char *error, int len, const char *what, const char *path)
{
	snprintf(error, len, "%s %s: %s", what, path, strerror(errno));
	return 0;
}

/* mkdir -p, mode 0700 for the directories it makes (XDG base directories) */
static int make_dirs(char *path)
{
	for (char *p = path + 1;; ++p)
		if (*p == '/' || !*p)
		{
			char c = *p;
			int made;

			*p = 0;
			made = !mkdir(path, 0700) || errno == EEXIST;
			*p = c;
			if (!made)
				return 0;
			if (!c)
				return 1;
		}
}

/* Writes path in dir: the entry without its switches, with Hidden=true when
   hidden, through a temporary file renamed over path */
static int
write_copy(const char *entry, const char *dir, const char *name, const char *path, int hidden, char *error, int len)
{
	char temp[PATH_MAX], *line = NULL;
	size_t size = 0;
	ssize_t got;
	int fd, in_group = 0, off, header, ok, saved;
	FILE *in, *out;

	if ((size_t)snprintf(temp, sizeof(temp), "%s/.%s.XXXXXX", dir, name) >= sizeof(temp))
	{
		errno = ENAMETOOLONG;
		return fail(error, len, "cannot write", path);
	}
	if (!(in = fopen(entry, "r")))
		return fail(error, len, "cannot read", entry);
	if ((fd = mkstemp(temp)) < 0 || !(out = fdopen(fd, "w")))
	{
		saved = errno;
		if (fd >= 0)
		{
			close(fd);
			unlink(temp);
		}
		fclose(in);
		errno = saved;
		return fail(error, len, "cannot write in", dir);
	}
	while ((got = getline(&line, &size, in)) >= 0)
	{
		if ((header = group_header(line)) >= 0)
			in_group = header;
		else if (in_group && switch_line(line, &off))
			continue;
		fputs(line, out);
		if (got && line[got - 1] != '\n')
			fputc('\n', out);
		if (header == 1 && hidden)
			fputs("Hidden=true\n", out);
	}
	ok = !ferror(in);
	saved = errno;
	free(line);
	fclose(in);
	if (!ok)
	{
		fclose(out);
		unlink(temp);
		errno = saved;
		return fail(error, len, "cannot read", entry);
	}
	ok = !fchmod(fd, 0644) && !fflush(out) && !fsync(fd);
	saved = errno;
	if (fclose(out) && ok)
	{
		ok = 0;
		saved = errno;
	}
	if (ok && rename(temp, path))
	{
		ok = 0;
		saved = errno;
	}
	if (!ok)
	{
		unlink(temp);
		errno = saved;
		return fail(error, len, "cannot write", path);
	}
	return 1;
}

int autostarthost_set(int on, char *error, int len)
{
	const char *name, *entry = entry_path(&name);
	char dir[PATH_MAX], path[PATH_MAX];

	if (!entry)
	{
		snprintf(error, len, "no desktop entry of the launcher (DOPUS_AUTOSTART_ENTRY)");
		return 0;
	}
	if (!user_dir(dir, sizeof(dir)) || (size_t)snprintf(path, sizeof(path), "%s/%s", dir, name) >= sizeof(path))
	{
		snprintf(error, len, "no autostart directory (XDG_CONFIG_HOME, HOME)");
		return 0;
	}
	// Off, and no system directory starts the entry: the user's copy goes
	if (!on && system_state(name) <= 0)
		return !unlink(path) || errno == ENOENT || fail(error, len, "cannot remove", path);
	if (!make_dirs(dir))
		return fail(error, len, "cannot make", dir);
	return write_copy(entry, dir, name, path, !on, error, len);
}
