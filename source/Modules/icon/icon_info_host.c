/*
Directory Opus 5
AxRT (Linux) port: the Information window for an object of the Linux file
system, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc); see icon_info_host.h. The MIME type comes from
 * Program/linux_mime_host.c (shared-mime-info, as the icons of the listers),
 * the dates are in the format of the session (Program/linux_date_host.c).
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <mntent.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "icon_info_host.h"
#include "../../Program/linux_date_host.h"
#include "../../Program/linux_mime_host.h"

#define MIME_LIST_SIZE 4096
#define MIME_XML_SIZE 16384 /* the untranslated comment comes first */
#define SNIFF_SIZE 4096		/* bytes of a file for its MIME type */
#define ACCOUNT_SIZE 16384	/* buffer of getpwuid_r() and getgrgid_r() */

/* n with its thousands grouped by separator */
static void group_number(char *out, size_t size, unsigned long long n, char separator)
{
	char digits[32];
	int len = snprintf(digits, sizeof(digits), "%llu", n);
	size_t o = 0;

	for (int i = 0; i < len && o + 2 < size; i++)
	{
		if (i && (len - i) % 3 == 0 && separator)
			out[o++] = separator;
		out[o++] = digits[i];
	}
	out[o] = 0;
}

/* n bytes in units of 1000 with one decimal ("1.2 MB"), as the desktop shows
   sizes; "123 bytes" below 1000 */
static void human_size(char *out, size_t size, unsigned long long n, char separator)
{
	static const char *const units[] = {"kB", "MB", "GB", "TB", "PB", "EB"};
	unsigned long long scale = 1000, tenths;
	int unit = 0;

	if (n < 1000)
	{
		snprintf(out, size, "%llu %s", n, n == 1 ? "byte" : "bytes");
		return;
	}
	while (unit < 5 && n / scale >= 1000)
	{
		scale *= 1000;
		unit++;
	}
	tenths = n / (scale / 10) + (n % (scale / 10) >= scale / 20);
	if (tenths >= 10000 && unit < 5)
	{
		scale *= 1000;
		unit++;
		tenths = n / (scale / 10) + (n % (scale / 10) >= scale / 20);
	}
	snprintf(out, size, "%llu%c%llu %s", tenths / 10, separator == '.' ? ',' : '.', tenths % 10, units[unit]);
}

/* "1.2 MB (1,234,567 bytes)", or "123 bytes" */
static void size_text(char *out, size_t size, unsigned long long n, char separator)
{
	char human[32], bytes[40];

	human_size(human, sizeof(human), n, separator);
	if (n < 1000)
		snprintf(out, size, "%s", human);
	else
	{
		group_number(bytes, sizeof(bytes), n, separator);
		snprintf(out, size, "%s (%s bytes)", human, bytes);
	}
}

static long elapsed_ms(const struct timespec *start)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (now.tv_sec - start->tv_sec) * 1000 + (now.tv_nsec - start->tv_nsec) / 1000000;
}

struct CountDirectory
{
	DIR *stream;
	dev_t device;
	ino_t inode;
	struct CountDirectory *parent;
};

/* Open the root or descend into a child. A link can name the root, and a
   child that leads back to an ancestor is counted without descending. */
static int count_enter(struct CountDirectory **current, const char *name)
{
	struct CountDirectory *parent = *current, *dir;
	int fd = openat(parent ? dirfd(parent->stream) : AT_FDCWD,
					name,
					O_RDONLY | O_DIRECTORY | O_CLOEXEC | (parent ? O_NOFOLLOW : 0));
	struct stat st;

	if (fd < 0)
		return 0;
	if (fstat(fd, &st))
	{
		close(fd);
		return 0;
	}
	for (dir = parent; dir; dir = dir->parent)
		if (dir->device == st.st_dev && dir->inode == st.st_ino)
		{
			close(fd);
			return 1;
		}
	if (!(dir = malloc(sizeof(*dir))) || !(dir->stream = fdopendir(fd)))
	{
		free(dir);
		close(fd);
		return 0;
	}
	dir->device = st.st_dev;
	dir->inode = st.st_ino;
	dir->parent = parent;
	*current = dir;
	return 1;
}

static struct CountDirectory *count_leave(struct CountDirectory *dir)
{
	struct CountDirectory *parent = dir->parent;

	closedir(dir->stream);
	free(dir);
	return parent;
}

/* What is below a directory: entries (files, directories, links), and the
   bytes of the files and targets of file links. Check the time between
   entries without first reading all the names in a directory. */
static int count_contents(const char *path, int budget_ms, unsigned long long *items, unsigned long long *bytes)
{
	struct CountDirectory *dir = NULL;
	struct timespec start;
	int complete = 1;

	*items = *bytes = 0;
	clock_gettime(CLOCK_MONOTONIC, &start);
	if (!count_enter(&dir, path))
		return 0;
	while (dir)
	{
		struct dirent *entry;
		struct stat st;
		int fd;

		errno = 0;
		if (!(entry = readdir(dir->stream)))
		{
			if (errno)
				complete = 0;
			dir = count_leave(dir);
			continue;
		}
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;

		++*items;
		fd = dirfd(dir->stream);
		if (fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW))
			complete = 0;
		else if (S_ISDIR(st.st_mode))
		{
			if (!count_enter(&dir, entry->d_name))
				complete = 0;
		}
		else if (S_ISREG(st.st_mode) ||
				 (S_ISLNK(st.st_mode) && !fstatat(fd, entry->d_name, &st, 0) && S_ISREG(st.st_mode)))
			*bytes += st.st_size;

		if (elapsed_ms(&start) >= budget_ms)
		{
			complete = 0;
			break;
		}
	}
	while (dir)
		dir = count_leave(dir);
	return complete;
}

/* Decodes the five entities of XML in place */
static void xml_unescape(char *text)
{
	static const struct
	{
		const char *name;
		char c;
	} entities[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
	char *in = text, *out = text;

	while (*in)
	{
		unsigned int i;

		for (i = 0; i < sizeof(entities) / sizeof(entities[0]); i++)
			if (!strncmp(in, entities[i].name, strlen(entities[i].name)))
				break;
		if (i < sizeof(entities) / sizeof(entities[0]))
		{
			*out++ = entities[i].c;
			in += strlen(entities[i].name);
		}
		else
			*out++ = *in++;
	}
	*out = 0;
}

/* The comment of shared-mime-info for a MIME type (the untranslated one, as
   the rest of the window is English): <type>.xml in the mime directory of
   XDG_DATA_HOME, then of XDG_DATA_DIRS. 0 when none has it */
static int mime_comment(const char *mime, char *out, size_t size)
{
	const char *home = getenv("HOME"), *data_home = getenv("XDG_DATA_HOME"), *dirs = getenv("XDG_DATA_DIRS");
	const char *system = dirs && *dirs ? dirs : "/usr/local/share:/usr/share";
	char *list, *path, *text, *tok, *save = NULL;
	int found = 0;

	// The buffers are not on the stack: an AxRT process may have a small one
	list = malloc(MIME_LIST_SIZE + ICONHOST_PATH + MIME_XML_SIZE);
	if (!list)
		return 0;
	path = list + MIME_LIST_SIZE;
	text = path + ICONHOST_PATH;
	if (data_home && data_home[0] == '/')
		snprintf(list, MIME_LIST_SIZE, "%s:%s", data_home, system);
	else if (home && home[0] == '/')
		snprintf(list, MIME_LIST_SIZE, "%s/.local/share:%s", home, system);
	else
		snprintf(list, MIME_LIST_SIZE, "%s", system);

	for (tok = strtok_r(list, ":", &save); tok && !found; tok = strtok_r(NULL, ":", &save))
	{
		char *start, *end;
		size_t got;
		FILE *f;

		if (tok[0] != '/' || (size_t)snprintf(path, ICONHOST_PATH, "%s/mime/%s.xml", tok, mime) >= ICONHOST_PATH ||
			!(f = fopen(path, "re")))
			continue;
		got = fread(text, 1, MIME_XML_SIZE - 1, f);
		fclose(f);
		text[got] = 0;
		if ((start = strstr(text, "<comment>")) && (end = strstr(start += 9, "</comment>")))
		{
			*end = 0;
			xml_unescape(start);
			snprintf(out, size, "%s", start);
			found = 1;
		}
	}
	free(list);
	return found;
}

/* "Plain text document (text/plain)" for the object st describes */
static void type_text(const char *path, const char *name, const struct stat *st, char *out, size_t size)
{
	const char *mime;
	char comment[ICONHOST_TEXT / 2]; /* with the MIME type after it */

	if (S_ISDIR(st->st_mode))
		mime = "inode/directory";
	else if (S_ISCHR(st->st_mode))
		mime = "inode/chardevice";
	else if (S_ISBLK(st->st_mode))
		mime = "inode/blockdevice";
	else if (S_ISFIFO(st->st_mode))
		mime = "inode/fifo";
	else if (S_ISSOCK(st->st_mode))
		mime = "inode/socket";
	else if (S_ISLNK(st->st_mode))
		mime = "inode/symlink";
	else
	{
		unsigned char *data = malloc(SNIFF_SIZE);
		int fd, len = -1;

		if (data && (fd = open(path, O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK)) >= 0)
		{
			len = (int)read(fd, data, SNIFF_SIZE);
			close(fd);
		}
		mime = mimehost_type(name, 0, (st->st_mode & 0111) != 0, (long)st->st_size, data, data ? len : -1);
		free(data);
	}
	if (mime_comment(mime, comment, sizeof(comment)))
		snprintf(out, size, "%s (%s)", comment, mime);
	else
		snprintf(out, size, "%s", mime);
}

/* "-rw-r--r-- (0644)" */
static void permissions_text(mode_t mode, char *out, size_t size)
{
	char bits[11];

	bits[0] = S_ISDIR(mode) ? 'd' : S_ISLNK(mode) ? 'l' : S_ISCHR(mode) ? 'c' : S_ISBLK(mode) ? 'b' : '-';
	if (S_ISFIFO(mode))
		bits[0] = 'p';
	else if (S_ISSOCK(mode))
		bits[0] = 's';
	for (int i = 0; i < 9; i++)
		bits[1 + i] = (mode & (0400 >> i)) ? "rwxrwxrwx"[i] : '-';
	if (mode & S_ISUID)
		bits[3] = (mode & S_IXUSR) ? 's' : 'S';
	if (mode & S_ISGID)
		bits[6] = (mode & S_IXGRP) ? 's' : 'S';
	if (mode & S_ISVTX)
		bits[9] = (mode & S_IXOTH) ? 't' : 'T';
	bits[10] = 0;
	snprintf(out, size, "%s (%04o)", bits, (unsigned int)(mode & 07777));
}

/* "name (number)" of a user, or the number alone */
static void owner_text(uid_t uid, char *out, size_t size)
{
	struct passwd pw, *found = NULL;
	char *buf = malloc(ACCOUNT_SIZE);

	if (buf && !getpwuid_r(uid, &pw, buf, ACCOUNT_SIZE, &found) && found)
		snprintf(out, size, "%s (%u)", found->pw_name, (unsigned int)uid);
	else
		snprintf(out, size, "%u", (unsigned int)uid);
	free(buf);
}

/* The same for a group */
static void group_text(gid_t gid, char *out, size_t size)
{
	struct group gr, *found = NULL;
	char *buf = malloc(ACCOUNT_SIZE);

	if (buf && !getgrgid_r(gid, &gr, buf, ACCOUNT_SIZE, &found) && found)
		snprintf(out, size, "%s (%u)", found->gr_name, (unsigned int)gid);
	else
		snprintf(out, size, "%u", (unsigned int)gid);
	free(buf);
}

/* The mount a path is on: the longest mount point it is in (the later mount
   wins a tie, as it covers the earlier one) */
static void volume_text(const char *path, char *out, size_t size)
{
	char *real, *buf;
	struct mntent entry;
	size_t best = 0;
	int found = 0;
	FILE *f;

	out[0] = 0;
	if (!(real = malloc(2 * ICONHOST_PATH)))
		return;
	buf = real + ICONHOST_PATH;
	if (!realpath(path, real))
		snprintf(real, ICONHOST_PATH, "%s", path);
	if (!(f = setmntent("/proc/self/mounts", "re")))
	{
		free(real);
		return;
	}
	while (getmntent_r(f, &entry, buf, ICONHOST_PATH))
	{
		size_t len = strlen(entry.mnt_dir);

		if (strncmp(real, entry.mnt_dir, len) || (len > 1 && real[len] && real[len] != '/') || (found && len < best))
			continue;
		best = len;
		found = 1;
		snprintf(out, size, "%s (%s) on %s", entry.mnt_fsname, entry.mnt_type, entry.mnt_dir);
	}
	endmntent(f);
	free(real);
}

int iconhost_info(const char *path, char separator, int budget_ms, struct IconHostInfo *info)
{
	struct stat link, st;
	const char *slash;
	char text[ICONHOST_TEXT - 16], human[64], total[64]; /* the type, before a prefix goes on it */
	struct statvfs fs;
	size_t len;
	int saved;

	memset(info, 0, sizeof(*info));
	if (!path || path[0] != '/' || (len = strlen(path)) >= ICONHOST_PATH || lstat(path, &link))
	{
		if (path && path[0] != '/')
			errno = EINVAL;
		return 0;
	}

	/* Name and location, without trailing slashes */
	while (len > 1 && path[len - 1] == '/')
		len--;
	for (slash = path + len - 1; slash > path && *slash != '/'; slash--)
		;
	if (len == 1)
		snprintf(info->name, sizeof(info->name), "/");
	else
	{
		snprintf(info->name, sizeof(info->name), "%.*s", (int)(path + len - slash - 1), slash + 1);
		snprintf(info->location, sizeof(info->location), "%.*s", slash == path ? 1 : (int)(slash - path), path);
	}

	/* A symbolic link: its target, and the object it leads to */
	st = link;
	if (S_ISLNK(link.st_mode))
	{
		ssize_t got = readlink(path, info->target, sizeof(info->target) - 1);

		info->target[got > 0 ? got : 0] = 0;
		if (stat(path, &st))
			st = link;
	}

	type_text(path, info->name, &st, text, sizeof(text));
	if (S_ISLNK(link.st_mode))
		snprintf(info->type, sizeof(info->type), S_ISLNK(st.st_mode) ? "Broken link (%s)" : "Link to %s", text);
	else
		snprintf(info->type, sizeof(info->type), "%s", text);

	/* Size, or what is in a directory */
	if (S_ISDIR(st.st_mode))
	{
		unsigned long long items, bytes;
		char count[32];

		info->directory = 1;
		info->counted = count_contents(path, budget_ms, &items, &bytes);
		group_number(count, sizeof(count), items, separator);
		size_text(human, sizeof(human), bytes, separator);
		if (!items && info->counted)
			snprintf(info->size, sizeof(info->size), "Empty");
		else
			snprintf(info->size,
					 sizeof(info->size),
					 "%s%s %s, totalling %s%s",
					 info->counted ? "" : "at least ",
					 count,
					 items == 1 ? "item" : "items",
					 info->counted ? "" : "at least ",
					 human);
	}
	else if (S_ISREG(st.st_mode))
		size_text(info->size, sizeof(info->size), st.st_size, separator);

	saved = errno;
	if (!linux_date_format_host(info->modified, sizeof(info->modified), st.st_mtime))
		info->modified[0] = 0;
	if (!linux_date_format_host(info->accessed, sizeof(info->accessed), st.st_atime))
		info->accessed[0] = 0;
	owner_text(st.st_uid, info->owner, sizeof(info->owner));
	group_text(st.st_gid, info->group, sizeof(info->group));
	permissions_text(st.st_mode, info->permissions, sizeof(info->permissions));
	info->mode = st.st_mode & 07777;

	volume_text(path, info->volume, sizeof(info->volume));
	if (!statvfs(path, &fs) && fs.f_blocks)
	{
		human_size(human, sizeof(human), (unsigned long long)fs.f_bavail * fs.f_frsize, separator);
		human_size(total, sizeof(total), (unsigned long long)fs.f_blocks * fs.f_frsize, separator);
		snprintf(info->free_space, sizeof(info->free_space), "%s of %s", human, total);
	}
	errno = saved;
	return 1;
}

int iconhost_disk_space(const char *path, char separator, struct IconHostSpace *space)
{
	struct statvfs fs;
	if (statvfs(path, &fs))
		return 0;
	unsigned long long unit = fs.f_frsize, used = fs.f_blocks - fs.f_bfree, both = used + fs.f_bavail;
	size_text(space->capacity, sizeof(space->capacity), fs.f_blocks * unit, separator);
	size_text(space->used, sizeof(space->used), used * unit, separator);
	size_text(space->available, sizeof(space->available), fs.f_bavail * unit, separator);
	// in blocks: no overflow below 2^54 of them
	space->used_permille = both ? (int)((used * 1000 + both - 1) / both) : -1;
	space->read_only = (fs.f_flag & ST_RDONLY) != 0;
	return 1;
}

int iconhost_set_mode(const char *path, unsigned int mode, char *error, int len)
{
	char buf[256];

	if (!chmod(path, mode & 07777))
		return 1;
	if (error && len > 0)
		snprintf(error, len, "%s", strerror_r(errno, buf, sizeof(buf)));
	return 0;
}

/* The length of path without the slashes it ends with ("/" stays) */
static size_t path_length(const char *path)
{
	size_t len = strlen(path);

	while (len > 1 && path[len - 1] == '/')
		--len;
	return len;
}

int iconhost_media_label(const char *path, const char *source, const char *point, int read_only, const char *user)
{
	static const char *const roots[] = {"/media/", "/run/media/"};
	size_t len, user_len, i;
	char *buf = NULL; /* the stacks of the tasks of AxRT are small */
	struct passwd account, *found = NULL;
	int media = 0;

	if (!path || !source || !point || read_only || strncmp(source, "/dev/", 5) || !source[5])
		return 0;
	if (!user)
	{
		if (!(buf = malloc(ACCOUNT_SIZE)) || getpwuid_r(getuid(), &account, buf, ACCOUNT_SIZE, &found) || !found)
		{
			free(buf);
			return 0;
		}
		user = found->pw_name;
	}
	len = path_length(point);
	user_len = strlen(user);
	if (user_len && !strchr(user, '/') && path_length(path) == len && !strncmp(path, point, len))
		for (i = 0; !media && i < sizeof(roots) / sizeof(roots[0]); ++i)
		{
			size_t root = strlen(roots[i]), name = root + user_len + 1;

			/* one directory below the user's: no more slashes */
			media = !strncmp(point, roots[i], root) && !strncmp(point + root, user, user_len) &&
					point[root + user_len] == '/' && name < len && !memchr(point + name, '/', len - name);
		}
	free(buf);
	return media;
}
