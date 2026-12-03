/*
Directory Opus 5
AxRT (Linux) port: applications of the Linux desktop for a file
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc), after the XDG MIME applications specification as GIO
 * reads it: the mimeapps.list files of the configuration directories
 * ($XDG_CONFIG_HOME, then $XDG_CONFIG_DIRS), each one after its desktop's
 * own (mate-mimeapps.list for XDG_CURRENT_DESKTOP=MATE), then mimeapps.list
 * and defaults.list in the applications directories of $XDG_DATA_HOME and
 * $XDG_DATA_DIRS, and the mimeinfo.cache files there.
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_apps_host.h"
#include "linux_launch_host.h"
#include "linux_mime_host.h"

#define MAX_DIRS 16
#define MAX_FILES 64
#define MAX_IDS 64
#define MAX_TYPES 16
#define ID_LEN 128
#define SNIFF_LEN 4096

typedef struct
{
	char files[MAX_FILES][PATH_MAX]; /* association files, first ones win */
	int nfiles;
	char apps[MAX_DIRS][PATH_MAX]; /* applications directories */
	int napps;
	char removed[MAX_IDS][ID_LEN];
	int nremoved;
	char defaults[MAX_IDS][ID_LEN]; /* default candidates of a type, in order */
	int ndefaults;
	char ids[MAX_IDS][ID_LEN];
	int nids;
} Lookup;

/* dir/name without the trailing slashes of dir: a "//" would be the parent
   directory in the AmigaDOS path made from it */
static void add_path(char list[][PATH_MAX], int *n, int max, const char *dir, const char *name)
{
	int len;

	if (*n >= max || !dir || !*dir)
		return;
	for (len = strlen(dir); len > 1 && dir[len - 1] == '/'; len--)
		;
	if (len == 1 && dir[0] == '/')
		len = 0;
	if (*name)
		snprintf(list[(*n)++], PATH_MAX, "%.*s/%s", len, dir, name);
	else
		snprintf(list[(*n)++], PATH_MAX, "%.*s", len ? len : 1, dir);
}

/* Base directories: the user's ($home_env, or $HOME/home_rel), then the
   system's ($sys_env, or sys_default), each followed by name */
static void base_dirs(char list[][PATH_MAX],
					  int *n,
					  int max,
					  const char *home_env,
					  const char *home_rel,
					  const char *sys_env,
					  const char *sys_default,
					  const char *name)
{
	const char *home = getenv("HOME"), *value;
	char dir[PATH_MAX], *copy, *tok, *save = 0;

	if ((value = getenv(home_env)) && *value)
		add_path(list, n, max, value, name);
	else if (home)
	{
		snprintf(dir, sizeof(dir), "%s/%s", home, home_rel);
		add_path(list, n, max, dir, name);
	}
	value = getenv(sys_env);
	if (!(copy = strdup((value && *value) ? value : sys_default)))
		return;
	for (tok = strtok_r(copy, ":", &save); tok; tok = strtok_r(0, ":", &save))
		add_path(list, n, max, tok, name);
	free(copy);
}

#define MAX_DESKS 4

/* In each directory the files of the desktops named in XDG_CURRENT_DESKTOP
   ("ubuntu:GNOME": ubuntu-mimeapps.list, gnome-mimeapps.list), then
   mimeapps.list, then (data directories) defaults.list */
static void add_lists(Lookup *lu, const char *dir, char desks[][96], int ndesks, int data)
{
	int i;

	for (i = 0; i < ndesks; i++)
		add_path(lu->files, &lu->nfiles, MAX_FILES, dir, desks[i]);
	add_path(lu->files, &lu->nfiles, MAX_FILES, dir, "mimeapps.list");
	if (data)
		add_path(lu->files, &lu->nfiles, MAX_FILES, dir, "defaults.list");
}

static void lookup_files(Lookup *lu)
{
	char desks[MAX_DESKS][96], configs[MAX_DIRS][PATH_MAX];
	const char *value = getenv("XDG_CURRENT_DESKTOP");
	int nconfigs = 0, ndesks = 0, i, k;

	/* The desktops named, in lower case */
	while (value && *value && ndesks < MAX_DESKS)
	{
		char desk[64];

		for (k = 0; value[k] && value[k] != ':' && k < (int)sizeof(desk) - 1; k++)
			desk[k] = tolower((unsigned char)value[k]);
		desk[k] = 0;
		if (*desk)
			snprintf(desks[ndesks++], sizeof(desks[0]), "%s-mimeapps.list", desk);
		value = strchr(value, ':');
		if (value)
			value++;
	}

	base_dirs(configs, &nconfigs, MAX_DIRS, "XDG_CONFIG_HOME", ".config", "XDG_CONFIG_DIRS", "/etc/xdg", "");
	for (i = 0; i < nconfigs; i++)
		add_lists(lu, configs[i], desks, ndesks, 0);
	base_dirs(lu->apps,
			  &lu->napps,
			  MAX_DIRS,
			  "XDG_DATA_HOME",
			  ".local/share",
			  "XDG_DATA_DIRS",
			  "/usr/local/share:/usr/share",
			  "applications");
	for (i = 0; i < lu->napps; i++)
		add_lists(lu, lu->apps[i], desks, ndesks, 1);
}

static int in_list(char list[][ID_LEN], int n, const char *id)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(list[i], id))
			return 1;
	return 0;
}

static void add_removed(Lookup *lu, const char *id)
{
	if (lu->nremoved < MAX_IDS && strlen(id) < ID_LEN && !in_list(lu->removed, lu->nremoved, id))
		strcpy(lu->removed[lu->nremoved++], id);
}

static void add_default(Lookup *lu, const char *id)
{
	if (lu->ndefaults < MAX_IDS && strlen(id) < ID_LEN && !in_list(lu->defaults, lu->ndefaults, id))
		strcpy(lu->defaults[lu->ndefaults++], id);
}

static void add_id(Lookup *lu, const char *id)
{
	if (lu->nids < MAX_IDS && strlen(id) < ID_LEN && !in_list(lu->removed, lu->nremoved, id) &&
		!in_list(lu->ids, lu->nids, id))
		strcpy(lu->ids[lu->nids++], id);
}

/* Desktop ids of the key mime ("text/plain=a.desktop;b.desktop;") in a
   section of a key file */
static void read_ids(const char *path,
					 const char *section,
					 const char *mime,
					 Lookup *lu,
					 void (*add)(Lookup *, const char *))
{
	char line[4096], *ptr, *end;
	size_t len = strlen(mime);
	int in = 0;
	FILE *file;

	if (!(file = fopen(path, "r")))
		return;
	while (fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[')
		{
			in = !strcmp(line, section);
			continue;
		}
		if (!in || strncmp(line, mime, len) || line[len] != '=')
			continue;
		for (ptr = line + len + 1; *ptr; ptr = end + 1)
		{
			if ((end = strchr(ptr, ';')))
				*end = 0;
			if (*ptr)
				add(lu, ptr);
			if (!end)
				break;
		}
	}
	fclose(file);
}

/* Host path of a desktop id */
static int desktop_file(Lookup *lu, const char *id, char *out)
{
	struct stat st;
	int i;

	for (i = 0; i < lu->napps; i++)
	{
		snprintf(out, PATH_MAX, "%s/%s", lu->apps[i], id);
		if (stat(out, &st) == 0 && S_ISREG(st.st_mode))
			return 1;
	}
	return 0;
}

/* A program of TryExec: an absolute path, or a name found in PATH */
static int program_exists(const char *prog)
{
	char path[PATH_MAX], *copy, *tok, *save = 0;
	const char *value = getenv("PATH");
	int found = 0;

	if (strchr(prog, '/'))
		return access(prog, X_OK) == 0;
	if (!(copy = strdup((value && *value) ? value : "/usr/local/bin:/usr/bin:/bin")))
		return 1;
	for (tok = strtok_r(copy, ":", &save); tok && !found; tok = strtok_r(0, ":", &save))
	{
		snprintf(path, sizeof(path), "%s/%s", tok, prog);
		found = access(path, X_OK) == 0;
	}
	free(copy);
	return found;
}

/* The language of the session's messages ("pl_PL"), for localised names */
static void session_language(char *out, int len)
{
	const char *value = getenv("DOPUS_HOST_LC_ALL");

	/* run-dopus keeps the session's LC_ALL as "+value", or "-" when unset */
	if (value)
		value = (value[0] == '+' && value[1]) ? value + 1 : 0;
	else
		value = getenv("LC_ALL");
	if (!value || !*value)
		value = getenv("LC_MESSAGES");
	if (!value || !*value)
		value = getenv("LANG");
	if (!value || !*value || !strcmp(value, "C") || !strncmp(value, "C.", 2) || !strcmp(value, "POSIX"))
		value = "";
	snprintf(out, len, "%s", value);
	out[strcspn(out, ".@")] = 0;
}

/* Name of an application; 0 for an entry that is no application, is
   hidden (deleted) or whose TryExec program is missing, and, when listed is
   set, for one not to be shown in menus (NoDisplay), which GIO still opens
   files with. files (when not 0) tells whether its Exec line takes files or
   URLs (%f, %F, %u, %U) */
static int read_entry(const char *path, const char *lang, char *name, int len, int *files, int listed)
{
	char line[1024], key[64], *value;
	int in = 0, app = 0, hidden = 0, best = 0, quality;
	size_t full = strlen(lang), shortlen = strcspn(lang, "_");
	FILE *file;

	if (files)
		*files = 0;
	if (!(file = fopen(path, "r")))
		return 0;
	while (fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[')
		{
			in = !strcmp(line, "[Desktop Entry]");
			continue;
		}
		if (!in || !(value = strchr(line, '=')))
			continue;
		*value++ = 0;
		if (!strcmp(line, "Type"))
			app = !strcmp(value, "Application");
		else if ((!strcmp(line, "Hidden") || (listed && !strcmp(line, "NoDisplay"))) && !strcmp(value, "true"))
			hidden = 1;
		else if (!strcmp(line, "TryExec") && *value && !program_exists(value))
			hidden = 1;
		else if (!strcmp(line, "Exec") && files)
			*files = strstr(value, "%f") || strstr(value, "%F") || strstr(value, "%u") || strstr(value, "%U");
		else if (!strncmp(line, "Name", 4))
		{
			quality = 0;
			if (!line[4])
				quality = 1;
			else if (full)
			{
				snprintf(key, sizeof(key), "Name[%.*s]", (int)shortlen, lang);
				if (!strcmp(line, key))
					quality = 2;
				snprintf(key, sizeof(key), "Name[%s]", lang);
				if (full > shortlen && !strcmp(line, key))
					quality = 3;
			}
			if (quality > best)
			{
				best = quality;
				snprintf(name, len, "%s", value);
			}
		}
	}
	fclose(file);
	return app && !hidden && best;
}

/* The file's MIME type, as GIO gives it */
static const char *file_type(const char *path)
{
	unsigned char data[SNIFF_LEN];
	const char *base = strrchr(path, '/');
	struct stat st;
	int fd, len = -1;

	if (stat(path, &st) != 0)
		return "application/octet-stream";
	if (S_ISREG(st.st_mode) && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0)
	{
		len = read(fd, data, sizeof(data));
		close(fd);
	}
	return mimehost_type(
		base ? base + 1 : path, S_ISDIR(st.st_mode), (st.st_mode & 0111) != 0, (long)st.st_size, data, len);
}

int appshost_is_video(const char *path)
{
	return !strncmp(file_type(path), "video/", 6);
}

/* appshost_for_file(); with listed clear also the applications not shown in
   menus */
static int apps_for_file(const char *path, LinuxApp *apps, int max, char *mime, int mimelen, int listed)
{
	const char *types[MAX_TYPES], *type;
	char lang[32], desktop[PATH_MAX], name[128];
	Lookup *lu;
	int ntypes, count = 0, t, f, i;

	type = file_type(path);
	if (mime)
		snprintf(mime, mimelen, "%s", type);
	if (!(lu = calloc(1, sizeof(Lookup))))
		return 0;
	lookup_files(lu);
	ntypes = mimehost_supertypes(type, types, MAX_TYPES);

	session_language(lang, sizeof(lang));
	for (t = 0; t < ntypes; t++)
	{
		for (f = 0; f < lu->nfiles; f++)
			read_ids(lu->files[f], "[Removed Associations]", types[t], lu, add_removed);
		/* The default: the first one named, in the order of the files, that is
		   installed, shown and not removed */
		lu->ndefaults = 0;
		for (f = 0; f < lu->nfiles; f++)
			read_ids(lu->files[f], "[Default Applications]", types[t], lu, add_default);
		for (i = 0; i < lu->ndefaults; i++)
			if (!in_list(lu->removed, lu->nremoved, lu->defaults[i]) && desktop_file(lu, lu->defaults[i], desktop) &&
				read_entry(desktop, lang, name, sizeof(name), 0, listed))
			{
				add_id(lu, lu->defaults[i]);
				break;
			}
		for (f = 0; f < lu->nfiles; f++)
			read_ids(lu->files[f], "[Added Associations]", types[t], lu, add_id);
		for (i = 0; i < lu->napps; i++)
		{
			snprintf(desktop, sizeof(desktop), "%s/mimeinfo.cache", lu->apps[i]);
			read_ids(desktop, "[MIME Cache]", types[t], lu, add_id);
		}
	}

	for (i = 0; i < lu->nids && count < max; i++)
	{
		if (!desktop_file(lu, lu->ids[i], desktop) || !read_entry(desktop, lang, name, sizeof(name), 0, listed) ||
			strlen(desktop) >= sizeof(apps[count].desktop))
			continue;
		snprintf(apps[count].name, sizeof(apps[count].name), "%s", name);
		strcpy(apps[count].desktop, desktop);
		count++;
	}

	free(lu);
	return count;
}

int appshost_for_file(const char *path, LinuxApp *apps, int max, char *mime, int mimelen)
{
	return apps_for_file(path, apps, max, mime, mimelen, 1);
}

int appshost_opens(const char *path)
{
	LinuxApp app;

	return apps_for_file(path, &app, 1, 0, 0, 0) > 0;
}

static int compare_names(const void *a, const void *b)
{
	return strcasecmp(((const LinuxApp *)a)->name, ((const LinuxApp *)b)->name);
}

#define MAX_SEEN 2048

int appshost_all(LinuxApp *apps, int max, const LinuxApp *skip, int nskip)
{
	char lang[32], desktop[PATH_MAX], name[128], (*seen)[ID_LEN];
	Lookup *lu;
	DIR *dir;
	struct dirent *entry;
	int count = 0, nseen = 0, i, k, files;

	lu = calloc(1, sizeof(Lookup));
	seen = calloc(MAX_SEEN, ID_LEN);
	if (!lu || !seen)
	{
		free(lu);
		free(seen);
		return 0;
	}
	lookup_files(lu);
	session_language(lang, sizeof(lang));

	/* The first directory with a desktop id has it: an entry of the user's
	   that hides one of the system hides it */
	for (i = 0; i < lu->napps; i++)
	{
		if (!(dir = opendir(lu->apps[i])))
			continue;
		while ((entry = readdir(dir)) && count < max)
		{
			size_t len = strlen(entry->d_name);

			if (len <= 8 || strcmp(entry->d_name + len - 8, ".desktop") || len >= ID_LEN ||
				in_list(seen, nseen, entry->d_name))
				continue;
			if (nseen < MAX_SEEN)
				strcpy(seen[nseen++], entry->d_name);
			snprintf(desktop, sizeof(desktop), "%s/%s", lu->apps[i], entry->d_name);
			if (!read_entry(desktop, lang, name, sizeof(name), &files, 1) || !files ||
				strlen(desktop) >= sizeof(apps[count].desktop))
				continue;
			for (k = 0; k < nskip && strcmp(strrchr(skip[k].desktop, '/') + 1, entry->d_name); k++)
				;
			if (k < nskip)
				continue;
			snprintf(apps[count].name, sizeof(apps[count].name), "%s", name);
			strcpy(apps[count].desktop, desktop);
			count++;
		}
		closedir(dir);
	}
	free(seen);
	free(lu);

	qsort(apps, count, sizeof(LinuxApp), compare_names);
	return count;
}

int appshost_desktop_name(const char *desktop, char *name, int len)
{
	char lang[32];

	session_language(lang, sizeof(lang));
	name[0] = 0;
	read_entry(desktop, lang, name, len, 0, 1);
	return name[0] != 0;
}

int appshost_launch(const char *desktop, const char *dir, const char *file)
{
	char *argv[5];

	argv[0] = "gio";
	argv[1] = "launch";
	argv[2] = (char *)desktop;
	argv[3] = (char *)file;
	argv[4] = 0;
	return launchhost_spawn(dir, argv);
}
