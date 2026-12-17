/*
Directory Opus 5
AxRT (Linux) port: the desktop entry of the launcher: start at login (XDG
autostart) and the program for folders, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc), also in the dialog helper. The environment of the
 * process names the session's XDG directories, as for any Linux program of
 * the session; see linux_autostart_host.h.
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

/* dir (sub, a directory of the user's under it) in out: $<variable>/sub,
   else $HOME/<fallback>/sub; 0 without an absolute variable or HOME, or
   when it does not fit */
static int base_dir(char *out, size_t size, const char *variable, const char *fallback, const char *sub)
{
	const char *base = getenv(variable), *home = getenv("HOME");

	if (base && base[0] == '/')
		return (size_t)snprintf(out, size, "%s%s", base, sub) < size;
	if (home && home[0] == '/')
		return (size_t)snprintf(out, size, "%s/%s%s", home, fallback, sub) < size;
	return 0;
}

/* The user's autostart directory */
static int user_dir(char *out, size_t size)
{
	return base_dir(out, size, "XDG_CONFIG_HOME", ".config", "/autostart");
}

/* 1 for the header of the group (as "[Desktop Entry]"), 0 for that of
   another group, -1 for a line (len bytes) that is no header */
static int header_in(const char *line, size_t len, const char *group)
{
	size_t group_len = strlen(group);

	if (line[0] != '[')
		return -1;
	return len >= group_len && !strncmp(line, group, group_len) &&
		   strspn(line + group_len, " \t\r\n") >= len - group_len;
}

/* header_in() a line that ends with the text */
static int header_of(const char *line, const char *group)
{
	return header_in(line, strlen(line), group);
}

/* header_of() the [Desktop Entry] group */
static int group_header(const char *line)
{
	return header_of(line, GROUP);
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

/* Writes size bytes of data to path in dir, through a temporary file of
   dir renamed over path */
static int
write_atomic(const char *dir, const char *name, const char *path, const char *data, size_t size, char *error, int len)
{
	char temp[PATH_MAX];
	int fd, ok, saved;

	if ((size_t)snprintf(temp, sizeof(temp), "%s/.%s.XXXXXX", dir, name) >= sizeof(temp))
	{
		errno = ENAMETOOLONG;
		return fail(error, len, "cannot write", path);
	}
	if ((fd = mkstemp(temp)) < 0)
		return fail(error, len, "cannot write in", dir);
	ok = 1;
	for (size_t done = 0; ok && done < size;)
	{
		ssize_t wrote = write(fd, data + done, size - done);

		if (wrote > 0)
			done += wrote;
		else if (wrote < 0 && errno != EINTR)
			ok = 0;
	}
	ok = ok && !fchmod(fd, 0644) && !fsync(fd);
	saved = errno;
	if (close(fd) && ok)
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

/* Writes path in dir: the entry without its switches, with the line extra
   (as "Hidden=true\n") after the header of its group when not NULL */
static int write_copy(const char *entry,
					  const char *dir,
					  const char *name,
					  const char *path,
					  const char *extra,
					  char *error,
					  int len)
{
	char *line = NULL, *data = NULL;
	size_t size = 0, data_size = 0;
	ssize_t got;
	int in_group = 0, off, header, ok, saved;
	FILE *in, *out;

	if (!(in = fopen(entry, "r")))
		return fail(error, len, "cannot read", entry);
	if (!(out = open_memstream(&data, &data_size)))
	{
		saved = errno;
		fclose(in);
		errno = saved;
		return fail(error, len, "cannot copy", entry);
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
		if (header == 1 && extra)
			fputs(extra, out);
	}
	ok = !ferror(in);
	saved = errno;
	free(line);
	fclose(in);
	if (fclose(out) && ok)
	{
		ok = 0;
		saved = errno;
	}
	if (!ok)
	{
		free(data);
		errno = saved;
		return fail(error, len, "cannot read", entry);
	}
	ok = write_atomic(dir, name, path, data, data_size, error, len);
	free(data);
	return ok;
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
	return write_copy(entry, dir, name, path, on ? NULL : "Hidden=true\n", error, len);
}

/******************************** Folders ********************************/

#define FOLDER_TYPE "inode/directory"
#define DEFAULTS "[Default Applications]"

/* Is the directory of entry (the part before name) <base>/applications? */
static int applications_of(const char *entry, const char *name, const char *base, size_t base_len)
{
	static const char sub[] = "/applications";
	size_t dir_len = name - 1 - entry;

	while (base_len > 1 && base[base_len - 1] == '/')
		--base_len;
	return dir_len == base_len + sizeof(sub) - 1 && !strncmp(entry, base, base_len) &&
		   !strncmp(entry + base_len, sub, sizeof(sub) - 1);
}

/* Does the entry lie in an applications directory of the desktop, of the
   user ($XDG_DATA_HOME, else $HOME/.local/share) or of the system
   ($XDG_DATA_DIRS, else /usr/local/share and /usr/share)? */
static int in_applications(const char *entry, const char *name)
{
	const char *dirs = getenv("XDG_DATA_DIRS"), *dir, *end;
	char data[PATH_MAX];

	if (base_dir(data, sizeof(data), "XDG_DATA_HOME", ".local/share", "") &&
		applications_of(entry, name, data, strlen(data)))
		return 1;
	if (!dirs || !*dirs)
		dirs = "/usr/local/share:/usr/share";
	for (dir = dirs; *dir; dir = *end ? end + 1 : end)
	{
		end = dir + strcspn(dir, ":");
		if (dir[0] == '/' && applications_of(entry, name, dir, end - dir))
			return 1;
	}
	return 0;
}

/* The file of the user's copy of the entry of a run directory, and its
   directory */
static int copy_path(const char *name, char *dir, char *path, size_t size)
{
	return base_dir(dir, size, "XDG_DATA_HOME", ".local/share", "/applications") &&
		   (size_t)snprintf(path, size, "%s/%s", dir, name) < size;
}

/* The whole file at path (malloc), NULL with errno when it cannot be read */
static char *read_all(const char *path)
{
	FILE *file = fopen(path, "r");
	char *data = NULL, *more;
	size_t size = 0, used = 0, got;
	int failed;

	if (!file)
		return NULL;
	do
	{
		if (size - used < 4097)
		{
			if (!(more = realloc(data, size + 65536)))
			{
				free(data);
				fclose(file);
				errno = ENOMEM;
				return NULL;
			}
			data = more;
			size += 65536;
		}
		got = fread(data + used, 1, size - used - 1, file);
		used += got;
	} while (got);
	failed = ferror(file);
	fclose(file);
	if (failed)
	{
		free(data);
		errno = EIO;
		return NULL;
	}
	data[used] = 0;
	return data;
}

/* The next line of text (to its newline or end) and its length with the
   newline; NULL at the end */
static const char *next_line(const char **text, size_t *len)
{
	const char *line = *text;

	if (!*line)
		return NULL;
	*len = strcspn(line, "\n");
	if (line[*len])
		++*len;
	*text = line + *len;
	return line;
}

/* Does the line (len bytes) set the key of folders? *value is the value */
static int folder_line(const char *line, size_t len, const char **value)
{
	size_t at = sizeof(FOLDER_TYPE) - 1;

	if (len <= at || strncmp(line, FOLDER_TYPE, at))
		return 0;
	at += strspn(line + at, " \t");
	if (at >= len || line[at] != '=')
		return 0;
	++at;
	*value = line + at + strspn(line + at, " \t");
	return 1;
}

/* The value of folders in the defaults of the text of a mimeapps.list,
   without the end of its line (malloc); NULL when it has none */
static char *folder_default(const char *text)
{
	const char *line, *value;
	size_t len;
	int in_group = 0, header;

	while ((line = next_line(&text, &len)))
	{
		if ((header = header_in(line, len, DEFAULTS)) >= 0)
			in_group = header;
		else if (in_group && folder_line(line, len, &value))
		{
			size_t value_len = line + len - value;

			while (value_len && strchr(" \t\r\n", value[value_len - 1]))
				--value_len;
			return strndup(value, value_len);
		}
	}
	return NULL;
}

/* Is name the first desktop entry of the value (entries end with ";")? */
static int first_is(const char *value, const char *name)
{
	size_t len = strcspn(value, ";");

	while (len && (value[len - 1] == ' ' || value[len - 1] == '\t'))
		--len;
	return len == strlen(name) && !strncmp(value, name, len);
}

/* The text of the mimeapps.list with folders set to value, or without the
   key for NULL (malloc) */
static char *with_default(const char *text, const char *value)
{
	const char *line, *old;
	char *data = NULL;
	size_t size = 0, len;
	int in_group = 0, header, done = !value;
	FILE *out = open_memstream(&data, &size);

	if (!out)
		return NULL;
	while ((line = next_line(&text, &len)))
	{
		if ((header = header_in(line, len, DEFAULTS)) >= 0)
			in_group = header;
		else if (in_group && folder_line(line, len, &old))
			continue;
		fwrite(line, 1, len, out);
		if (line[len - 1] != '\n')
			fputc('\n', out);
		if (header == 1 && !done)
		{
			fprintf(out, FOLDER_TYPE "=%s\n", value);
			done = 1;
		}
	}
	if (!done)
		fprintf(out, "%s" DEFAULTS "\n" FOLDER_TYPE "=%s\n", ftell(out) > 0 ? "\n" : "", value);
	if (fclose(out))
	{
		free(data);
		return NULL;
	}
	return data;
}

/* The user's mimeapps.list and its directory; 0 when they do not fit */
static int list_path(char *dir, char *path, size_t size)
{
	return base_dir(dir, size, "XDG_CONFIG_HOME", ".config", "") &&
		   (size_t)snprintf(path, size, "%s/mimeapps.list", dir) < size;
}

/* The file that keeps the value folders had before, and its directory */
static int previous_path(char *dir, char *path, size_t size)
{
	return base_dir(dir, size, "XDG_CONFIG_HOME", ".config", "/dopus5") &&
		   (size_t)snprintf(path, size, "%s/folders-previous", dir) < size;
}

/* The text of the user's mimeapps.list (malloc; "" when there is none),
   NULL with the reason in error */
static char *read_list(const char *path, char *error, int len)
{
	char *text = read_all(path);

	if (!text && errno == ENOENT)
		text = strdup("");
	if (!text)
		fail(error, len, "cannot read", path);
	return text;
}

int foldershost_state(void)
{
	const char *name;
	char dir[PATH_MAX], path[PATH_MAX], *text, *value;
	int on;

	if (!entry_path(&name))
		return -1;
	if (!list_path(dir, path, sizeof(dir)) || !(text = read_all(path)))
		return 0;
	value = folder_default(text);
	on = value && first_is(value, name);
	free(value);
	free(text);
	return on;
}

/* Sets folders to value (NULL: no key) in the user's mimeapps.list */
static int set_default(char *dir, const char *path, const char *text, const char *value, char *error, int len)
{
	char *data;
	int ok;

	if (!make_dirs(dir))
		return fail(error, len, "cannot make", dir);
	if (!(data = with_default(text, value)))
		return fail(error, len, "cannot write", path);
	ok = write_atomic(dir, "mimeapps.list", path, data, strlen(data), error, len);
	free(data);
	return ok;
}

int foldershost_set(int on, char *error, int len)
{
	const char *name, *entry = entry_path(&name);
	char dir[PATH_MAX], path[PATH_MAX], keep_dir[PATH_MAX], keep[PATH_MAX], apps[PATH_MAX], copy[PATH_MAX];
	char *text, *value, *previous;
	int ours, ok = 1;

	if (!entry)
	{
		snprintf(error, len, "no desktop entry of the launcher (DOPUS_AUTOSTART_ENTRY)");
		return 0;
	}
	if (!list_path(dir, path, sizeof(dir)) || !previous_path(keep_dir, keep, sizeof(keep)) ||
		!copy_path(name, apps, copy, sizeof(copy)))
	{
		snprintf(error, len, "no configuration directory (XDG_CONFIG_HOME, HOME)");
		return 0;
	}
	if (!(text = read_list(path, error, len)))
		return 0;
	value = folder_default(text);
	ours = value && first_is(value, name);
	if (on)
	{
		char entry_value[PATH_MAX + 2];

		// A run directory: a copy in the user's applications, off the menus
		if (!in_applications(entry, name) &&
			(!make_dirs(apps) ? fail(error, len, "cannot make", apps)
							  : !write_copy(entry, apps, name, copy, "NoDisplay=true\n", error, len)))
			ok = 0;
		// The value before, unless it names Linux Opus already
		if (ok && !ours)
		{
			const char *before = value ? value : "";

			ok = make_dirs(keep_dir)
					 ? write_atomic(keep_dir, "folders-previous", keep, before, strlen(before), error, len)
					 : fail(error, len, "cannot make", keep_dir);
		}
		snprintf(entry_value, sizeof(entry_value), "%s;", name);
		ok = ok && set_default(dir, path, text, entry_value, error, len);
	}
	else
	{
		// The value before comes back while folders still name Linux Opus
		if (ours)
		{
			previous = read_all(keep);
			if (previous)
				previous[strcspn(previous, "\r\n")] = 0;
			ok = set_default(dir, path, text, previous && *previous ? previous : NULL, error, len);
			free(previous);
		}
		if (ok && unlink(keep) && errno != ENOENT)
			ok = fail(error, len, "cannot remove", keep);
		if (ok && !in_applications(entry, name) && unlink(copy) && errno != ENOENT)
			ok = fail(error, len, "cannot remove", copy);
	}
	free(value);
	free(text);
	return ok;
}
