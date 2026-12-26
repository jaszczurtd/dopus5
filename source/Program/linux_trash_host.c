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
#include <ctype.h>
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
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "linux_places_host.h"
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

/* path, without the slashes at its end (len of it), ends with tail */
static int ends_with(const char *path, size_t len, const char *tail)
{
	size_t size = strlen(tail);

	return size <= len && !strncmp(path + len - size, tail, size);
}

int trashhost_is_files(const char *path)
{
	char trash[PATH_MAX], tail[64];
	size_t len = strlen(path);

	while (len > 1 && path[len - 1] == '/')
		len--;
	if (path[0] != '/')
		return 0;
	if (home_trash(trash, sizeof(trash)) && strlen(trash) + sizeof("/files") - 1 == len &&
		!strncmp(path, trash, strlen(trash)) && ends_with(path, len, "/files"))
		return 1;

	// $topdir/.Trash-$uid/files, $topdir/.Trash/$uid/files
	snprintf(tail, sizeof(tail), "/.Trash-%u/files", (unsigned)getuid());
	if (ends_with(path, len, tail))
		return 1;
	snprintf(tail, sizeof(tail), "/.Trash/%u/files", (unsigned)getuid());
	return ends_with(path, len, tail);
}

/* mkdir -p of the directories above dir, new ones with mode */
static void make_parents(const char *dir, mode_t mode)
{
	char *path = strdup(dir), *slash;

	if (!path)
		return;
	for (slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/'))
	{
		*slash = 0;
		mkdir(path, mode);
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
		make_parents(trash, 0700);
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
		make_parents(place->dir, 0700);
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

/* rename() that never replaces a file at to (EEXIST); on a file system
   without RENAME_NOREPLACE it looks first */
static int rename_new(const char *from, const char *to)
{
	struct stat st;

	if (!renameat2(AT_FDCWD, from, AT_FDCWD, to, RENAME_NOREPLACE))
		return 0;
	if (errno != EINVAL && errno != ENOSYS)
		return -1;
	if (!lstat(to, &st))
	{
		errno = EEXIST;
		return -1;
	}
	return rename(from, to);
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

		// Never over a file that came in the meantime
		if (rename_new(b.real, b.files))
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

/* Empty Trash: the entries of the trashes, counted before the first one
   goes, and those it is done with; __atomic, for more than one thread */
static long empty_total, empty_done;

static int count_entry(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)path;
	(void)st;
	(void)type;
	if (ftw->level)
		__atomic_add_fetch(&empty_total, 1, __ATOMIC_RELAXED);
	return 0;
}

static int remove_counted(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	remove_entry(path, st, type, ftw);
	__atomic_add_fetch(&empty_done, 1, __ATOMIC_RELAXED);
	return 0;
}

/* counted: for the progress of Empty Trash */
static int remove_tree(const char *path, int counted)
{
	struct stat st;

	if (lstat(path, &st))
		return errno == ENOENT;
	if (S_ISDIR(st.st_mode))
	{
		nftw(path, open_up, 16, FTW_PHYS | FTW_MOUNT);
		nftw(path, counted ? remove_counted : remove_entry, 16, FTW_PHYS | FTW_MOUNT | FTW_DEPTH);
	}
	else
	{
		unlink(path);
		if (counted)
			__atomic_add_fetch(&empty_done, 1, __ATOMIC_RELAXED);
	}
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

/* The Path (encoded, malloc()ed; NULL for none) and the DeletionDate (""
   when it has none of the right form) of a .trashinfo; path NULL: only the
   date */
static void read_info(const char *info, char **path, char *date, size_t size)
{
	char *line = NULL;
	size_t cap = 0;
	int dated = 0;	// the first DeletionDate counts
	FILE *f;

	date[0] = 0;
	if (path)
		*path = NULL;
	if (!(f = fopen(info, "r")))
		return;
	while (getline(&line, &cap, f) > 0)
	{
		line[strcspn(line, "\r\n")] = 0;
		if (!dated && !strncmp(line, "DeletionDate=", 13))
		{
			size_t len = strlen(line + 13);

			dated = 1;
			if (len == 19 && len < size && line[13 + 4] == '-' && line[13 + 10] == 'T')
				memcpy(date, line + 13, len + 1);
		}
		else if (path && !*path && !strncmp(line, "Path=", 5))
			*path = strdup(line + 5);
	}
	free(line);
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
		read_info(path, NULL, items[n].date, sizeof(items[n].date));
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

static int remove_item(const char *trash, const char *name, int counted)
{
	// On the heap: the tasks of DOpus have small stacks
	char *path = malloc(PATH_MAX), *info = malloc(PATH_MAX);
	struct stat st;
	int err = ENOMEM;

	// Never a shortened path: it could name another item
	if (path && info)
		err = (!fit(path, PATH_MAX, "%s/files/%s", trash, name) ||
			   !fit(info, PATH_MAX, "%s/info/%s" INFO_SUFFIX, trash, name))
				  ? ENAMETOOLONG
				  : 0;
	if (!err && !remove_tree(path, counted))
	{
		// Left: the error of its own removal, after its tree
		if (lstat(path, &st))
			err = errno == ENOENT ? 0 : errno;
		else if ((S_ISDIR(st.st_mode) ? rmdir(path) : unlink(path)) && errno != ENOENT)
			err = errno;
	}
	if (!err)
		unlink(info);
	free(path);
	free(info);
	return err;
}

int trashhost_remove(const char *trash, const char *name)
{
	return remove_item(trash, name, 0);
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
		removed += !trashhost_remove(trash, items[i].name);
	}
	free_items(items, count);
	return removed;
}

void trashhost_empty_count(const char *trash)
{
	// On the heap: the tasks of DOpus have small stacks
	char *path = malloc(PATH_MAX);

	if (path && fit(path, PATH_MAX, "%s/files", trash))
		nftw(path, count_entry, 16, FTW_PHYS | FTW_MOUNT);
	free(path);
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
				removed += !remove_item(trash, entry->d_name, 1);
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
		removed += !trashhost_remove(trash, items[i].name);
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

/* The kind of the file system of a line of mounts: TRASH_LOCAL for a block
   device, TRASH_REMOTE for a network share, 0 for the rest (automount
   points, file systems in memory and of the kernel) */
static int mount_kind(const char *line)
{
	if (!strncmp(line, "/dev/", 5))
		return TRASH_LOCAL;
	if (placeshost_remote_source(line, strcspn(line, " ")))
		return TRASH_REMOTE;
	return 0;
}

void trashhost_each(const char *mounts, int kinds, void (*fn)(const char *trash, void *data), void *data)
{
	// On the heap: the tasks of DOpus have small stacks
	char *line = malloc(PATH_MAX + 256), *trash = malloc(PATH_MAX);
	SeenTrashes seen = {{0}, {0}, 0};
	FILE *f;

	if (line && trash && (kinds & TRASH_LOCAL) && home_trash(trash, PATH_MAX))
		each_one(trash, &seen, fn, data);
	if (line && trash && (f = fopen(mounts ? mounts : "/proc/self/mounts", "r")))
	{
		while (fgets(line, PATH_MAX + 256, f))
		{
			char *point, *end;
			const char *top;
			struct stat st;

			// device mountpoint type options ...
			if (!(kinds & mount_kind(line)) || !(point = strchr(line, ' ')) || !(end = strchr(++point, ' ')))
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

/* The entries of files/ of trash */
static long trash_items(const char *trash)
{
	char *files = malloc(PATH_MAX);
	struct dirent *entry;
	long items = 0;
	DIR *d;

	if (files && fit(files, PATH_MAX, "%s/files", trash) && (d = opendir(files)))
	{
		while ((entry = readdir(d)))
			if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
				items++;
		closedir(d);
	}
	free(files);
	return items;
}

typedef struct
{
	TrashUsed *used;
	int max, count;
	char home[PATH_MAX];
} UsedTrashes;

/* The top directory of trash, $topdir/.Trash-<uid> or $topdir/.Trash/<uid>,
   into top ("/" for the root); "" for the trash in the home directory */
static void trash_top(const char *trash, const char *home, char *top, size_t len)
{
	const char *end = strrchr(trash, '/');

	top[0] = 0;
	if (!end || !strcmp(trash, home))
		return;
	if (strncmp(end, "/.Trash-", 8))
		while (end > trash && *--end != '/')
			;
	snprintf(top, len, "%.*s", end > trash ? (int)(end - trash) : 1, end > trash ? trash : "/");
}

static void used_one(const char *trash, void *data)
{
	UsedTrashes *all = data;
	long items = trash_items(trash);

	if (!items)
		return;
	if (all->count < all->max)
	{
		TrashUsed *one = all->used + all->count;

		if (!fit(one->files, sizeof(one->files), "%s/files", trash))
			return;
		one->items = items;
		trash_top(trash, all->home, one->top, sizeof(one->top));
	}
	all->count++;
}

int trashhost_used(const char *mounts, int kinds, TrashUsed *used, int max)
{
	UsedTrashes *all = malloc(sizeof(UsedTrashes));
	int count;

	if (!all)
		return 0;
	all->used = used;
	all->max = used ? max : 0;
	all->count = 0;
	if (!home_trash(all->home, sizeof(all->home)))
		all->home[0] = 0;
	trashhost_each(mounts, kinds, used_one, all);
	count = all->count;
	free(all);
	return count;
}

/* Path of a .trashinfo decoded (percent escapes); NULL for a wrong one */
static char *decode_path(const char *text)
{
	char *out = malloc(strlen(text) + 1), *dst = out;

	if (!out)
		return NULL;
	for (; *text; text++)
	{
		unsigned int value;

		if (*text != '%')
			*dst++ = *text;
		else if (isxdigit((unsigned char)text[1]) && isxdigit((unsigned char)text[2]) &&
				 sscanf(text + 1, "%2x", &value) == 1 && value)
		{
			*dst++ = (char)value;
			text += 2;
		}
		else
		{
			free(out);
			return NULL;
		}
	}
	*dst = 0;
	if (!out[0])
	{
		free(out);
		return NULL;
	}
	return out;
}

/* Where an item of trash was, from its .trashinfo (info): absolute, or
   relative to the top directory of trash (not for the trash in the home
   directory); its DeletionDate into date. NULL when it does not tell. */
static char *item_origin(const char *trash, const char *info, char *date, size_t size)
{
	char *text, *decoded, *out = NULL, *home = malloc(PATH_MAX), *top = malloc(PATH_MAX);

	read_info(info, &text, date, size);
	if (text && home && top && (decoded = decode_path(text)))
	{
		if (decoded[0] == '/')
		{
			out = decoded;
			decoded = NULL;
		}
		else
		{
			if (!home_trash(home, PATH_MAX))
				home[0] = 0;
			trash_top(trash, home, top, PATH_MAX);
			if (top[0] && (out = malloc(strlen(top) + strlen(decoded) + 2)))
				sprintf(out, "%s/%s", top[1] ? top : "", decoded);
		}
		free(decoded);
	}
	free(text);
	free(home);
	free(top);
	return out;
}

/* The size of the tree of directory item name with the .trashinfo info,
   from directorysizes (sizes, the text of the file): -1 without a line
   for it, or with one from before the .trashinfo changed */
static long long tree_size_of(const char *sizes, const char *info, const char *name)
{
	unsigned long long size;
	const char *line = NULL;
	char *encoded;
	struct stat st;

	if (!sizes || stat(info, &st) || !(encoded = encode_path(name)))
		return -1;
	line = old_size(sizes, encoded, (long long)st.st_mtime);
	free(encoded);
	return line && sscanf(line, "%llu", &size) == 1 ? (long long)size : -1;
}

int trashhost_items(const char *trash, void (*fn)(const TrashEntry *item, void *data), void *data)
{
	// On the heap: the tasks of DOpus have small stacks
	char *dir = malloc(PATH_MAX), *info = malloc(PATH_MAX), *file = malloc(PATH_MAX), *sizes = NULL;
	struct dirent *entry;
	int count = 0;
	DIR *d;

	if (dir && fit(dir, PATH_MAX, "%s/directorysizes", trash))
		sizes = read_text(dir);
	if (dir && info && file && fit(dir, PATH_MAX, "%s/info", trash) && (d = opendir(dir)))
	{
		while ((entry = readdir(d)))
		{
			size_t len = strlen(entry->d_name), base = len - (sizeof(INFO_SUFFIX) - 1);
			char date[24], *origin;
			TrashEntry item;
			struct stat st;

			if (len <= sizeof(INFO_SUFFIX) - 1 || strcmp(entry->d_name + base, INFO_SUFFIX) ||
				!fit(info, PATH_MAX, "%s/%s", dir, entry->d_name) ||
				!fit(file, PATH_MAX, "%s/files/%.*s", trash, (int)base, entry->d_name) || lstat(file, &st) ||
				!(origin = item_origin(trash, info, date, sizeof(date))))
				continue;
			item.name = file + strlen(file) - base;
			item.path = origin;
			item.deleted = deletion_time(date);
			item.size = S_ISDIR(st.st_mode) ? tree_size_of(sizes, info, item.name) : (long long)st.st_size;
			item.modified = (long long)st.st_mtime;
			item.mode = (unsigned int)st.st_mode;
			fn(&item, data);
			free(origin);
			count++;
		}
		closedir(d);
	}
	free(dir);
	free(info);
	free(file);
	free(sizes);
	return count;
}

/* rename_new() of file to origin, or with TRASH_RESTORE_NUMBER to the first
   free numbered name beside it (trash_name()); the path it took into target
   (PATH_MAX) */
static int restore_to(const char *file, const char *origin, int flags, char *target)
{
	size_t base_len;
	const char *base = last_part(origin, &base_len);
	char numbered[NAME_MAX + 1];
	int number;

	make_parents(origin, 0777);
	for (number = 1; number < 100000; number++)
	{
		if (number > 1)
			trash_name(base, base_len, number, numbered, sizeof(numbered));
		if (!fit(target,
				 PATH_MAX,
				 "%.*s%.*s",
				 (int)(base - origin),
				 origin,
				 (int)(number > 1 ? strlen(numbered) : base_len),
				 number > 1 ? numbered : base))
			return ENAMETOOLONG;
		if (!rename_new(file, target))
			return 0;
		if (errno != EEXIST || !(flags & TRASH_RESTORE_NUMBER))
			return errno;
	}
	return EEXIST;
}

int trashhost_restore(const char *trash, const char *name, int flags, char *where, size_t len)
{
	// On the heap: the tasks of DOpus have small stacks
	char *info = malloc(PATH_MAX), *file = malloc(PATH_MAX), *target = malloc(PATH_MAX), *origin = NULL, date[24];
	int err = ENOMEM;

	if (info && file && target)
	{
		if (!fit(info, PATH_MAX, "%s/info/%s" INFO_SUFFIX, trash, name) ||
			!fit(file, PATH_MAX, "%s/files/%s", trash, name))
			err = ENAMETOOLONG;
		else if (!(origin = item_origin(trash, info, date, sizeof(date))))
			err = EINVAL;
		else if (!(err = restore_to(file, origin, flags, target)))
		{
			// The .trashinfo only for an item that went back
			unlink(info);
			if (where && len)
				snprintf(where, len, "%s", target);
		}
	}
	free(info);
	free(file);
	free(target);
	free(origin);
	return err;
}

/************************************ The threads ************************************/

/* A thread of the Trash: one for the local trashes and one for those of
   network shares, so that a share that does not answer holds neither the
   local trashes nor DOpus */
typedef struct
{
	pthread_t thread;
	pthread_cond_t cond;
	int kinds;
	double min_free;
	unsigned interval, first;
	char *mounts;
	int kicked, empty, stopping, done, left;  // under watch_lock
	int emptying;							  // under watch_lock: in a pass of Empty Trash
	int expects;							  // under watch_lock: that pass found items
} WatchThread;

// The trashes with items in the list of a thread
#define WATCH_USED_MAX 16

static pthread_mutex_t watch_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t watch_done = PTHREAD_COND_INITIALIZER;  // a thread ended
static WatchThread *watch_threads[2];						  // under watch_lock: local, remote
static TrashUsed *watch_used[2];							  // under watch_lock: what each one saw
static int watch_used_count[2];								  // under watch_lock
static long watch_max_age;									  // __atomic: set from the tasks of DOpus
static unsigned watch_changes;								  // __atomic: read by the tasks of DOpus
static int empty_others;									  // under watch_lock: trashhost_empty_begin()
static int empty_shown;										  // under watch_lock: the last progress

typedef struct
{
	int kicked, empty, removed;
	const WatchThread *thread;
} WatchPass;

static void keep_free(const char *trash, void *data)
{
	WatchPass *pass = data;
	int removed;

	if (pass->empty)
		removed = trashhost_empty(trash);
	else
	{
		removed = trashhost_expire(trash, time(NULL), __atomic_load_n(&watch_max_age, __ATOMIC_RELAXED));
		removed += trashhost_purge(trash, pass->thread->min_free, NULL, NULL);
	}
	pass->removed += removed;
	if (pass->kicked || removed)
		trashhost_update_sizes(trash);
}

/* Before a pass of Empty Trash: the entries of each trash */
static void expect_trash(const char *trash, void *data)
{
	WatchThread *thread = data;

	if (!trash_items(trash))
		return;
	pthread_mutex_lock(&watch_lock);
	thread->expects = 1;
	pthread_mutex_unlock(&watch_lock);
	trashhost_empty_count(trash);
}

/* A thread has a pass of Empty Trash to do, or is in it, with items: found
   by the pass, or by its last look. A share that does not answer and held
   nothing is no reason for a progress. Under watch_lock */
static int thread_empties(int slot)
{
	const WatchThread *thread = watch_threads[slot];

	return thread && (thread->empty || thread->emptying) && (thread->expects || watch_used_count[slot]);
}

/* Something starts to empty trashes: a new progress, unless another one
   runs. Under watch_lock */
static void empty_starts(void)
{
	if (empty_others || thread_empties(0) || thread_empties(1))
		return;
	__atomic_store_n(&empty_total, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&empty_done, 0, __ATOMIC_RELAXED);
	empty_shown = 0;
}

void trashhost_empty_begin(void)
{
	pthread_mutex_lock(&watch_lock);
	empty_starts();
	empty_others++;
	pthread_mutex_unlock(&watch_lock);
}

void trashhost_empty_end(void)
{
	pthread_mutex_lock(&watch_lock);
	empty_others--;
	pthread_mutex_unlock(&watch_lock);
}

int trashhost_empty_progress(void)
{
	int progress = -1;

	pthread_mutex_lock(&watch_lock);
	if (empty_others || thread_empties(0) || thread_empties(1))
	{
		long done = __atomic_load_n(&empty_done, __ATOMIC_RELAXED);
		long total = __atomic_load_n(&empty_total, __ATOMIC_RELAXED);

		// Never back: the other thread may still count its trashes
		progress = total <= 0 ? 0 : done >= total ? 1000 : (int)(done * 1000.0 / total);
		if (progress < empty_shown)
			progress = empty_shown;
		empty_shown = progress;
	}
	pthread_mutex_unlock(&watch_lock);
	return progress;
}

/* Two lists of trashes with items differ: other trashes, other numbers of
   items */
static int used_differ(const TrashUsed *a, int a_count, const TrashUsed *b, int b_count)
{
	int i;

	if (a_count != b_count || (a_count && (!a || !b)))
		return 1;
	for (i = 0; i < a_count && i < WATCH_USED_MAX; i++)
		if (a[i].items != b[i].items || strcmp(a[i].files, b[i].files))
			return 1;
	return 0;
}

/* A thread: the list of its trashes with items for DOpus, which does not
   look into them itself. Returns whether it differs from the list before */
static int watch_publish(const WatchThread *thread)
{
	TrashUsed *used = malloc(sizeof(TrashUsed) * WATCH_USED_MAX), *old;
	int count = used ? trashhost_used(thread->mounts, thread->kinds, used, WATCH_USED_MAX) : 0;
	int slot = thread->kinds == TRASH_REMOTE;  // as in watch_threads[]
	int differ = 0;

	pthread_mutex_lock(&watch_lock);
	if (thread->stopping)
		old = used;
	else
	{
		old = watch_used[slot];
		differ = used_differ(old, watch_used_count[slot], used, count);
		watch_used[slot] = used;
		watch_used_count[slot] = count;
	}
	pthread_mutex_unlock(&watch_lock);
	free(old);
	return differ;
}

unsigned trashhost_watch_changes(void)
{
	return __atomic_load_n(&watch_changes, __ATOMIC_ACQUIRE);
}

int trashhost_watch_used(int kinds, TrashUsed *used, int max)
{
	int count = 0, copied = 0, slot;

	pthread_mutex_lock(&watch_lock);
	for (slot = 0; slot < 2; slot++)
	{
		int copy = watch_used_count[slot] < WATCH_USED_MAX ? watch_used_count[slot] : WATCH_USED_MAX;

		if (!(kinds & (slot ? TRASH_REMOTE : TRASH_LOCAL)))
			continue;
		count += watch_used_count[slot];
		if (!used || !watch_used[slot])
			continue;
		if (copy > max - copied)
			copy = max - copied;
		if (copy > 0)
		{
			memcpy(used + copied, watch_used[slot], sizeof(TrashUsed) * (size_t)copy);
			copied += copy;
		}
	}
	pthread_mutex_unlock(&watch_lock);
	return count;
}

void trashhost_watch_max_age(long seconds)
{
	__atomic_store_n(&watch_max_age, seconds, __ATOMIC_RELAXED);
	trashhost_watch_kick();
}

static void watch_free(WatchThread *thread)
{
	pthread_cond_destroy(&thread->cond);
	free(thread->mounts);
	free(thread);
}

static void *watch_main(void *arg)
{
	WatchThread *thread = arg;
	WatchPass pass = {.kicked = 1, .thread = thread};
	unsigned delay = thread->first;	 // until the first pass; 0 after it

	// Big trees and slow shares take no time from the tasks of DOpus
	setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), TRASH_NICE);
	pthread_mutex_lock(&watch_lock);
	while (!thread->stopping)
	{
		struct timespec until;
		int changed;

		pthread_mutex_unlock(&watch_lock);
		pass.removed = 0;
		if (pass.empty)
			trashhost_each(thread->mounts, thread->kinds, expect_trash, thread);
		if (!delay)
			trashhost_each(thread->mounts, thread->kinds, keep_free, &pass);
		changed = watch_publish(thread);

		// A change of the trashes, once it is done: a pass after a kick
		// (items moved in, restored or removed by DOpus, Empty Trash),
		// items that went, another list (also from other programs)
		if (changed || (!delay && (pass.kicked || pass.removed)))
			__atomic_add_fetch(&watch_changes, 1, __ATOMIC_RELEASE);
		pthread_mutex_lock(&watch_lock);
		thread->emptying = 0;

		clock_gettime(CLOCK_MONOTONIC, &until);
		until.tv_sec += delay ? delay : thread->interval;
		while (!thread->kicked && !thread->stopping)
			if (pthread_cond_timedwait(&thread->cond, &watch_lock, &until) == ETIMEDOUT)
				break;
		// The first pass brings directorysizes up to date
		pass.kicked = thread->kicked || delay;
		pass.empty = thread->emptying = thread->empty;
		thread->kicked = thread->empty = thread->expects = 0;
		delay = 0;
	}
	thread->done = 1;
	// The stop no longer waits for it (a share that did not answer)
	if (thread->left)
		watch_free(thread);
	else
		pthread_cond_broadcast(&watch_done);
	pthread_mutex_unlock(&watch_lock);
	return NULL;
}

static WatchThread *watch_new(int kinds, double min_free, unsigned interval, unsigned first, const char *mounts)
{
	WatchThread *thread = calloc(1, sizeof(*thread));
	pthread_condattr_t attr;

	if (!thread || (mounts && !(thread->mounts = strdup(mounts))))
	{
		free(thread);
		return NULL;
	}
	thread->kinds = kinds;
	thread->min_free = min_free;
	thread->interval = interval ? interval : TRASH_CHECK_INTERVAL;
	thread->first = first;
	pthread_condattr_init(&attr);
	pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
	pthread_cond_init(&thread->cond, &attr);
	pthread_condattr_destroy(&attr);
	return thread;
}

int trashhost_watch_start(double min_free, unsigned interval, unsigned first, const char *mounts)
{
	sigset_t all, old;
	int err = 0, i;

	pthread_mutex_lock(&watch_lock);
	if (watch_threads[0])
	{
		pthread_mutex_unlock(&watch_lock);
		return 0;
	}

	// No signal of the runtime goes to these threads
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &old);
	for (i = 0; i < 2 && !err; i++)
	{
		WatchThread *thread = watch_new(i ? TRASH_REMOTE : TRASH_LOCAL, min_free, interval, first, mounts);

		if (!thread)
			err = ENOMEM;
		else if ((err = pthread_create(&thread->thread, NULL, watch_main, thread)))
			watch_free(thread);
		else
			watch_threads[i] = thread;
	}
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	pthread_mutex_unlock(&watch_lock);
	if (err)
		trashhost_watch_stop();
	return err;
}

static void watch_wake(int empty)
{
	int i;

	pthread_mutex_lock(&watch_lock);
	if (empty)
		empty_starts();
	for (i = 0; i < 2; i++)
		if (watch_threads[i])
		{
			watch_threads[i]->kicked = 1;
			watch_threads[i]->empty |= empty;
			pthread_cond_signal(&watch_threads[i]->cond);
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
	WatchThread *threads[2];
	struct timespec until;
	int i;

	pthread_mutex_lock(&watch_lock);
	memcpy(threads, watch_threads, sizeof(threads));
	memset(watch_threads, 0, sizeof(watch_threads));
	for (i = 0; i < 2; i++)
		if (threads[i])
		{
			threads[i]->stopping = 1;
			pthread_cond_signal(&threads[i]->cond);
		}
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += TRASH_STOP_WAIT;
	for (i = 0; i < 2; i++)
	{
		WatchThread *thread = threads[i];

		if (!thread)
			continue;
		while (!thread->done)
			if (pthread_cond_timedwait(&watch_done, &watch_lock, &until) == ETIMEDOUT)
				break;
		// Held by a share that does not answer: it frees itself when the
		// share answers, or ends with the process
		if (!thread->done)
		{
			thread->left = 1;
			pthread_detach(thread->thread);
			threads[i] = NULL;
		}
	}
	for (i = 0; i < 2; i++)
	{
		free(watch_used[i]);
		watch_used[i] = NULL;
		watch_used_count[i] = 0;
	}
	pthread_mutex_unlock(&watch_lock);
	for (i = 0; i < 2; i++)
		if (threads[i])
		{
			pthread_join(threads[i]->thread, NULL);
			watch_free(threads[i]);
		}
}
