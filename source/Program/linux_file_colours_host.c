/*
Directory Opus 5
AxRT (Linux) port: colours of files and folders, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc): a hash table of host paths, and its file in the
 * profile. The caller holds the lock of the table.
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_file_colours_host.h"

#define COLOUR_BUCKETS 256
#define COLOUR_PATH_MAX (PATH_MAX + 256)

typedef struct ColourEntry
{
	struct ColourEntry *next;
	unsigned long rgb;
	size_t len;
	char path[];
} ColourEntry;

struct ColourTable
{
	ColourEntry *bucket[COLOUR_BUCKETS];
	int count;
};

// FNV-1a
static unsigned colour_hash(const char *path, size_t len)
{
	unsigned hash = 2166136261u;

	while (len--)
		hash = (hash ^ (unsigned char)*path++) * 16777619u;
	return hash % COLOUR_BUCKETS;
}

// An absolute path without a new line and without a trailing "/" (but "/"):
// its length, 0 for one that does not fit
static size_t colour_clean(const char *path, char *out)
{
	size_t len;

	if (!path || path[0] != '/' || strchr(path, '\n') || (len = strlen(path)) >= COLOUR_PATH_MAX)
		return 0;
	while (len > 1 && path[len - 1] == '/')
		len--;
	memcpy(out, path, len);
	out[len] = 0;
	return len;
}

// Is path (len) base (baselen) or below it?
static int colour_below(const ColourEntry *entry, const char *base, size_t baselen)
{
	if (baselen == 1)
		return 1;
	return entry->len >= baselen && !memcmp(entry->path, base, baselen) &&
		   (entry->len == baselen || entry->path[baselen] == '/');
}

static ColourEntry **colour_find(ColourTable *table, const char *path, size_t len)
{
	ColourEntry **link = &table->bucket[colour_hash(path, len)];

	for (; *link; link = &(*link)->next)
		if ((*link)->len == len && !memcmp((*link)->path, path, len))
			break;
	return link;
}

static ColourEntry *colour_entry(const char *path, size_t len, unsigned long rgb)
{
	ColourEntry *entry = malloc(sizeof(*entry) + len + 1);

	if (entry)
	{
		entry->next = 0;
		entry->rgb = rgb & 0xffffff;
		entry->len = len;
		memcpy(entry->path, path, len + 1);
	}
	return entry;
}

// Puts an entry in the table in place of one with its path
static void colour_insert(ColourTable *table, ColourEntry *entry)
{
	ColourEntry **link = colour_find(table, entry->path, entry->len);

	if (*link)
	{
		ColourEntry *old = *link;

		entry->next = old->next;
		free(old);
	}
	else
	{
		entry->next = 0;
		table->count++;
	}
	*link = entry;
}

// Detaches the entries at base and below it into a list
static ColourEntry *colour_detach(ColourTable *table, const char *base, size_t baselen)
{
	ColourEntry *list = 0;
	int b;

	for (b = 0; b < COLOUR_BUCKETS; b++)
	{
		ColourEntry **link = &table->bucket[b];

		while (*link)
		{
			ColourEntry *entry = *link;

			if (colour_below(entry, base, baselen))
			{
				*link = entry->next;
				entry->next = list;
				list = entry;
				table->count--;
			}
			else
				link = &entry->next;
		}
	}
	return list;
}

static int colour_free_list(ColourEntry *list)
{
	int count = 0;

	while (list)
	{
		ColourEntry *next = list->next;

		free(list);
		list = next;
		count++;
	}
	return count;
}

ColourTable *colourhost_new(void)
{
	return calloc(1, sizeof(ColourTable));
}

void colourhost_free(ColourTable *table)
{
	int b;

	if (!table)
		return;
	for (b = 0; b < COLOUR_BUCKETS; b++)
		colour_free_list(table->bucket[b]);
	free(table);
}

int colourhost_count(const ColourTable *table)
{
	return table->count;
}

long colourhost_get(const ColourTable *table, const char *dir, const char *name)
{
	char path[COLOUR_PATH_MAX];
	size_t len;
	ColourEntry *entry;

	if (!table->count || !dir || !name || !*name)
		return -1;
	len = strlen(dir);
	while (len > 1 && dir[len - 1] == '/')
		len--;
	if (dir[0] != '/' || len + strlen(name) + 2 > sizeof(path))
		return -1;
	memcpy(path, dir, len);
	if (len > 1)
		path[len++] = '/';
	strcpy(path + len, name);
	len += strlen(name);
	entry = *colour_find((ColourTable *)table, path, len);
	return entry ? (long)entry->rgb : -1;
}

int colourhost_set(ColourTable *table, const char *path, unsigned long rgb)
{
	char clean[COLOUR_PATH_MAX];
	size_t len = colour_clean(path, clean);
	ColourEntry *entry;

	if (!len)
		return -1;
	if ((entry = *colour_find(table, clean, len)) && entry->rgb == (rgb & 0xffffff))
		return 0;
	if (!(entry = colour_entry(clean, len, rgb)))
		return -1;
	colour_insert(table, entry);
	return 1;
}

int colourhost_unset(ColourTable *table, const char *path)
{
	char clean[COLOUR_PATH_MAX];
	size_t len = colour_clean(path, clean);
	ColourEntry **link, *entry;

	if (!len || !*(link = colour_find(table, clean, len)))
		return 0;
	entry = *link;
	*link = entry->next;
	free(entry);
	table->count--;
	return 1;
}

int colourhost_remove(ColourTable *table, const char *path)
{
	char clean[COLOUR_PATH_MAX];
	size_t len = colour_clean(path, clean);

	return len ? colour_free_list(colour_detach(table, clean, len)) : 0;
}

int colourhost_move(ColourTable *table, const char *from, const char *to)
{
	char base[COLOUR_PATH_MAX], dest[COLOUR_PATH_MAX];
	size_t baselen = colour_clean(from, base), destlen = colour_clean(to, dest);
	ColourEntry *moved = 0, *entry;
	int count = 0, b;

	if (!baselen || !destlen)
		return 0;
	if (baselen == destlen && !memcmp(base, dest, baselen))
		return 0;

	// The new entries first, so that a lack of memory changes nothing
	for (b = 0; b < COLOUR_BUCKETS; b++)
		for (entry = table->bucket[b]; entry; entry = entry->next)
		{
			ColourEntry *copy;

			if (!colour_below(entry, base, baselen))
				continue;
			if (destlen + entry->len - baselen >= COLOUR_PATH_MAX)
				continue;
			memcpy(dest + destlen, entry->path + baselen, entry->len - baselen + 1);
			if (!(copy = colour_entry(dest, destlen + entry->len - baselen, entry->rgb)))
			{
				colour_free_list(moved);
				return -1;
			}
			copy->next = moved;
			moved = copy;
			count++;
		}
	dest[destlen] = 0;

	// What the rename replaced, and the old paths, go
	colour_free_list(colour_detach(table, dest, destlen));
	colour_free_list(colour_detach(table, base, baselen));
	while ((entry = moved))
	{
		moved = entry->next;
		colour_insert(table, entry);
	}
	return count;
}

int colourhost_prune(ColourTable *table, const char *dir, int (*exists)(const char *name, void *data), void *data)
{
	char base[COLOUR_PATH_MAX], name[COLOUR_PATH_MAX];
	size_t baselen = colour_clean(dir, base), skip;
	int count = 0, b;

	if (!baselen || !table->count)
		return 0;
	skip = baselen == 1 ? 1 : baselen + 1;
	for (b = 0; b < COLOUR_BUCKETS; b++)
	{
		ColourEntry **link = &table->bucket[b];

		while (*link)
		{
			ColourEntry *entry = *link;
			const char *slash;
			size_t len;

			if (entry->len > skip && colour_below(entry, base, baselen))
			{
				slash = strchr(entry->path + skip, '/');
				len = slash ? (size_t)(slash - (entry->path + skip)) : entry->len - skip;
				memcpy(name, entry->path + skip, len);
				name[len] = 0;
				if (!exists(name, data))
				{
					*link = entry->next;
					free(entry);
					table->count--;
					count++;
					continue;
				}
			}
			link = &entry->next;
		}
	}
	return count;
}

int colourhost_load(ColourTable *table, const char *file)
{
	FILE *in = fopen(file, "r");
	char *line = 0;
	size_t size = 0;
	ssize_t len;

	if (!in)
		return errno == ENOENT;
	while ((len = getline(&line, &size, in)) >= 0)
	{
		char *end;
		unsigned long rgb;

		if (len > 0 && line[len - 1] == '\n')
			line[--len] = 0;
		if (len < 8 || line[0] == '#' || line[6] != ' ')
			continue;
		line[6] = 0;
		rgb = strtoul(line, &end, 16);
		if (end == line + 6)
			colourhost_set(table, line + 7, rgb);
	}
	free(line);
	fclose(in);
	return 1;
}

static int colour_compare(const void *a, const void *b)
{
	return strcmp((*(ColourEntry *const *)a)->path, (*(ColourEntry *const *)b)->path);
}

int colourhost_save(const ColourTable *table, const char *file)
{
	char temp[COLOUR_PATH_MAX + 8];
	ColourEntry **sorted, *entry;
	FILE *out;
	int fd, ok, n = 0, b;

	if (!table->count)
		return !unlink(file) || errno == ENOENT;
	if (snprintf(temp, sizeof(temp), "%s.XXXXXX", file) >= (int)sizeof(temp))
		return 0;
	if (!(sorted = malloc(table->count * sizeof(*sorted))))
		return 0;
	for (b = 0; b < COLOUR_BUCKETS; b++)
		for (entry = table->bucket[b]; entry; entry = entry->next)
			sorted[n++] = entry;
	qsort(sorted, n, sizeof(*sorted), colour_compare);

	if ((fd = mkstemp(temp)) < 0)
	{
		free(sorted);
		return 0;
	}
	if (!(out = fdopen(fd, "w")))
	{
		close(fd);
		unlink(temp);
		free(sorted);
		return 0;
	}
	ok = fputs("# Linux Opus: colours of files and folders (RRGGBB path)\n", out) >= 0;
	for (b = 0; ok && b < n; b++)
		ok = fprintf(out, "%06lX %s\n", sorted[b]->rgb, sorted[b]->path) > 0;
	free(sorted);
	ok = ok && !fchmod(fd, 0644) && !fflush(out) && !fsync(fd);
	if (fclose(out))
		ok = 0;
	if (ok && !rename(temp, file))
		return 1;
	unlink(temp);
	return 0;
}
