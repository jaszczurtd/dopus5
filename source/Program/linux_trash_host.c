/*

Directory Opus 5
AxRT (Linux) port: the Trash of the desktop (freedesktop.org Trash
specification 1.0), host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host code (glibc). trashhost_find() and trashhost_move() run in the
 * process of a Delete, an AxRT task with a small stack: their paths live on
 * the heap. Emptying the Trash and directorysizes run in a thread of their
 * own, which nftw() may take deep into a tree.
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "linux_trash_host.h"

#define INFO_SUFFIX ".trashinfo"
// A name in files/ and its .trashinfo in info/ both fit NAME_MAX
#define TRASH_NAME_MAX (NAME_MAX - (int)sizeof(INFO_SUFFIX) + 1)
#define MAX_TRASHES 32

/* snprintf() that tells whether the whole text fit */
static int __attribute__((format(printf, 3, 4))) fit(char *out, size_t size, const char *format, ...)
{
	va_list args;
	int len;

	va_start(args, format);
	len = vsnprintf(out, size, format, args);
	va_end(args);
	return len >= 0 && (size_t)len < size;
}

/* $XDG_DATA_HOME/Trash, else $HOME/.local/share/Trash */
static int home_trash(char *out, size_t len)
{
	const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");

	if (data && data[0] == '/')
		return fit(out, len, "%s/Trash", data);
	if (!home || home[0] != '/')
		return 0;
	return fit(out, len, "%s/.local/share/Trash", home);
}

int trashhost_home_files(char *out, size_t len)
{
	char trash[PATH_MAX];

	return home_trash(trash, sizeof(trash)) && fit(out, len, "%s/files", trash);
}

/* mkdir -p of the directories above dir */
static void make_parents(const char *dir)
{
	char *path = strdup(dir), *slash;

	if (!path)
		return;
	for (slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/'))
	{
		*slash = 0;
		mkdir(path, 0700);
		*slash = '/';
	}
	free(path);
}

/* dir, made with mode 0700 when missing: a directory of the user, no link */
static int private_dir(const char *dir)
{
	struct stat st;

	if (mkdir(dir, 0700) && errno != EEXIST)
		return errno;
	if (lstat(dir, &st))
		return errno;
	if (!S_ISDIR(st.st_mode) || st.st_uid != getuid())
		return EACCES;
	return 0;
}

/* The trash directory and its files/ and info/ */
static int trash_dirs(const char *trash)
{
	size_t len = strlen(trash) + 8;
	char *sub = malloc(len);
	int err;

	if (!sub)
		return ENOMEM;
	if (!(err = private_dir(trash)))
	{
		snprintf(sub, len, "%s/files", trash);
		if (!(err = private_dir(sub)))
		{
			snprintf(sub, len, "%s/info", trash);
			err = private_dir(sub);
		}
	}
	free(sub);
	return err;
}

int trashhost_home_make(char *out, size_t len)
{
	char *trash = malloc(PATH_MAX);
	int err = ENAMETOOLONG;

	if (!trash)
		return ENOMEM;
	if (home_trash(trash, PATH_MAX) && fit(out, len, "%s/files", trash))
	{
		make_parents(trash);
		err = trash_dirs(trash);
	}
	free(trash);
	return err;
}

/* The last part of path, without the slashes at its end; its length */
static const char *last_part(const char *path, size_t *len)
{
	size_t end = strlen(path), start;

	while (end > 1 && path[end - 1] == '/')
		end--;
	for (start = end; start > 0 && path[start - 1] != '/'; start--)
		;
	*len = end - start;
	return path + start;
}

/* The path of a file with its directory resolved (links, ".."), the file
   itself as it is (a link stays the link); NULL with errno set */
static char *real_name(const char *path)
{
	size_t len, dirlen;
	const char *base = last_part(path, &len);
	char *dir, *real, *out;

	if (!len || (len == 1 && base[0] == '.') || (len == 2 && !strncmp(base, "..", 2)))
	{
		errno = EINVAL;
		return NULL;
	}
	dirlen = (size_t)(base - path);
	if (!(dir = malloc(dirlen + 2)))
		return NULL;
	if (dirlen)
		memcpy(dir, path, dirlen);
	else
		dir[dirlen++] = '.';
	dir[dirlen] = 0;
	real = realpath(dir, NULL);
	free(dir);
	if (!real)
		return NULL;
	if ((out = malloc(strlen(real) + len + 2)))
		sprintf(out, "%s%s%.*s", real, real[1] ? "/" : "", (int)len, base);
	free(real);
	return out;
}

int trashhost_find(const char *path, TrashPlace *place)
{
	struct stat st, up;
	char *real, *top, *slash, *data;
	size_t len;
	int err;

	place->top[0] = 0;
	if (!(real = real_name(path)))
		return errno;
	if (lstat(real, &st))
	{
		// A file that is gone (an icon a lister only shows): the file
		// system of its directory
		err = errno;
		slash = strrchr(real, '/');
		*slash = 0;
		if (err != ENOENT || stat(real[0] ? real : "/", &st))
		{
			free(real);
			return err;
		}
		*slash = '/';
	}

	// The trash in the home directory, for a file on its file system
	if (home_trash(place->dir, sizeof(place->dir)) && (data = strdup(place->dir)))
	{
		*strrchr(data, '/') = 0;
		make_parents(place->dir);
		err = stat(data, &up) ? errno : 0;
		free(data);
		if (!err && up.st_dev == st.st_dev)
		{
			free(real);
			return trash_dirs(place->dir);
		}
	}

	// The top directory of the file system of the file: up from its
	// directory while the device stays
	top = real;
	if ((slash = strrchr(top, '/')) == top)
		slash[1] = 0;
	else
		*slash = 0;
	if (stat(top, &up) || up.st_dev != st.st_dev)
	{
		// A mount point itself
		free(real);
		return EBUSY;
	}
	while (top[1])
	{
		char saved;

		slash = strrchr(top, '/');
		if (slash == top)
			slash++;
		saved = *slash;
		*slash = 0;
		if (stat(top, &up) || up.st_dev != st.st_dev)
		{
			*slash = saved;
			break;
		}
	}
	len = strlen(top);
	if (len >= sizeof(place->top))
	{
		free(real);
		return ENAMETOOLONG;
	}
	strcpy(place->top, top);
	free(real);

	// $topdir/.Trash/<uid> when .Trash is a directory with the sticky bit
	// (made by the administrator), else $topdir/.Trash-<uid>
	top = place->top[1] ? place->top : "";
	if (fit(place->dir, sizeof(place->dir), "%s/.Trash", top) && !lstat(place->dir, &up) && S_ISDIR(up.st_mode) &&
		(up.st_mode & S_ISVTX) && fit(place->dir, sizeof(place->dir), "%s/.Trash/%u", top, (unsigned)getuid()) &&
		!trash_dirs(place->dir))
		return 0;
	if (!fit(place->dir, sizeof(place->dir), "%s/.Trash-%u", top, (unsigned)getuid()))
		return ENAMETOOLONG;
	return trash_dirs(place->dir);
}

/* Path of .trashinfo: percent-encoded but for letters, digits and -._~/ */
static char *encode_path(const char *path)
{
	static const char hex[] = "0123456789ABCDEF";
	char *out = malloc(strlen(path) * 3 + 1), *dst = out;

	if (!out)
		return NULL;
	for (; *path; path++)
	{
		unsigned char c = (unsigned char)*path;

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~/", c))
			*dst++ = (char)c;
		else
		{
			*dst++ = '%';
			*dst++ = hex[c >> 4];
			*dst++ = hex[c & 15];
		}
	}
	*dst = 0;
	return out;
}

/* The name in the trash: base, from the second on with a number before the
   extension (name.2.ext), shortened at a whole UTF-8 character to fit */
static void trash_name(const char *base, size_t len, int number, char *out, size_t size)
{
	const char *dot = memchr(base + 1, '.', len - 1);
	char suffix[16] = "";
	size_t stem = dot ? (size_t)(dot - base) : len, rest = len - stem, max = TRASH_NAME_MAX;

	if (number > 1)
		snprintf(suffix, sizeof(suffix), ".%d", number);
	if (stem + strlen(suffix) + rest > max)
	{
		// A long extension goes with the rest of the name
		if (rest > max / 2)
		{
			stem = len;
			rest = 0;
		}
		stem = max - strlen(suffix) - rest;
		while (stem > 0 && ((unsigned char)base[stem] & 0xC0) == 0x80)
			stem--;
	}
	snprintf(out, size, "%.*s%s%.*s", (int)stem, base, suffix, (int)rest, base + len - rest);
}

typedef struct
{
	char *real, *encoded, *info, *files;
} MoveBuffers;

static int move_fail(MoveBuffers *b, int err)
{
	free(b->real);
	free(b->encoded);
	free(b->info);
	free(b->files);
	return err;
}

int trashhost_move(const char *path, const TrashPlace *place, time_t now)
{
	MoveBuffers b = {0};
	char name[NAME_MAX + 1], date[32];
	const char *relative, *base;
	size_t toplen = strlen(place->top), len, dirlen = strlen(place->dir) + NAME_MAX + 32;
	struct stat st;
	struct tm tm;
	int number;

	if (!(b.real = real_name(path)) || lstat(b.real, &st))
		return move_fail(&b, errno);
	relative = b.real;
	if (toplen)
	{
		// Relative to the top directory
		if (toplen == 1)
			relative = b.real + 1;
		else if (!strncmp(b.real, place->top, toplen) && b.real[toplen] == '/')
			relative = b.real + toplen + 1;
		else
			return move_fail(&b, EXDEV);
	}
	if (!(b.encoded = encode_path(relative)) || !(b.info = malloc(dirlen)) || !(b.files = malloc(dirlen)))
		return move_fail(&b, ENOMEM);
	base = last_part(b.real, &len);
	if (!now)
		now = time(NULL);
	localtime_r(&now, &tm);
	strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &tm);

	for (number = 1; number < 100000; number++)
	{
		FILE *f;
		int fd, ok;

		trash_name(base, len, number, name, sizeof(name));
		snprintf(b.info, dirlen, "%s/info/%s" INFO_SUFFIX, place->dir, name);
		snprintf(b.files, dirlen, "%s/files/%s", place->dir, name);

		// The .trashinfo reserves the name
		if ((fd = open(b.info, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600)) < 0)
		{
			if (errno == EEXIST)
				continue;
			return move_fail(&b, errno);
		}
		if (!lstat(b.files, &st))
		{
			// A file in files/ without its .trashinfo keeps its name
			close(fd);
			unlink(b.info);
			continue;
		}
		if (!(f = fdopen(fd, "w")))
		{
			close(fd);
			unlink(b.info);
			return move_fail(&b, ENOMEM);
		}
		errno = 0;
		ok = fprintf(f, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", b.encoded, date) > 0;
		if (fclose(f) || !ok)
		{
			int err = errno ? errno : EIO;

			unlink(b.info);
			return move_fail(&b, err);
		}

		// Never over a file that came in the meantime; plain rename() for a
		// file system without RENAME_NOREPLACE
		if (renameat2(AT_FDCWD, b.real, AT_FDCWD, b.files, RENAME_NOREPLACE) &&
			((errno != EINVAL && errno != ENOSYS) || rename(b.real, b.files)))
		{
			int err = errno;

			unlink(b.info);
			if (err == EEXIST)
				continue;
			return move_fail(&b, err);
		}
		return move_fail(&b, 0);
	}
	return move_fail(&b, EEXIST);
}

int trashhost_trash(const char *path, const TrashPlace *place, time_t now)
{
	TrashPlace *other;
	int err = trashhost_move(path, place, now);

	if (err != EXDEV)
		return err;
	if (!(other = malloc(sizeof(*other))))
		return ENOMEM;
	if (!(err = trashhost_find(path, other)))
		err = trashhost_move(path, other, now);
	free(other);
	return err;
}

int trashhost_fault(int err)
{
	switch (err)
	{
	case 0:
		return TRASH_FAULT_NONE;
	case ENOENT:
		return TRASH_FAULT_NOT_FOUND;
	case EACCES:
	case EPERM:
		return TRASH_FAULT_PROTECTED;
	case EROFS:
		return TRASH_FAULT_READ_ONLY;
	case ENOSPC:
	case EDQUOT:
		return TRASH_FAULT_FULL;
	case EBUSY:
	case ETXTBSY:
		return TRASH_FAULT_IN_USE;
	case ENAMETOOLONG:
	case EINVAL:
		return TRASH_FAULT_NAME;
	case EXDEV:
		return TRASH_FAULT_DEVICE;
	case ENOMEM:
		return TRASH_FAULT_MEMORY;
	case EEXIST:
		return TRASH_FAULT_EXISTS;
	}
	return TRASH_FAULT_OTHER;
}

double trashhost_free_share(const char *path, void *data)
{
	struct statvfs vfs;

	(void)data;
	if (statvfs(path, &vfs) || !vfs.f_blocks)
		return -1;
	return (double)vfs.f_bavail / (double)vfs.f_blocks;
}

/* Removing a tree: the directories made writable first, then everything
   from the bottom up; on this file system only, links not followed */
static int open_up(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)ftw;
	if ((type == FTW_D || type == FTW_DNR) && (st->st_mode & 0700) != 0700)
		chmod(path, (st->st_mode & 07777) | 0700);
	return 0;
}

static int remove_entry(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)st;
	(void)type;
	(void)ftw;
	remove(path);
	return 0;
}

static int remove_tree(const char *path)
{
	struct stat st;

	if (lstat(path, &st))
		return errno == ENOENT;
	if (S_ISDIR(st.st_mode))
	{
		nftw(path, open_up, 16, FTW_PHYS | FTW_MOUNT);
		nftw(path, remove_entry, 16, FTW_PHYS | FTW_MOUNT | FTW_DEPTH);
	}
	else
		unlink(path);
	return lstat(path, &st) && errno == ENOENT;
}

typedef struct
{
	char *name;
	char date[24];
} TrashItem;

static int older_first(const void *a, const void *b)
{
	const TrashItem *x = a, *y = b;
	int order = strcmp(x->date, y->date);

	return order ? order : strcmp(x->name, y->name);
}

/* DeletionDate of a .trashinfo, "" when it has none of the right form */
static void deletion_date(const char *info, char *date, size_t size)
{
	char line[256];
	FILE *f;

	date[0] = 0;
	if (!(f = fopen(info, "r")))
		return;
	while (fgets(line, sizeof(line), f))
	{
		if (!strncmp(line, "DeletionDate=", 13))
		{
			size_t len = strcspn(line + 13, "\r\n");

			if (len == 19 && len < size && line[13 + 4] == '-' && line[13 + 10] == 'T')
			{
				memcpy(date, line + 13, len);
				date[len] = 0;
			}
			break;
		}
	}
	fclose(f);
}

/* The items of trash with their .trashinfo, oldest first */
static TrashItem *read_items(const char *trash, int *count)
{
	char path[PATH_MAX];
	TrashItem *items = NULL;
	struct dirent *entry;
	int n = 0, max = 0;
	DIR *d;

	*count = 0;
	if (!fit(path, sizeof(path), "%s/info", trash) || !(d = opendir(path)))
		return NULL;
	while ((entry = readdir(d)))
	{
		size_t len = strlen(entry->d_name);

		if (len <= sizeof(INFO_SUFFIX) - 1 || strcmp(entry->d_name + len - (sizeof(INFO_SUFFIX) - 1), INFO_SUFFIX) ||
			!fit(path, sizeof(path), "%s/info/%s", trash, entry->d_name))
			continue;
		if (n == max)
		{
			TrashItem *more = realloc(items, sizeof(*items) * (max = max ? max * 2 : 64));

			if (!more)
				break;
			items = more;
		}
		if (!(items[n].name = strndup(entry->d_name, len - (sizeof(INFO_SUFFIX) - 1))))
			break;
		deletion_date(path, items[n].date, sizeof(items[n].date));
		n++;
	}
	closedir(d);
	if (n > 1)
		qsort(items, n, sizeof(*items), older_first);
	*count = n;
	return items;
}

static void free_items(TrashItem *items, int count)
{
	int i;

	for (i = 0; i < count; i++)
		free(items[i].name);
	free(items);
}

/* Removes the item name of trash, files/ and its .trashinfo: 1 when it is
   gone */
static int remove_item(const char *trash, const char *name)
{
	char path[PATH_MAX], info[PATH_MAX];

	// Never a shortened path: it could name another item
	if (!fit(path, sizeof(path), "%s/files/%s", trash, name) ||
		!fit(info, sizeof(info), "%s/info/%s" INFO_SUFFIX, trash, name) || !remove_tree(path))
		return 0;
	unlink(info);
	return 1;
}

int trashhost_purge(const char *trash, double min_free, TrashFreeShare free_share, void *data)
{
	TrashItem *items;
	double share;
	int count, i, removed = 0;

	if (!free_share)
		free_share = trashhost_free_share;
	if ((share = free_share(trash, data)) < 0 || share >= min_free)
		return 0;
	items = read_items(trash, &count);
	for (i = 0; i < count; i++)
	{
		if (i && ((share = free_share(trash, data)) < 0 || share >= min_free))
			break;
		removed += remove_item(trash, items[i].name);
	}
	free_items(items, count);
	return removed;
}

int trashhost_empty(const char *trash)
{
	// On the heap: the tasks of DOpus have small stacks
	char *path = malloc(PATH_MAX), *item = malloc(PATH_MAX);
	struct dirent *entry;
	struct stat st;
	int removed = 0;
	DIR *d;

	// Each item with its .trashinfo
	if (path && item && fit(path, PATH_MAX, "%s/files", trash) && (d = opendir(path)))
	{
		while ((entry = readdir(d)))
			if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
				removed += remove_item(trash, entry->d_name);
		closedir(d);
	}

	// The .trashinfo files left without their item
	if (path && item && fit(path, PATH_MAX, "%s/info", trash) && (d = opendir(path)))
	{
		while ((entry = readdir(d)))
		{
			size_t len = strlen(entry->d_name), base = len - (sizeof(INFO_SUFFIX) - 1);

			if (len > sizeof(INFO_SUFFIX) - 1 && !strcmp(entry->d_name + base, INFO_SUFFIX) &&
				fit(item, PATH_MAX, "%s/files/%.*s", trash, (int)base, entry->d_name) && lstat(item, &st) &&
				errno == ENOENT && fit(item, PATH_MAX, "%s/info/%s", trash, entry->d_name))
				unlink(item);
		}
		closedir(d);
	}
	free(path);
	free(item);
	return removed;
}

/* The moment of a DeletionDate, local time; -1 for none */
static time_t deletion_time(const char *date)
{
	struct tm tm = {0};
	const char *end;

	if (!*date || !(end = strptime(date, "%Y-%m-%dT%H:%M:%S", &tm)) || *end)
		return -1;
	tm.tm_isdst = -1;
	return mktime(&tm);
}

int trashhost_expire(const char *trash, time_t now, long max_age)
{
	TrashItem *items;
	int count, i, removed = 0;

	if (max_age <= 0)
		return 0;
	items = read_items(trash, &count);
	for (i = 0; i < count; i++)
	{
		time_t when = deletion_time(items[i].date);

		// Oldest first: the items after a younger one are younger; one
		// without a date (first) stays
		if (when < 0)
			continue;
		if (now - when < max_age)
			break;
		removed += remove_item(trash, items[i].name);
	}
	free_items(items, count);
	return removed;
}

// du -B1 of a tree: the sum of one nftw() (the thread of the Trash)
static __thread unsigned long long tree_size;

static int add_size(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)path;
	(void)type;
	(void)ftw;
	tree_size += (unsigned long long)st->st_blocks * 512;
	return 0;
}

/* The line of old directorysizes for name and mtime, or NULL */
static const char *old_size(const char *old, const char *encoded, long long mtime)
{
	const char *line;
	size_t len = strlen(encoded);

	for (line = old; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
	{
		unsigned long long size;
		long long when;
		int at;

		if (sscanf(line, "%llu %lld %n", &size, &when, &at) >= 2 && when == mtime &&
			!strncmp(line + at, encoded, len) && (line[at + len] == '\n' || !line[at + len]))
			return line;
	}
	return NULL;
}

static char *read_text(const char *path)
{
	char *text = NULL;
	long size;
	FILE *f;

	if (!(f = fopen(path, "r")))
		return NULL;
	if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) >= 0 && size < (16 << 20) && !fseek(f, 0, SEEK_SET) &&
		(text = malloc(size + 1)))
		text[fread(text, 1, size, f)] = 0;
	fclose(f);
	return text;
}

void trashhost_update_sizes(const char *trash)
{
	char path[PATH_MAX], *old, *text = NULL;
	size_t used = 0, size = 0;
	struct dirent *entry;
	DIR *d;

	if (!fit(path, sizeof(path), "%s/directorysizes", trash))
		return;
	old = read_text(path);
	if (!fit(path, sizeof(path), "%s/files", trash) || !(d = opendir(path)))
	{
		free(old);
		return;
	}
	while ((entry = readdir(d)))
	{
		char line[NAME_MAX * 3 + 64], *encoded;
		const char *known;
		struct stat st, info;
		int len;

		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		if (!fit(path, sizeof(path), "%s/files/%s", trash, entry->d_name) || lstat(path, &st) || !S_ISDIR(st.st_mode) ||
			!fit(path, sizeof(path), "%s/info/%s" INFO_SUFFIX, trash, entry->d_name) || stat(path, &info) ||
			!(encoded = encode_path(entry->d_name)))
			continue;
		if ((known = old_size(old, encoded, (long long)info.st_mtime)))
			len = snprintf(line, sizeof(line), "%.*s\n", (int)strcspn(known, "\n"), known);
		else
		{
			tree_size = 0;
			if (fit(path, sizeof(path), "%s/files/%s", trash, entry->d_name))
				nftw(path, add_size, 16, FTW_PHYS | FTW_MOUNT);
			len = snprintf(line, sizeof(line), "%llu %lld %s\n", tree_size, (long long)info.st_mtime, encoded);
		}
		free(encoded);
		if (len <= 0 || len >= (int)sizeof(line))
			continue;
		if (used + len + 1 > size)
		{
			char *more = realloc(text, size = (size + len + 1) * 2);

			if (!more)
				break;
			text = more;
		}
		memcpy(text + used, line, len + 1);
		used += len;
	}
	closedir(d);

	// Written only when it changed
	if (strcmp(old ? old : "", text ? text : "") && (used || old))
	{
		int fd;

		if (fit(path, sizeof(path), "%s/directorysizes.XXXXXX", trash) && (fd = mkstemp(path)) >= 0)
		{
			char final[PATH_MAX];
			int ok = !used || write(fd, text, used) == (ssize_t)used;

			if (!close(fd) && ok && fit(final, sizeof(final), "%s/directorysizes", trash) && !rename(path, final))
				path[0] = 0;
			if (path[0])
				unlink(path);
		}
	}
	free(old);
	free(text);
}

static void mount_unescape(char *text)
{
	char *in = text, *out = text;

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

typedef struct
{
	dev_t dev[MAX_TRASHES];
	ino_t ino[MAX_TRASHES];
	int count;
} SeenTrashes;

/* fn for trash when it is a directory of the user, not a link, not seen */
static void each_one(const char *trash, SeenTrashes *seen, void (*fn)(const char *, void *), void *data)
{
	struct stat st;
	int i;

	if (lstat(trash, &st) || !S_ISDIR(st.st_mode) || st.st_uid != getuid())
		return;
	for (i = 0; i < seen->count; i++)
		if (seen->dev[i] == st.st_dev && seen->ino[i] == st.st_ino)
			return;
	if (seen->count == MAX_TRASHES)
		return;
	seen->dev[seen->count] = st.st_dev;
	seen->ino[seen->count++] = st.st_ino;
	fn(trash, data);
}

void trashhost_each(const char *mounts, void (*fn)(const char *trash, void *data), void *data)
{
	// On the heap: the tasks of DOpus have small stacks
	char *line = malloc(PATH_MAX + 256), *trash = malloc(PATH_MAX);
	SeenTrashes seen = {{0}, {0}, 0};
	FILE *f;

	if (line && trash && home_trash(trash, PATH_MAX))
		each_one(trash, &seen, fn, data);
	if (line && trash && (f = fopen(mounts ? mounts : "/proc/self/mounts", "r")))
	{
		while (fgets(line, PATH_MAX + 256, f))
		{
			char *point, *end;
			const char *top;
			struct stat st;

			// device mountpoint type options ...
			if (strncmp(line, "/dev/", 5) || !(point = strchr(line, ' ')) || !(end = strchr(++point, ' ')))
				continue;
			*end = 0;
			mount_unescape(point);
			top = point[1] ? point : "";
			if (fit(trash, PATH_MAX, "%s/.Trash", top) && !lstat(trash, &st) && S_ISDIR(st.st_mode) &&
				(st.st_mode & S_ISVTX) && fit(trash, PATH_MAX, "%s/.Trash/%u", top, (unsigned)getuid()))
				each_one(trash, &seen, fn, data);
			if (fit(trash, PATH_MAX, "%s/.Trash-%u", top, (unsigned)getuid()))
				each_one(trash, &seen, fn, data);
		}
		fclose(f);
	}
	free(line);
	free(trash);
}

/* Sets *data (an int) when files/ of trash has an entry */
static void any_item(const char *trash, void *data)
{
	char *files;
	struct dirent *entry;
	DIR *d;

	if (*(int *)data || !(files = malloc(PATH_MAX)))
		return;
	if (fit(files, PATH_MAX, "%s/files", trash) && (d = opendir(files)))
	{
		while ((entry = readdir(d)))
			if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
			{
				*(int *)data = 1;
				break;
			}
		closedir(d);
	}
	free(files);
}

int trashhost_full(const char *mounts)
{
	int full = 0;

	trashhost_each(mounts, any_item, &full);
	return full;
}

/************************************ The thread ************************************/

static pthread_mutex_t watch_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t watch_cond;
static pthread_t watch_thread;
static int watch_running, watch_kicked, watch_stopping, watch_empty;
static double watch_min_free;
static unsigned watch_interval;
static char *watch_mounts;
static long watch_max_age;	// __atomic: set from the tasks of DOpus

typedef struct
{
	int kicked, empty;
} WatchPass;

static void keep_free(const char *trash, void *data)
{
	const WatchPass *pass = data;
	int removed;

	if (pass->empty)
		removed = trashhost_empty(trash);
	else
	{
		removed = trashhost_expire(trash, time(NULL), __atomic_load_n(&watch_max_age, __ATOMIC_RELAXED));
		removed += trashhost_purge(trash, watch_min_free, NULL, NULL);
	}
	if (pass->kicked || removed)
		trashhost_update_sizes(trash);
}

void trashhost_watch_max_age(long seconds)
{
	__atomic_store_n(&watch_max_age, seconds, __ATOMIC_RELAXED);
	trashhost_watch_kick();
}

static void *watch_main(void *arg)
{
	WatchPass pass = {1, 0};

	(void)arg;
	pthread_mutex_lock(&watch_lock);
	while (!watch_stopping)
	{
		struct timespec until;

		pthread_mutex_unlock(&watch_lock);
		trashhost_each(watch_mounts, keep_free, &pass);
		pthread_mutex_lock(&watch_lock);

		clock_gettime(CLOCK_MONOTONIC, &until);
		until.tv_sec += watch_interval;
		while (!watch_kicked && !watch_stopping)
			if (pthread_cond_timedwait(&watch_cond, &watch_lock, &until) == ETIMEDOUT)
				break;
		pass.kicked = watch_kicked;
		pass.empty = watch_empty;
		watch_kicked = watch_empty = 0;
	}
	pthread_mutex_unlock(&watch_lock);
	return NULL;
}

int trashhost_watch_start(double min_free, unsigned interval, const char *mounts)
{
	pthread_condattr_t attr;
	sigset_t all, old;
	int err;

	pthread_mutex_lock(&watch_lock);
	if (watch_running)
	{
		pthread_mutex_unlock(&watch_lock);
		return 0;
	}
	watch_min_free = min_free;
	watch_interval = interval ? interval : TRASH_CHECK_INTERVAL;
	watch_kicked = watch_stopping = watch_empty = 0;
	free(watch_mounts);
	watch_mounts = mounts ? strdup(mounts) : NULL;
	pthread_condattr_init(&attr);
	pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
	pthread_cond_init(&watch_cond, &attr);
	pthread_condattr_destroy(&attr);

	// No signal of the runtime goes to this thread
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &old);
	err = pthread_create(&watch_thread, NULL, watch_main, NULL);
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	if (err)
		pthread_cond_destroy(&watch_cond);
	else
		watch_running = 1;
	pthread_mutex_unlock(&watch_lock);
	return err;
}

static void watch_wake(int empty)
{
	pthread_mutex_lock(&watch_lock);
	if (watch_running)
	{
		watch_kicked = 1;
		watch_empty |= empty;
		pthread_cond_signal(&watch_cond);
	}
	pthread_mutex_unlock(&watch_lock);
}

void trashhost_watch_kick(void)
{
	watch_wake(0);
}

void trashhost_watch_empty(void)
{
	watch_wake(1);
}

void trashhost_watch_stop(void)
{
	pthread_mutex_lock(&watch_lock);
	if (!watch_running)
	{
		pthread_mutex_unlock(&watch_lock);
		return;
	}
	watch_stopping = 1;
	pthread_cond_signal(&watch_cond);
	pthread_mutex_unlock(&watch_lock);
	pthread_join(watch_thread, NULL);
	pthread_mutex_lock(&watch_lock);
	watch_running = 0;
	pthread_cond_destroy(&watch_cond);
	free(watch_mounts);
	watch_mounts = NULL;
	pthread_mutex_unlock(&watch_lock);
}
