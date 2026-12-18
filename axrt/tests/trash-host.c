/* trash-host: checks Program/linux_trash_host.c, a host program. Delete
   moves files into the Trash of the desktop (freedesktop.org Trash
   specification 1.0): the trash in the home directory for a file on its
   file system, else $topdir/.Trash/<uid> (a sticky .Trash, not a link) or
   $topdir/.Trash-<uid>; info/<name>.trashinfo with the Path (percent-encoded,
   relative to the top directory there) and the local DeletionDate; a taken
   name numbered (name.2.ext), a long one shortened at a whole UTF-8
   character; directorysizes for the directories. While the file system has
   less than the free share, the oldest items go first (an item without a
   valid date counts as the oldest), also from the thread that keeps it.
   Items as old as the age of the Environment or older go, by their
   DeletionDate; younger ones and one without a valid date stay, also in
   the thread. Empty Trash of the desktop icon removes every item, the
   files without a .trashinfo and the .trashinfo files without a file, but
   keeps the .trashinfo of an item that stays; the icon is full while a
   trash of the user has an entry in files/, and the trash in the home
   directory is made for it.
   The top directories of other file systems come from tmpfs in a user and
   mount namespace of a child process. Prints "result: PASS" when every
   check passes. */
#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_trash_host.h"

#define NOW 1797505200 /* 2026-12-17 11:00:00 UTC, 12:00 in Warsaw */
#define DAY 86400

static int count_lines(const char *text)
{
	int n = 0;

	for (; *text; text++)
		n += *text == '\n';
	return n;
}

/* The number of entries of a directory but . and .. */
static int entries(const char *dir)
{
	char command[PATH_MAX + 64], line[32] = "";
	FILE *p;

	fits(snprintf(command, sizeof(command), "find '%s' -mindepth 1 -maxdepth 1 | wc -l", dir), sizeof(command));
	if ((p = popen(command, "r")))
	{
		if (!fgets(line, sizeof(line), p))
			line[0] = 0;
		pclose(p);
	}
	return atoi(line);
}

static void place_at(TrashPlace *place, const char *dir, const char *top)
{
	fits(snprintf(place->dir, sizeof(place->dir), "%s", dir), sizeof(place->dir));
	fits(snprintf(place->top, sizeof(place->top), "%s", top), sizeof(place->top));
}

/* Trashes work/name into place; the errno */
static int trash(const char *name, const TrashPlace *place, time_t when)
{
	return trashhost_move(at(name), place, when);
}

static void home(TrashPlace *place)
{
	char expected[PATH_MAX + 256], name[300], got[PATH_MAX + 64];
	const char *info;
	struct stat st;
	int err, i;

	mkdir(at("src"), 0755);
	write_path(at("src/a b ł.txt"), "one");
	err = trashhost_find(at("src/a b ł.txt"), place);
	fits(snprintf(got, sizeof(got), "%d %s top \"%s\"", err, place->dir, place->top), sizeof(got));
	check_got(!err && !strcmp(place->dir, at("data/Trash")) && !place->top[0],
			  "a file on the file system of the home directory: $XDG_DATA_HOME/Trash",
			  got);
	check_got(!stat(at("data/Trash/files"), &st) && (st.st_mode & 0777) == 0700 && !stat(at("data/Trash/info"), &st) &&
				  (st.st_mode & 0777) == 0700,
			  "files/ and info/ made with mode 0700",
			  at("data/Trash"));

	err = trash("src/a b ł.txt", place, NOW);
	info = path_text(at("data/Trash/info/a b ł.txt.trashinfo"));
	fits(snprintf(expected,
				  sizeof(expected),
				  "[Trash Info]\nPath=%s/src/a%%20b%%20%%C5%%82.txt\nDeletionDate=2026-12-17T12:00:00\n",
				  work),
		 sizeof(expected));
	check_got(!err && !strcmp(info, expected), "the .trashinfo: Path percent-encoded, DeletionDate local", info);
	check_got(!path_exists(at("src/a b ł.txt")) && !strcmp(path_text(at("data/Trash/files/a b ł.txt")), "one"),
			  "the file in files/, gone from its directory",
			  "files/a b ł.txt");

	for (i = 2; i <= 3; i++)
	{
		write_path(at("src/a b ł.txt"), "again");
		err = trash("src/a b ł.txt", place, NOW);
		fits(snprintf(name, sizeof(name), "data/Trash/files/a b ł.%d.txt", i), sizeof(name));
		check_got(!err && path_exists(at(name)), "a taken name: a number before the extension", name);
	}
	write_path(at("src/.hidden"), "h");
	trash("src/.hidden", place, NOW);
	write_path(at("src/.hidden"), "h");
	err = trash("src/.hidden", place, NOW);
	check_got(
		!err && path_exists(at("data/Trash/files/.hidden.2")) && path_exists(at("data/Trash/info/.hidden.2.trashinfo")),
		"a taken name starting with a dot: the number at its end",
		".hidden.2");

	// A file in files/ without its .trashinfo keeps its name
	write_path(at("data/Trash/files/orphan.txt"), "old");
	write_path(at("src/orphan.txt"), "new");
	err = trash("src/orphan.txt", place, NOW);
	check_got(!err && !strcmp(path_text(at("data/Trash/files/orphan.txt")), "old") &&
				  !strcmp(path_text(at("data/Trash/files/orphan.2.txt")), "new"),
			  "a name taken in files/ alone is not overwritten",
			  "orphan.2.txt");

	// 125 times "ł" and ".txt": 254 bytes, its .trashinfo would not fit
	strcpy(name, "src/");
	for (i = 0; i < 125; i++)
		strcat(name, "ł");
	strcat(name, ".txt");
	write_path(at(name), "long");
	err = trash(name, place, NOW);
	{
		char command[PATH_MAX + 64], line[NAME_MAX + 2] = "";
		FILE *p;
		size_t len;

		fits(snprintf(command, sizeof(command), "ls '%s' | grep '^ł'", at("data/Trash/files")), sizeof(command));
		if ((p = popen(command, "r")))
		{
			if (!fgets(line, sizeof(line), p))
				line[0] = 0;
			pclose(p);
		}
		line[strcspn(line, "\n")] = 0;
		len = strlen(line);
		fits(snprintf(got, sizeof(got), "%d, %zu bytes", err, len), sizeof(got));
		check_got(!err && len <= NAME_MAX - 10 && len > 200 && !strcmp(line + len - 4, ".txt") && (len - 4) % 2 == 0,
				  "a long name shortened at a whole character, its extension kept",
				  got);
		fits(snprintf(command, sizeof(command), "data/Trash/info/%s.trashinfo", line), sizeof(command));
		info = path_text(at(command));
		check_got(strstr(info, "%C5%82%C5%82.txt\n") && count_lines(info) == 3,
				  "the .trashinfo keeps the whole name",
				  "Path=...%C5%82.txt");
	}

	// A directory, a link (trashed as the link), a path through a linked
	// directory (Path names the real one)
	mkdir(at("src/dir with sub"), 0755);
	mkdir(at("src/dir with sub/sub"), 0755);
	{
		char block[4096];

		memset(block, 'x', sizeof(block) - 1);
		block[sizeof(block) - 1] = 0;
		write_path(at("src/dir with sub/sub/file"), block);
	}
	err = trash("src/dir with sub", place, NOW);
	check_got(!err && path_exists(at("data/Trash/files/dir with sub/sub/file")),
			  "a directory with its contents",
			  "dir with sub");
	if (symlink("a b ł.txt", at("src/link")))
		perror("symlink");
	err = trash("src/link", place, NOW);
	check_got(!err && !lstat(at("data/Trash/files/link"), &st) && S_ISLNK(st.st_mode),
			  "a link goes as the link",
			  "files/link");
	if (symlink("src", at("srclink")))
		perror("symlink");
	write_path(at("src/via link.txt"), "v");
	err = trash("srclink/via link.txt", place, NOW);
	fits(snprintf(expected, sizeof(expected), "Path=%s/src/via%%20link.txt\n", work), sizeof(expected));
	info = path_text(at("data/Trash/info/via link.txt.trashinfo"));
	check_got(!err && strstr(info, expected), "a path through a linked directory: Path of the real one", info);
	check_got(trash("src/missing", place, NOW) == ENOENT, "a missing file: ENOENT", "src/missing");
	{
		TrashPlace *gone = malloc(sizeof(*gone));

		err = gone ? trashhost_find(at("src/missing"), gone) : ENOMEM;
		check_got(!err && !strcmp(gone->dir, place->dir),
				  "the trash of a file that is gone: that of its directory",
				  gone ? gone->dir : "");
		free(gone);
	}
	{
		char year[8];
		time_t now = time(NULL);
		struct tm tm;

		localtime_r(&now, &tm);
		strftime(year, sizeof(year), "%Y-", &tm);
		write_path(at("src/now.txt"), "n");
		err = trash("src/now.txt", place, 0);
		info = strstr(path_text(at("data/Trash/info/now.txt.trashinfo")), "DeletionDate=");
		check_got(!err && info && !strncmp(info + 13, year, 5),
				  "now 0: the DeletionDate of the time of the host",
				  info ? info : "none");
	}
	fits(snprintf(got,
				  sizeof(got),
				  "%d %d %d %d %d",
				  trashhost_fault(0),
				  trashhost_fault(ENOENT),
				  trashhost_fault(EXDEV),
				  trashhost_fault(EROFS),
				  trashhost_fault(ELOOP)),
		 sizeof(got));
	check_got(trashhost_fault(0) == TRASH_FAULT_NONE && trashhost_fault(ENOENT) == TRASH_FAULT_NOT_FOUND &&
				  trashhost_fault(EXDEV) == TRASH_FAULT_DEVICE && trashhost_fault(EROFS) == TRASH_FAULT_READ_ONLY &&
				  trashhost_fault(ELOOP) == TRASH_FAULT_OTHER,
			  "the kinds of the faults",
			  got);
	check_got(trash("src/.", place, NOW) == EINVAL, "\".\": EINVAL", "src/.");

	// directorysizes: the directory, du -B1, the mtime of its .trashinfo
	trashhost_update_sizes(place->dir);
	{
		char command[PATH_MAX + 64], du[64] = "";
		FILE *p;
		struct stat info_st, before, after;

		fits(snprintf(command, sizeof(command), "du -sB1 '%s' | cut -f1", at("data/Trash/files/dir with sub")),
			 sizeof(command));
		if ((p = popen(command, "r")))
		{
			if (!fgets(du, sizeof(du), p))
				du[0] = 0;
			pclose(p);
		}
		du[strcspn(du, "\n")] = 0;
		stat(at("data/Trash/info/dir with sub.trashinfo"), &info_st);
		fits(snprintf(expected, sizeof(expected), "%s %lld dir%%20with%%20sub\n", du, (long long)info_st.st_mtime),
			 sizeof(expected));
		info = path_text(at("data/Trash/directorysizes"));
		check_got(
			!strcmp(info, expected), "directorysizes: du -B1, the mtime of the .trashinfo, the encoded name", info);
		stat(at("data/Trash/directorysizes"), &before);
		trashhost_update_sizes(place->dir);
		stat(at("data/Trash/directorysizes"), &after);
		check_got(before.st_ino == after.st_ino, "directorysizes unchanged: not written again", "same inode");
	}
}

/* A free share that grows by 0.05 with each item gone from info/ of 5:
   0.21 with 2 left */
static double fake_share(const char *trash, void *data)
{
	char info[PATH_MAX];

	(void)data;
	fits(snprintf(info, sizeof(info), "%s/info", trash), sizeof(info));
	return 0.31 - 0.05 * entries(info);
}

static double no_share(const char *trash, void *data)
{
	(void)trash;
	return *(double *)data;
}

static void purge(void)
{
	static const struct
	{
		const char *name;
		time_t when;
	} items[] = {{"f1", NOW + DAY}, {"f2", NOW}, {"f3", NOW + 3 * DAY}, {"f4", NOW + 2 * DAY}, {"f5", NOW + 4 * DAY}};
	TrashPlace place;
	double share;
	char got[128];
	size_t i;
	int removed;

	mkdir(at("purge"), 0700);
	mkdir(at("purge/files"), 0700);
	mkdir(at("purge/info"), 0700);
	place_at(&place, at("purge"), "");
	for (i = 0; i < sizeof(items) / sizeof(items[0]); i++)
	{
		char name[32];

		fits(snprintf(name, sizeof(name), "src/%s", items[i].name), sizeof(name));
		write_path(at(name), items[i].name);
		trash(name, &place, items[i].when);
	}
	// f5, the newest, with a broken date
	write_path(at("purge/info/f5.trashinfo"), "[Trash Info]\nPath=/x/f5\nDeletionDate=yesterday\n");

	removed = trashhost_purge(place.dir, 0.20, fake_share, NULL);
	fits(snprintf(got,
				  sizeof(got),
				  "%d removed, f3 %s, f4 %s",
				  removed,
				  path_exists(at("purge/files/f3")) ? "kept" : "gone",
				  path_exists(at("purge/files/f4")) ? "kept" : "gone"),
		 sizeof(got));
	check_got(removed == 3 && !path_exists(at("purge/files/f5")) && !path_exists(at("purge/files/f2")) &&
				  !path_exists(at("purge/files/f1")) && !path_exists(at("purge/info/f1.trashinfo")) &&
				  path_exists(at("purge/files/f3")) && path_exists(at("purge/files/f4")),
			  "below the free share: the oldest go first, a broken date first of all, until it is reached",
			  got);

	share = 0.5;
	check_got(!trashhost_purge(place.dir, 0.20, no_share, &share) && entries(at("purge/info")) == 2,
			  "free share reached: nothing removed",
			  "2 items");
	share = -1;
	check_got(!trashhost_purge(place.dir, 0.20, no_share, &share) && entries(at("purge/info")) == 2,
			  "free share unknown: nothing removed",
			  "2 items");

	// A tree with directories without write permission
	mkdir(at("src/locked"), 0755);
	mkdir(at("src/locked/inner"), 0755);
	write_path(at("src/locked/inner/file"), "x");
	trash("src/locked", &place, NOW + 5 * DAY);
	chmod(at("purge/files/locked/inner"), 0500);
	chmod(at("purge/files/locked"), 0500);
	share = 0;
	removed = trashhost_purge(place.dir, 0.20, no_share, &share);
	fits(snprintf(got, sizeof(got), "%d removed, %d left in files/", removed, entries(at("purge/files"))), sizeof(got));
	check_got(removed == 3 && !entries(at("purge/files")) && !entries(at("purge/info")),
			  "emptied to the last item, directories without write permission too",
			  got);

	share = trashhost_free_share(work, NULL);
	fits(snprintf(got, sizeof(got), "%.3f", share), sizeof(got));
	check_got(share > 0 && share <= 1, "the free share of a real file system (statvfs)", got);
}

static void expire(void)
{
	static const struct
	{
		const char *name;
		time_t when;
	} items[] = {{"e-old", NOW - 40 * DAY}, {"e-edge", NOW - 30 * DAY}, {"e-young", NOW - 29 * DAY}, {"e-new", NOW}};
	TrashPlace place;
	char got[128];
	size_t i;
	int removed;

	mkdir(at("expire"), 0700);
	mkdir(at("expire/files"), 0700);
	mkdir(at("expire/info"), 0700);
	place_at(&place, at("expire"), "");
	for (i = 0; i < sizeof(items) / sizeof(items[0]); i++)
	{
		char name[32];

		fits(snprintf(name, sizeof(name), "src/%s", items[i].name), sizeof(name));
		write_path(at(name), items[i].name);
		trash(name, &place, items[i].when);
	}
	write_path(at("expire/files/e-nodate"), "x");
	write_path(at("expire/info/e-nodate.trashinfo"), "[Trash Info]\nPath=/x/e-nodate\nDeletionDate=yesterday\n");

	check_got(
		!trashhost_expire(place.dir, NOW, 0) && entries(at("expire/info")) == 5, "no age: every item stays", "5 items");
	removed = trashhost_expire(place.dir, NOW, 30 * DAY);
	fits(snprintf(got, sizeof(got), "%d removed, %d left", removed, entries(at("expire/info"))), sizeof(got));
	check_got(removed == 2 && !path_exists(at("expire/files/e-old")) &&
				  !path_exists(at("expire/info/e-old.trashinfo")) && !path_exists(at("expire/files/e-edge")) &&
				  path_exists(at("expire/files/e-young")) && path_exists(at("expire/files/e-new")) &&
				  path_exists(at("expire/files/e-nodate")),
			  "30 days: the items deleted 30 days ago or before go, younger ones and one without a date stay",
			  got);
	removed = trashhost_expire(place.dir, NOW + 2 * DAY, 30 * DAY);
	fits(snprintf(got, sizeof(got), "%d removed", removed), sizeof(got));
	check_got(removed == 1 && !path_exists(at("expire/files/e-young")) && path_exists(at("expire/files/e-new")),
			  "two days later the next one",
			  got);
}

static const char *seen[8];
static int seen_count;

static void collect(const char *trash, void *data)
{
	(void)data;
	if (seen_count < 8)
		seen[seen_count] = strdup(trash);
	seen_count++;
}

static void each(void)
{
	char mounts[PATH_MAX * 4], name[64], got[PATH_MAX * 3];
	unsigned uid = (unsigned)getuid();

	mkdir(at("mnt1"), 0755);
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u", uid), sizeof(name));
	mkdir(at(name), 0700);
	mkdir(at("mnt 2"), 0755);
	mkdir(at("mnt 2/.Trash"), 0755);
	chmod(at("mnt 2/.Trash"), 01777);
	fits(snprintf(name, sizeof(name), "mnt 2/.Trash/%u", uid), sizeof(name));
	mkdir(at(name), 0700);
	mkdir(at("mnt3"), 0755);
	fits(snprintf(name, sizeof(name), "mnt3/.Trash-%u", uid), sizeof(name));
	mkdir(at(name), 0700);
	mkdir(at("mnt4"), 0755);
	fits(snprintf(name, sizeof(name), "mnt4/.Trash-%u", uid), sizeof(name));
	if (symlink(at("mnt1"), at(name)))
		perror("symlink");
	fits(snprintf(mounts,
				  sizeof(mounts),
				  "/dev/fake1 %s/mnt1 ext4 rw 0 0\n"
				  "/dev/fake2 %s/mnt\\0402 ext4 rw 0 0\n"
				  "tmpfs %s/mnt3 tmpfs rw 0 0\n"
				  "/dev/fake4 %s/mnt4 ext4 rw 0 0\n"
				  "/dev/fake1 %s/mnt1 ext4 rw 0 0\n",
				  work,
				  work,
				  work,
				  work,
				  work),
		 sizeof(mounts));
	write_path(at("mounts"), mounts);
	trashhost_each(at("mounts"), collect, NULL);
	fits(snprintf(got,
				  sizeof(got),
				  "%d: %s | %s | %s",
				  seen_count,
				  seen_count > 0 ? seen[0] : "",
				  seen_count > 1 ? seen[1] : "",
				  seen_count > 2 ? seen[2] : ""),
		 sizeof(got));
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u", uid), sizeof(name));
	{
		char second[PATH_MAX];

		fits(snprintf(second, sizeof(second), "%s/mnt 2/.Trash/%u", work, uid), sizeof(second));
		check_got(
			seen_count == 3 && !strcmp(seen[0], at("data/Trash")) && !strcmp(seen[1], at(name)) &&
				!strcmp(seen[2], second),
			"the trashes: home, then the block devices (an escaped mount point, a sticky .Trash), once each, no link",
			got);
	}
	while (seen_count > 0)
		free((char *)seen[--seen_count < 8 ? seen_count : 0]);
}

static int wait_for(int (*done)(void), int seconds)
{
	int i;

	for (i = 0; i < seconds * 10; i++)
	{
		if (done())
			return 1;
		usleep(100000);
	}
	return done();
}

static int sizes_one(void)
{
	return count_lines(path_text(at("data/Trash/directorysizes"))) == 1;
}

static int sizes_two(void)
{
	return count_lines(path_text(at("data/Trash/directorysizes"))) == 2;
}

/* The old item gone, the new one kept */
static int aged_gone(void)
{
	return !path_exists(at("data/Trash/files/aged")) && !path_exists(at("data/Trash/info/aged.trashinfo")) &&
		   path_exists(at("data/Trash/files/fresh"));
}

/* Empty but for the file in files/ that has no .trashinfo */
static int trash_empty(void)
{
	return !entries(at("data/Trash/info")) && entries(at("data/Trash/files")) == 1 &&
		   path_exists(at("data/Trash/files/orphan.txt"));
}

static void watch(TrashPlace *place)
{
	char got[64];

	write_path(at("no-mounts"), "");
	unlink(at("data/Trash/directorysizes"));
	check_got(!trashhost_watch_start(0.0, 3600, at("no-mounts")) && wait_for(sizes_one, 10),
			  "the thread of the Trash writes directorysizes at its start",
			  path_text(at("data/Trash/directorysizes")));
	mkdir(at("src/second dir"), 0755);
	trash("src/second dir", place, NOW);
	trashhost_watch_kick();
	check_got(wait_for(sizes_two, 10), "and again after a kick", path_text(at("data/Trash/directorysizes")));
	trashhost_watch_stop();
	trashhost_watch_stop();

	// More free share than any file system has: the thread empties the trash
	check_got(!trashhost_watch_start(1.01, 3600, at("no-mounts")) && wait_for(trash_empty, 20),
			  "the thread empties the trash below the free share, a file without .trashinfo stays",
			  "info/ empty, files/orphan.txt");
	trashhost_watch_stop();
	fits(snprintf(got, sizeof(got), "%d entries", entries(at("data/Trash"))), sizeof(got));
	check_got(entries(at("data/Trash")) >= 2, "the trash directory itself stays", got);

	// The age of the Environment: the thread removes the older items
	write_path(at("src/aged"), "aged");
	write_path(at("src/fresh"), "fresh");
	trash("src/aged", place, time(NULL) - 40 * DAY);
	trash("src/fresh", place, 0);
	trashhost_watch_max_age(30 * DAY);
	check_got(!trashhost_watch_start(0.0, 3600, at("no-mounts")) && wait_for(aged_gone, 10),
			  "the thread removes the items older than the age, a new one stays",
			  "files/fresh");
	trashhost_watch_stop();
	trashhost_watch_max_age(0);
}

/* Empty Trash: every item, the orphans of files/ and info/; an item that
   cannot go keeps its .trashinfo */
static void empty(void)
{
	TrashPlace place;
	char got[128];
	int removed;

	mkdir(at("emptied"), 0700);
	mkdir(at("emptied/files"), 0700);
	mkdir(at("emptied/info"), 0700);
	place_at(&place, at("emptied"), "");
	write_path(at("src/x-file"), "x");
	mkdir(at("src/x-dir"), 0755);
	mkdir(at("src/x-dir/locked"), 0755);
	write_path(at("src/x-dir/locked/in"), "in");
	chmod(at("src/x-dir/locked"), 0500);
	trash("src/x-file", &place, NOW);
	trash("src/x-dir", &place, NOW);
	write_path(at("emptied/files/no-info"), "x");
	write_path(at("emptied/info/no-file.trashinfo"),
			   "[Trash Info]\nPath=/x/no-file\nDeletionDate=2026-12-01T10:00:00\n");
	write_path(at("emptied/directorysizes"), "1 2 x-dir\n");
	removed = trashhost_empty(place.dir);
	fits(snprintf(got,
				  sizeof(got),
				  "%d removed, %d + %d left",
				  removed,
				  entries(at("emptied/files")),
				  entries(at("emptied/info"))),
		 sizeof(got));
	check_got(removed == 3 && !entries(at("emptied/files")) && !entries(at("emptied/info")) &&
				  path_exists(at("emptied/files")) && path_exists(at("emptied/info")),
			  "Empty Trash: the items (a read-only directory too), a file without .trashinfo and a .trashinfo "
			  "without its file",
			  got);

	// files/ read-only: the item stays with its .trashinfo, an orphan
	// .trashinfo goes
	write_path(at("src/x-stuck"), "x");
	trash("src/x-stuck", &place, NOW);
	write_path(at("emptied/info/no-file.trashinfo"), "[Trash Info]\nPath=/x/no-file\n");
	chmod(at("emptied/files"), 0500);
	removed = trashhost_empty(place.dir);
	chmod(at("emptied/files"), 0700);
	fits(snprintf(got, sizeof(got), "%d removed", removed), sizeof(got));
	check_got(!removed && path_exists(at("emptied/files/x-stuck")) &&
				  path_exists(at("emptied/info/x-stuck.trashinfo")) &&
				  !path_exists(at("emptied/info/no-file.trashinfo")),
			  "an item that cannot go keeps its .trashinfo",
			  got);
}

/* data/Trash/files without entries */
static int home_files_empty(void)
{
	return !entries(at("data/Trash/files"));
}

/* The icon of the desktop: full while a trash has an entry; Empty Trash
   through the thread; the trash in the home directory made for the icon */
static void desktop_icon(void)
{
	char name[64], out[PATH_MAX], small[16];
	struct stat st;
	int err;

	check(trashhost_full(at("no-mounts")) == 1, "full: the trash in the home directory has items");
	check(!trashhost_watch_start(0.0, 3600, at("no-mounts")), "the thread starts");
	trashhost_watch_empty();
	check_got(wait_for(home_files_empty, 10) && !entries(at("data/Trash/info")),
			  "Empty Trash of the icon: the thread empties the trash, also the file without a .trashinfo",
			  "files/ and info/ empty");
	trashhost_watch_stop();
	check(trashhost_full(at("no-mounts")) == 0, "empty after Empty Trash");

	// Another file system: the trashes of each() (mounts)
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u/files", (unsigned)getuid()), sizeof(name));
	mkdir(at(name), 0700);
	check(trashhost_full(at("mounts")) == 0, "empty: a trash of another file system without items");
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u/files/item", (unsigned)getuid()), sizeof(name));
	write_path(at(name), "x");
	check(trashhost_full(at("mounts")) == 1, "full: an item in the trash of another file system");

	setenv("XDG_DATA_HOME", at("new data/deep"), 1);
	err = trashhost_home_make(out, sizeof(out));
	check_got(!err && !strcmp(out, at("new data/deep/Trash/files")) && !stat(at("new data/deep/Trash/info"), &st) &&
				  (st.st_mode & 0777) == 0700 && !stat(out, &st) && S_ISDIR(st.st_mode),
			  "the trash in the home directory, made for the icon (mode 0700)",
			  out);
	err = trashhost_home_make(small, sizeof(small));
	fits(snprintf(out, sizeof(out), "%d", err), sizeof(out));
	check_got(err == ENAMETOOLONG, "a path longer than the buffer: ENAMETOOLONG", out);
	setenv("XDG_DATA_HOME", at("data"), 1);
}

/************************** Other file systems **************************/

static int private_mounts(void)
{
	char map[64];
	unsigned uid = (unsigned)getuid(), gid = (unsigned)getgid();

	if (unshare(CLONE_NEWUSER | CLONE_NEWNS))
		return 0;
	write_path("/proc/self/setgroups", "deny");
	fits(snprintf(map, sizeof(map), "%u %u 1", uid, uid), sizeof(map));
	write_path("/proc/self/uid_map", map);
	fits(snprintf(map, sizeof(map), "%u %u 1", gid, gid), sizeof(map));
	write_path("/proc/self/gid_map", map);
	return !mount("none", "/", NULL, MS_REC | MS_PRIVATE, NULL);
}

static int tmpfs(const char *dir)
{
	mkdir(dir, 0755);
	return !mount("tmpfs", dir, "tmpfs", 0, "mode=0755");
}

static void topdirs(void)
{
	TrashPlace place;
	char expected[PATH_MAX], got[PATH_MAX * 2 + 32];
	unsigned uid = (unsigned)getuid();
	int err;

	if (!private_mounts() || !tmpfs(at("top")) || !tmpfs(at("top2")) || !tmpfs(at("rotop")))
	{
		printf("SKIP the top directories of other file systems: no user and mount namespace\n");
		return;
	}
	mkdir(at("top/sub"), 0755);
	write_path(at("top/sub/x y.txt"), "x");
	err = trashhost_find(at("top/sub/x y.txt"), &place);
	fits(snprintf(expected, sizeof(expected), "%s/top/.Trash-%u", work, uid), sizeof(expected));
	fits(snprintf(got, sizeof(got), "%d %s top %s", err, place.dir, place.top), sizeof(got));
	check_got(!err && !strcmp(place.dir, expected) && !strcmp(place.top, at("top")),
			  "another file system: $topdir/.Trash-<uid>",
			  got);
	err = trashhost_move(at("top/sub/x y.txt"), &place, NOW);
	fits(snprintf(expected, sizeof(expected), "%s/top/.Trash-%u/info/x y.txt.trashinfo", work, uid), sizeof(expected));
	check_got(!err && strstr(path_text(expected), "\nPath=sub/x%20y.txt\n"),
			  "Path relative to the top directory",
			  path_text(expected));

	mkdir(at("top/.Trash"), 0755);
	chmod(at("top/.Trash"), 01777);
	write_path(at("top/sub/y.txt"), "y");
	err = trashhost_find(at("top/sub/y.txt"), &place);
	fits(snprintf(expected, sizeof(expected), "%s/top/.Trash/%u", work, uid), sizeof(expected));
	check_got(!err && !strcmp(place.dir, expected) && !trashhost_move(at("top/sub/y.txt"), &place, NOW),
			  "a .Trash with the sticky bit: $topdir/.Trash/<uid>",
			  place.dir);
	{
		TrashPlace home_place;

		write_path(at("src/home.txt"), "h");
		write_path(at("top/sub/w.txt"), "w");
		fits(snprintf(expected, sizeof(expected), "%s/top/.Trash/%u/files/w.txt", work, uid), sizeof(expected));
		err = trashhost_find(at("src/home.txt"), &home_place);
		check_got(!err && trashhost_move(at("top/sub/w.txt"), &home_place, NOW) == EXDEV &&
					  !trashhost_trash(at("top/sub/w.txt"), &home_place, NOW) && path_exists(expected),
				  "a file of another file system: EXDEV, trashhost_trash() takes the trash of that one",
				  expected);
	}

	mkdir(at("top2/.Trash"), 0777);
	chmod(at("top2/.Trash"), 0777);
	write_path(at("top2/z.txt"), "z");
	err = trashhost_find(at("top2/z.txt"), &place);
	fits(snprintf(expected, sizeof(expected), "%s/top2/.Trash-%u", work, uid), sizeof(expected));
	check_got(!err && !strcmp(place.dir, expected), "a .Trash without the sticky bit is not used", place.dir);
	rmdir(at("top2/.Trash"));
	mkdir(at("top2/sticky"), 0755);
	chmod(at("top2/sticky"), 01777);
	rmdir(expected);
	if (symlink("sticky", at("top2/.Trash")))
		perror("symlink");
	err = trashhost_find(at("top2/z.txt"), &place);
	check_got(!err && !strcmp(place.dir, expected), "a .Trash that is a link is not used", place.dir);

	write_path(at("rotop/r.txt"), "r");
	mount("tmpfs", at("rotop"), "tmpfs", MS_REMOUNT | MS_RDONLY, "mode=0755");
	err = trashhost_find(at("rotop/r.txt"), &place);
	fits(snprintf(got, sizeof(got), "%d (%s)", err, strerror(err)), sizeof(got));
	check_got(err != 0 && path_exists(at("rotop/r.txt")), "a top directory where no trash can be made: an error", got);

	err = trashhost_find(at("top"), &place);
	fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
	check_got(err == EBUSY, "a mount point itself: EBUSY", got);
}

int main(void)
{
	TrashPlace *place = malloc(sizeof(*place));
	char command[300];
	const char *tmp = getenv("TMPDIR");
	pid_t child;
	int status;

	if (!place)
		return 1;
	fits(snprintf(work, sizeof(work), "%s/trash-host-XXXXXX", tmp && *tmp ? tmp : "/tmp"), sizeof(work));
	if (!mkdtemp(work))
	{
		perror("mkdtemp");
		return 1;
	}
	setenv("TZ", "Europe/Warsaw", 1);
	tzset();
	setenv("XDG_DATA_HOME", at("data"), 1);
	home(place);
	purge();
	expire();
	each();
	watch(place);
	empty();
	desktop_icon();

	fflush(stdout);
	if ((child = fork()) == 0)
	{
		topdirs();
		fflush(stdout);
		_exit(failed);
	}
	if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status))
		failed = 1;

	fits(snprintf(command, sizeof(command), "chmod -R u+rwx '%s' 2>/dev/null; rm -rf '%s'", work, work),
		 sizeof(command));
	if (system(command))
		printf("could not remove %s\n", work);
	free(place);
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
