/*

Directory Opus 5
AxRT (Linux) port: the icons of network shares on the desktop, host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host code (glibc). A thread of its own looks at the shares: the tasks of
 * DOpus reach files through the one task of the file system of the
 * runtime, and a share that answers slowly would hold every file of DOpus.
 */

#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_icon_temp.h"
#include "linux_share_host.h"

/* At most that many shares, each with a Disk.info of at most that size */
#define SHARE_ICONS 16
#define SHARE_ICON_MAX (4L << 20)

/* The numbers of the copies go round from 1 to that */
#define SHARE_SERIAL_MAX 0x7fffffffu

/* A share of sharehost_icon(). Entries are never removed, so a pointer to
   one lasts; copy, serial, mtime and size change only in the thread, under
   share_lock */
typedef struct
{
	char root[PATH_MAX];
	char *copy;			   /* the copy of its Disk.info, NULL for none */
	unsigned int serial;   /* of the copy */
	struct timespec mtime; /* of the Disk.info copied */
	off_t size;
	char wanted; /* to look for again */
} ShareIcon;

static pthread_mutex_t share_lock = PTHREAD_MUTEX_INITIALIZER;
static ShareIcon share_icons[SHARE_ICONS];
static int share_count, share_looking, share_changed, share_pruned; /* under share_lock */
static unsigned int share_serial;									/* under share_lock */
static char share_cache[PATH_MAX];									/* set before the first thread, then fixed */

/* A copy of file in the cache: its path, to free; NULL when it failed */
static char *share_copy(const char *file)
{
	char buf[16384], *copy = icon_temp_create(share_cache, "share");
	ssize_t got = -1;
	int in, out, ok = 0;

	if (!copy)
		return NULL;
	if ((in = open(file, O_RDONLY | O_CLOEXEC)) >= 0)
	{
		if ((out = open(copy, O_WRONLY | O_TRUNC | O_CLOEXEC)) >= 0)
		{
			ok = 1;
			while (ok && (got = read(in, buf, sizeof(buf))) > 0)
				ok = write(out, buf, (size_t)got) == got;
			ok = !close(out) && ok && !got;
		}
		close(in);
	}
	if (!ok)
	{
		unlink(copy);
		free(copy);
		copy = NULL;
	}
	return copy;
}

/* The next share asked for (asked for no more), its Disk.info into file
   (PATH_MAX + 16); NULL for none. Under share_lock */
static ShareIcon *share_next(char *file)
{
	int i;

	for (i = 0; i < share_count; i++)
		if (share_icons[i].wanted)
		{
			share_icons[i].wanted = 0;
			snprintf(file, PATH_MAX + 16, "%s/Disk.info", share_icons[i].root);
			return &share_icons[i];
		}
	return NULL;
}

/* A look at the Disk.info file of icon, in the thread without share_lock
   (the fields of the copy change only there): 1 with a new copy in *copy
   when it is new or changed, 0 when there is none, -1 as it was (also when
   a copy failed: the next look tries again) */
static int share_answer(const ShareIcon *icon, const char *file, struct stat *st, char **copy)
{
	*copy = NULL;
	if (stat(file, st) || !S_ISREG(st->st_mode) || st->st_size > SHARE_ICON_MAX)
		return 0;
	if (icon->copy && st->st_size == icon->size && st->st_mtim.tv_sec == icon->mtime.tv_sec &&
		st->st_mtim.tv_nsec == icon->mtime.tv_nsec)
		return -1;
	return (*copy = share_copy(file)) ? 1 : -1;
}

/* The new copy of icon (of the Disk.info st), or none; its old copy goes
   and the desktop learns of it. Under share_lock */
static void share_set(ShareIcon *icon, char *copy, const struct stat *st)
{
	if (icon->copy)
	{
		unlink(icon->copy);
		free(icon->copy);
	}
	if ((icon->copy = copy))
	{
		icon->serial = share_serial = share_serial % SHARE_SERIAL_MAX + 1;
		icon->mtime = st->st_mtim;
		icon->size = st->st_size;
	}
	share_changed = 1;
}

/* The thread: each share asked for, until none is */
static void *share_look(void *arg)
{
	char *file = malloc(PATH_MAX + 16), *copy;
	ShareIcon *icon;
	struct stat st;
	int prune, answer;

	(void)arg;
	// The cache once, without the copies of a DOpus that is gone
	pthread_mutex_lock(&share_lock);
	prune = !share_pruned;
	share_pruned = 1;
	pthread_mutex_unlock(&share_lock);
	if (prune)
	{
		icon_cache_mkdirs(share_cache);
		icon_temp_prune(share_cache, "share", 0);
	}

	pthread_mutex_lock(&share_lock);
	while (file && (icon = share_next(file)))
	{
		pthread_mutex_unlock(&share_lock);
		answer = share_answer(icon, file, &st, &copy);
		pthread_mutex_lock(&share_lock);
		// A new copy, or a Disk.info gone with its copy
		if (answer > 0 || (!answer && icon->copy))
			share_set(icon, copy, &st);
	}
	share_looking = 0;
	pthread_mutex_unlock(&share_lock);
	free(file);
	return NULL;
}

/* The directory of the copies, once. Under share_lock */
static void share_cache_dir(void)
{
	const char *xdg = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");

	if (share_cache[0])
		return;
	if (xdg && *xdg == '/')
		snprintf(share_cache, sizeof(share_cache), "%s/dopus5/shares", xdg);
	else if (home && *home == '/')
		snprintf(share_cache, sizeof(share_cache), "%s/.cache/dopus5/shares", home);
}

/* The entry of root, added when new; NULL when the table is full. Under
   share_lock */
static ShareIcon *share_entry(const char *root)
{
	int i;

	for (i = 0; i < share_count; i++)
		if (!strcmp(share_icons[i].root, root))
			return &share_icons[i];
	if (share_count == SHARE_ICONS)
		return NULL;
	strcpy(share_icons[share_count].root, root);
	return &share_icons[share_count++];
}

/* The thread, unless it runs or the cache is not known: it ends when it has
   looked, a share that does not answer holds it, and no one waits for it.
   No signal of the runtime goes to it. Under share_lock */
static void share_start(void)
{
	pthread_attr_t attr;
	pthread_t thread;
	sigset_t all, old;

	if (!share_cache[0] || share_looking || pthread_attr_init(&attr))
		return;
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &old);
	share_looking = !pthread_create(&thread, &attr, share_look, NULL);
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	pthread_attr_destroy(&attr);
}

unsigned int sharehost_icon(const char *root, int look, char *file, size_t len)
{
	ShareIcon *icon;
	unsigned int found = 0;

	if (strlen(root) >= PATH_MAX)
		return 0;
	pthread_mutex_lock(&share_lock);
	share_cache_dir();
	if ((icon = share_entry(root)))
	{
		if (icon->copy && (!file || strlen(icon->copy) < len))
		{
			if (file)
				strcpy(file, icon->copy);
			found = icon->serial;
		}
		if (look)
		{
			icon->wanted = 1;
			share_start();
		}
	}
	pthread_mutex_unlock(&share_lock);
	return found;
}

int sharehost_icons_changed(void)
{
	int changed;

	pthread_mutex_lock(&share_lock);
	changed = share_changed;
	share_changed = 0;
	pthread_mutex_unlock(&share_lock);
	return changed;
}
