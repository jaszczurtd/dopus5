/*

Directory Opus 5
AxRT (Linux) port: places of the desktop's file managers (bookmarks of GTK,
mounts of GVfs, recently used files), host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host code (glibc), with the environment of the process (HOME, the XDG
 * directories) as any Linux program of the session sees it.
 */

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_places_desktop_host.h"

#define RECENT_STAMP ".dopus-recent"

static int hex_value(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* %XX of a URI in place; 0 for a broken one or a NUL byte */
static int uri_unescape(char *text)
{
	char *src = text, *dst = text;

	while (*src)
	{
		if (*src == '%')
		{
			int high = hex_value(src[1]), low = high < 0 ? -1 : hex_value(src[2]);
			if (low < 0 || (high == 0 && low == 0))
				return 0;
			*dst++ = (char)(high * 16 + low);
			src += 3;
		}
		else
			*dst++ = *src++;
	}
	*dst = 0;
	return 1;
}

/* The local path of a file:// URI (host empty or localhost), decoded */
static int uri_path(const char *uri, char *out, size_t len)
{
	const char *path;

	if (strncmp(uri, "file://", 7))
		return 0;
	path = uri + 7;
	if (!strncmp(path, "localhost/", 10))
		path += 9;
	if (*path != '/' || strlen(path) >= len)
		return 0;
	strcpy(out, path);
	return uri_unescape(out) && out[0] == '/';
}

/* The last part of a path, without the slashes at its end */
static void last_part(const char *path, char *out, size_t len)
{
	size_t end = strlen(path), start;

	while (end > 1 && path[end - 1] == '/')
		end--;
	for (start = end; start > 0 && path[start - 1] != '/'; start--)
		;
	snprintf(out, len, "%.*s", (int)(end - start), path + start);
}

/* A place name has no colon or slash */
static void clean_name(char *name)
{
	for (; *name; name++)
		if (*name == ':' || *name == '/')
			*name = '-';
}

/* A path of the XDG base directories: the variable, else home and rest */
static int xdg_path(char *out, size_t len, const char *variable, const char *home_rest, const char *file)
{
	const char *base = getenv(variable), *home = getenv("HOME");

	if (base && base[0] == '/')
		return snprintf(out, len, "%s/%s", base, file) < (int)len;
	if (!home || home[0] != '/')
		return 0;
	return snprintf(out, len, "%s/%s/%s", home, home_rest, file) < (int)len;
}

int placeshost_bookmarks(const char *file, PlacesHostAdd add, void *data)
{
	char default_file[PATH_MAX], line[PATH_MAX * 2], path[PATH_MAX], name[256];
	int count = 0;
	FILE *f;

	if (!file && !xdg_path(default_file, sizeof(default_file), "XDG_CONFIG_HOME", ".config", "gtk-3.0/bookmarks"))
		return 0;
	if (!(f = fopen(file ? file : default_file, "r")))
		return 0;
	while (fgets(line, sizeof(line), f))
	{
		char *label;
		size_t len = strlen(line);

		while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
			line[--len] = 0;
		if ((label = strchr(line, ' ')))
			*label++ = 0;
		if (!uri_path(line, path, sizeof(path)))
			continue;
		if (label && *label)
			snprintf(name, sizeof(name), "%s", label);
		else
			last_part(path, name, sizeof(name));
		clean_name(name);
		if (!*name)
			continue;
		add(data, name, path);
		count++;
	}
	fclose(f);
	return count;
}

void placeshost_gvfs_name(const char *mount, char *out, int len)
{
	const char *colon = strchr(mount, ':'), *keys[] = {"host=", "server=", "share="};
	char kind[64], value[256];
	size_t k, used;

	if (len < 1)
		return;
	if (!colon || colon == mount || (size_t)(colon - mount) >= sizeof(kind))
	{
		snprintf(out, len, "%s", mount);
		return;
	}
	memcpy(kind, mount, colon - mount);
	kind[colon - mount] = 0;
	if (strlen(kind) > 6 && !strcmp(kind + strlen(kind) - 6, "-share"))
		kind[strlen(kind) - 6] = 0;
	snprintf(out, len, "%s", kind);

	// The server, then the share
	for (k = 0; k < sizeof(keys) / sizeof(keys[0]); k++)
	{
		const char *at = colon + 1;
		size_t keylen = strlen(keys[k]);

		while (at && *at)
		{
			if (!strncmp(at, keys[k], keylen))
			{
				const char *end = strchr(at, ',');
				size_t vlen = end ? (size_t)(end - at - keylen) : strlen(at + keylen);

				if (vlen < sizeof(value))
				{
					memcpy(value, at + keylen, vlen);
					value[vlen] = 0;
					if (!uri_unescape(value))
						break;
					used = strlen(out);
					snprintf(out + used, len - used, " %s", value);
				}
				break;
			}
			at = strchr(at, ',');
			if (at)
				at++;
		}
	}

	// IPv6 servers
	clean_name(out);
}

int placeshost_gvfs(const char *dir, PlacesHostAdd add, void *data)
{
	char default_dir[PATH_MAX], path[PATH_MAX], name[256];
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	struct dirent *entry;
	int count = 0;
	DIR *d;

	if (!dir)
	{
		if (runtime && runtime[0] == '/')
			snprintf(default_dir, sizeof(default_dir), "%s/gvfs", runtime);
		else
			snprintf(default_dir, sizeof(default_dir), "/run/user/%u/gvfs", (unsigned)getuid());
		dir = default_dir;
	}
	if (!(d = opendir(dir)))
		return 0;
	while ((entry = readdir(d)))
	{
		// No stat() here: it would ask the server
		if (entry->d_name[0] == '.' || (entry->d_type != DT_DIR && entry->d_type != DT_UNKNOWN) ||
			snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name) >= (int)sizeof(path))
			continue;
		placeshost_gvfs_name(entry->d_name, name, sizeof(name));
		add(data, name, path);
		count++;
	}
	closedir(d);
	return count;
}

typedef struct
{
	char *path, *modified;
} RecentFile;

static int xml_space(char c)
{
	return c == ' ' || c == '\n' || c == '\t' || c == '\r';
}

/* The value of attribute name in the element at tag (up to its '>'),
   XML entities decoded; NULL for none. Free with free(). */
static char *xml_attribute(const char *tag, const char *name)
{
	const char *end = strchr(tag, '>'), *at = tag;
	size_t nlen = strlen(name);
	char *value, *dst;

	while ((at = strstr(at, name)) && (!end || at < end))
	{
		if (at > tag && xml_space(at[-1]) && !strncmp(at + nlen, "=\"", 2))
		{
			const char *start = at + nlen + 2, *close = strchr(start, '"');

			if (!close || (end && close > end) || !(value = malloc(close - start + 1)))
				return NULL;
			for (dst = value, at = start; at < close;)
			{
				static const struct
				{
					const char *text;
					char c;
				} entities[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
				size_t e;

				for (e = 0; e < sizeof(entities) / sizeof(entities[0]); e++)
					if (!strncmp(at, entities[e].text, strlen(entities[e].text)))
						break;
				if (e < sizeof(entities) / sizeof(entities[0]))
				{
					*dst++ = entities[e].c;
					at += strlen(entities[e].text);
				}
				else
					*dst++ = *at++;
			}
			*dst = 0;
			return value;
		}
		at += nlen;
	}
	return NULL;
}

/* mkdir -p, mode 0700 for the directories it makes */
static int make_dirs(const char *dir)
{
	char path[PATH_MAX], *slash;

	if (snprintf(path, sizeof(path), "%s", dir) >= (int)sizeof(path))
		return 0;
	for (slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/'))
	{
		*slash = 0;
		if (mkdir(path, 0700) && errno != EEXIST)
			return 0;
		*slash = '/';
	}
	return !mkdir(path, 0700) || errno == EEXIST;
}

static int newest_first(const void *a, const void *b)
{
	return strcmp(((const RecentFile *)b)->modified, ((const RecentFile *)a)->modified);
}

/* The local files of the xbel file, newest first, without repeats */
static RecentFile *read_xbel(const char *xbel, int *count)
{
	RecentFile *files = NULL;
	char *text = NULL, *at;
	size_t size = 0, used = 0;
	struct stat st;
	FILE *f;
	int n = 0, max = 0, i, j;

	*count = 0;
	if (stat(xbel, &st) || st.st_size > (16 << 20) || !(f = fopen(xbel, "r")))
		return NULL;
	size = (size_t)st.st_size;
	if (!(text = malloc(size + 1)))
	{
		fclose(f);
		return NULL;
	}
	used = fread(text, 1, size, f);
	fclose(f);
	text[used] = 0;
	for (at = text; (at = strstr(at, "<bookmark")); at++)
	{
		char *href, *modified, path[PATH_MAX];

		if (!xml_space(at[9]))
			continue;
		href = xml_attribute(at, "href");
		modified = xml_attribute(at, "modified");

		if (href && modified && uri_path(href, path, sizeof(path)))
		{
			if (n == max)
			{
				RecentFile *more = realloc(files, sizeof(*files) * (max = max ? max * 2 : 64));
				if (!more)
				{
					free(href);
					free(modified);
					break;
				}
				files = more;
			}
			files[n].path = strdup(path);
			files[n].modified = modified;
			modified = NULL;
			if (files[n].path)
				n++;
			else
				free(files[n].modified);
		}
		free(href);
		free(modified);
	}
	free(text);
	if (n > 1)
		qsort(files, n, sizeof(*files), newest_first);
	for (i = j = 0; i < n; i++)
	{
		int k;

		for (k = 0; k < j && strcmp(files[k].path, files[i].path); k++)
			;
		if (k < j)
		{
			free(files[i].path);
			free(files[i].modified);
		}
		else
			files[j++] = files[i];
	}
	*count = j;
	return files;
}

int placeshost_recent_dir(const char *dir, char *out, int len)
{
	char default_dir[PATH_MAX];
	struct stat st;

	if (!dir)
	{
		if (!xdg_path(default_dir, sizeof(default_dir), "XDG_CACHE_HOME", ".cache", "dopus5/recent"))
			return 0;
		dir = default_dir;
	}
	if ((int)strlen(dir) >= len || strlen(dir) >= PATH_MAX)
		return 0;
	if (lstat(dir, &st) && (errno != ENOENT || !make_dirs(dir) || lstat(dir, &st)))
		return 0;
	if (!S_ISDIR(st.st_mode) || st.st_uid != getuid())
		return 0;
	strcpy(out, dir);
	return 1;
}

int placeshost_recent(const char *xbel, const char *dir, int max, char *out, int len)
{
	char default_xbel[PATH_MAX], stamp_path[PATH_MAX], stamp[64], old[64] = "", link[PATH_MAX];
	struct stat st;
	struct dirent *entry;
	RecentFile *files;
	int count, i, made = 0;
	FILE *f;
	DIR *d;

	if (!xbel && !xdg_path(default_xbel, sizeof(default_xbel), "XDG_DATA_HOME", ".local/share", "recently-used.xbel"))
		return 0;
	xbel = xbel ? xbel : default_xbel;
	if (!placeshost_recent_dir(dir, out, len))
		return 0;
	dir = out;

	// Unchanged since the links were made?
	if (stat(xbel, &st))
		st.st_mtim.tv_sec = st.st_mtim.tv_nsec = st.st_size = 0;
	snprintf(stamp,
			 sizeof(stamp),
			 "%lld.%09ld %lld",
			 (long long)st.st_mtim.tv_sec,
			 (long)st.st_mtim.tv_nsec,
			 (long long)st.st_size);
	if (snprintf(stamp_path, sizeof(stamp_path), "%s/" RECENT_STAMP, dir) >= (int)sizeof(stamp_path))
		return 0;
	if ((f = fopen(stamp_path, "r")))
	{
		if (!fgets(old, sizeof(old), f))
			old[0] = 0;
		fclose(f);
	}
	if (!strcmp(old, stamp))
		return 1;

	// The old links go; nothing else in the directory is touched
	if ((d = opendir(dir)))
	{
		while ((entry = readdir(d)))
			if (snprintf(link, sizeof(link), "%s/%s", dir, entry->d_name) < (int)sizeof(link) && !lstat(link, &st) &&
				S_ISLNK(st.st_mode))
				unlink(link);
		closedir(d);
	}

	files = read_xbel(xbel, &count);
	for (i = 0; i < count; i++)
	{
		if (made < max && !access(files[i].path, F_OK))
		{
			char name[NAME_MAX + 1];
			int copy;

			last_part(files[i].path, name, sizeof(name));
			for (copy = (!*name || !strcmp(name, ".") || !strcmp(name, "..")) ? 100 : 1; copy < 100; copy++)
			{
				int fits = (copy == 1) ? snprintf(link, sizeof(link), "%s/%s", dir, name)
									   : snprintf(link, sizeof(link), "%s/%s (%d)", dir, name, copy);
				if (fits >= (int)sizeof(link))
					break;
				if (!symlink(files[i].path, link))
				{
					made++;
					break;
				}
				if (errno != EEXIST)
					break;
			}
		}
		free(files[i].path);
		free(files[i].modified);
	}
	free(files);

	if ((f = fopen(stamp_path, "w")))
	{
		fputs(stamp, f);
		fclose(f);
	}
	return 1;
}
