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
   directory is made for it. At the start the threads only list the trashes
   that hold items, the local ones first, and leave the items until their
   first pass, a delay later or at a kick; they run at TRASH_NICE. The view
   of the Trash lists the items with a .trashinfo that tells where they
   were and a file, a directory with the size of its tree from
   directorysizes; it opens for the files/ of a trash of the user, known
   by the path alone. Restore puts an item back there (directories above it made
   again), never over a file (EEXIST, or a numbered name beside it), not
   onto another file system (EXDEV), and removes its .trashinfo. Delete in
   the view removes an item for good: its file (a directory with its tree)
   and its .trashinfo; an item that is gone is no error.
   The top directories of other file systems come from tmpfs in a user and
   mount namespace of a child process. Prints "result: PASS" when every
   check passes. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_trash_host.h"

// More than the trashes of the tests
#define MAX_LISTED 8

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

static void forget_seen(void)
{
	while (seen_count > 0)
		free((char *)seen[--seen_count < 8 ? seen_count : 0]);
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
	// network shares (SMB, NFS) and an automount point that is not mounted
	for (int share = 5; share <= 7; share++)
	{
		fits(snprintf(name, sizeof(name), "mnt%d", share), sizeof(name));
		mkdir(at(name), 0755);
		fits(snprintf(name, sizeof(name), "mnt%d/.Trash-%u", share, uid), sizeof(name));
		mkdir(at(name), 0700);
	}
	fits(snprintf(mounts,
				  sizeof(mounts),
				  "/dev/fake1 %s/mnt1 ext4 rw 0 0\n"
				  "/dev/fake2 %s/mnt\\0402 ext4 rw 0 0\n"
				  "tmpfs %s/mnt3 tmpfs rw 0 0\n"
				  "/dev/fake4 %s/mnt4 ext4 rw 0 0\n"
				  "//nas/share %s/mnt5 cifs rw 0 0\n"
				  "server:/export %s/mnt6 nfs4 rw 0 0\n"
				  "systemd-1 %s/mnt7 autofs rw 0 0\n"
				  "/dev/fake1 %s/mnt1 ext4 rw 0 0\n",
				  work,
				  work,
				  work,
				  work,
				  work,
				  work,
				  work,
				  work),
		 sizeof(mounts));
	write_path(at("mounts"), mounts);
	trashhost_each(at("mounts"), TRASH_LOCAL, collect, NULL);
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
			"the local trashes: home, then the block devices (an escaped mount point, a sticky .Trash), once each, no "
			"link",
			got);
	}
	forget_seen();
	trashhost_each(at("mounts"), TRASH_REMOTE, collect, NULL);
	fits(snprintf(
			 got, sizeof(got), "%d: %s | %s", seen_count, seen_count > 0 ? seen[0] : "", seen_count > 1 ? seen[1] : ""),
		 sizeof(got));
	{
		char smb[PATH_MAX], nfs[PATH_MAX];

		fits(snprintf(smb, sizeof(smb), "%s/mnt5/.Trash-%u", work, uid), sizeof(smb));
		fits(snprintf(nfs, sizeof(nfs), "%s/mnt6/.Trash-%u", work, uid), sizeof(nfs));
		check_got(seen_count == 2 && !strcmp(seen[0], smb) && !strcmp(seen[1], nfs),
				  "the network trashes: a share of SMB and of NFS, no automount point",
				  got);
	}
	forget_seen();
	trashhost_each(at("mounts"), TRASH_ALL, collect, NULL);
	fits(snprintf(got, sizeof(got), "%d", seen_count), sizeof(got));
	check_got(seen_count == 5, "all trashes: the local and the network ones", got);
	forget_seen();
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

/* The trash of a network share of watch() and a path in it */
static char share_dir[PATH_MAX];

static const char *share_path(const char *name)
{
	static char path[PATH_MAX + 64];

	fits(snprintf(path, sizeof(path), "%s/%s", share_dir, name), sizeof(path));
	return path;
}

static int share_aged(void)
{
	return !path_exists(share_path("files/share-old")) && !path_exists(share_path("info/share-old.trashinfo")) &&
		   path_exists(share_path("files/share-new"));
}

static int share_empty(void)
{
	return !entries(share_path("files")) && !entries(share_path("info"));
}

/* A trash of kinds holds items (the icon of the desktop) */
static int full(const char *mounts, int kinds)
{
	return trashhost_used(mounts, kinds, NULL, 0) > 0;
}

static int local_full(void)
{
	return trashhost_watch_used(TRASH_LOCAL, NULL, 0) > 0;
}

/* The threads of this process at the nice value of the Trash */
static int trash_nice_threads(void)
{
	DIR *d = opendir("/proc/self/task");
	struct dirent *entry;
	int count = 0;

	if (!d)
		return -1;
	while ((entry = readdir(d)))
	{
		int nice;

		if (entry->d_name[0] == '.')
			continue;
		errno = 0;
		nice = getpriority(PRIO_PROCESS, (id_t)atoi(entry->d_name));
		if (!errno && nice == TRASH_NICE)
			count++;
	}
	closedir(d);
	return count;
}

static int remote_full(void)
{
	return trashhost_watch_used(TRASH_REMOTE, NULL, 0) > 0;
}

static int remote_empty(void)
{
	return !trashhost_watch_used(TRASH_REMOTE, NULL, 0);
}

/* data/Trash/files without entries */
static int home_files_empty(void)
{
	return !entries(at("data/Trash/files"));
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
	check_got(!trashhost_watch_start(0.0, 3600, 0, at("no-mounts")) && wait_for(sizes_one, 10),
			  "the thread of the Trash writes directorysizes at its start",
			  path_text(at("data/Trash/directorysizes")));
	mkdir(at("src/second dir"), 0755);
	trash("src/second dir", place, NOW);
	trashhost_watch_kick();
	check_got(wait_for(sizes_two, 10), "and again after a kick", path_text(at("data/Trash/directorysizes")));
	trashhost_watch_stop();
	trashhost_watch_stop();

	// More free share than any file system has: the thread empties the trash
	check_got(!trashhost_watch_start(1.01, 3600, 0, at("no-mounts")) && wait_for(trash_empty, 20),
			  "the thread empties the trash below the free share, a file without .trashinfo stays",
			  "info/ empty, files/orphan.txt");
	trashhost_watch_stop();
	fits(snprintf(got, sizeof(got), "%d entries", entries(at("data/Trash"))), sizeof(got));
	check_got(entries(at("data/Trash")) >= 2, "the trash directory itself stays", got);

	// The trash of a network share (mounts): an item older than the age
	// goes, a new one stays; Empty Trash empties it, and so does a free
	// share below the one the thread keeps
	{
		TrashPlace share;

		fits(snprintf(share_dir, sizeof(share_dir), "%s/mnt5/.Trash-%u", work, (unsigned)getuid()), sizeof(share_dir));
		place_at(&share, share_dir, at("mnt5"));
		mkdir(share_path("files"), 0700);
		mkdir(share_path("info"), 0700);
		write_path(at("mnt5/share-old"), "old");
		write_path(at("mnt5/share-new"), "new");
		trash("mnt5/share-old", &share, time(NULL) - 40 * DAY);
		trash("mnt5/share-new", &share, 0);
		trashhost_watch_max_age(30 * DAY);
		check_got(!trashhost_watch_start(0.0, 3600, 0, at("mounts")) && wait_for(share_aged, 10),
				  "a network share: the item older than the age goes, a new one stays",
				  "files/share-new");
		check(wait_for(remote_full, 10), "the thread tells that a trash of a network share holds items");
		{
			TrashUsed used[1];
			char want[PATH_MAX + 8];
			int count;

			used[0].files[0] = 0;
			count = trashhost_watch_used(TRASH_REMOTE, used, 1);
			fits(snprintf(want, sizeof(want), "%s/files", share_dir), sizeof(want));
			check_got(
				count == 1 && !strcmp(used[0].files, want) && !strcmp(used[0].top, at("mnt5")) && used[0].items == 1,
				"and lists it for DOpus: its files/, its top directory and its items",
				used[0].files);
		}
		trashhost_watch_empty();
		check(wait_for(share_empty, 10) && wait_for(remote_empty, 10),
			  "Empty Trash empties the trash of a network share, the thread tells it");
		write_path(at("mnt5/share-late"), "late");
		trash("mnt5/share-late", &share, 0);
		trashhost_watch_kick();
		check(wait_for(remote_full, 10), "after a kick the thread sees a new item there");
		trashhost_watch_stop();
		check(remote_empty(), "no trash of a network share holds items while the thread does not run");
		check_got(!trashhost_watch_start(1.01, 3600, 0, at("mounts")) && wait_for(share_empty, 10),
				  "more free share than any file system has: the thread empties the trash of a network share",
				  "files/ and info/ empty");
		trashhost_watch_stop();
		trashhost_empty(share_dir);
		trashhost_watch_max_age(0);
	}

	// A network share that does not answer: a FIFO for a .trashinfo, whose
	// reading waits for a writer. The local trash still empties, and the
	// stop waits for the thread of the shares TRASH_STOP_WAIT seconds.
	{
		char fifo[PATH_MAX + 64], took[32];
		struct timespec from, to;
		int fd;

		strcpy(fifo, share_path("info/stuck.trashinfo"));
		check(!mkfifo(fifo, 0600), "a FIFO stands for a share that does not answer");
		write_path(at("src/stuck-local"), "x");
		trash("src/stuck-local", place, 0);
		trashhost_watch_max_age(30 * DAY);
		check(!trashhost_watch_start(0.0, 3600, 0, at("mounts")), "the threads start");
		trashhost_watch_empty();
		check(wait_for(home_files_empty, 10), "a share that does not answer does not hold the local trash");
		alarm(TRASH_STOP_WAIT + 30);  // no stop at all: the test ends without its result
		clock_gettime(CLOCK_MONOTONIC, &from);
		trashhost_watch_stop();
		clock_gettime(CLOCK_MONOTONIC, &to);
		alarm(0);
		fits(snprintf(took, sizeof(took), "%ld s", (long)(to.tv_sec - from.tv_sec)), sizeof(took));
		check_got(to.tv_sec - from.tv_sec <= TRASH_STOP_WAIT + 1,
				  "the stop waits for a thread held by a share TRASH_STOP_WAIT seconds",
				  took);
		// The share answers: the thread left behind ends by itself
		if ((fd = open(fifo, O_WRONLY | O_NONBLOCK)) >= 0)
			close(fd);
		unlink(fifo);
		trashhost_watch_max_age(0);
	}

	// The age of the Environment: the thread removes the older items
	write_path(at("src/aged"), "aged");
	write_path(at("src/fresh"), "fresh");
	trash("src/aged", place, time(NULL) - 40 * DAY);
	trash("src/fresh", place, 0);
	trashhost_watch_max_age(30 * DAY);
	check_got(!trashhost_watch_start(0.0, 3600, 0, at("no-mounts")) && wait_for(aged_gone, 10),
			  "the thread removes the items older than the age, a new one stays",
			  "files/fresh");
	trashhost_watch_stop();

	// The start of DOpus: the threads only look which trashes hold items
	// (the local ones first); the items wait for the first pass an hour
	// later, or for a kick. They run below the tasks of DOpus.
	{
		TrashUsed used[MAX_LISTED];
		char got[PATH_MAX * 2], share_files[PATH_MAX + 8];
		int count, i, home_at = -1, share_at = -1, nice;

		write_path(at("src/aged"), "aged");
		trash("src/aged", place, time(NULL) - 40 * DAY);
		write_path(at("mnt5/share-start"), "s");
		{
			TrashPlace share;

			place_at(&share, share_dir, at("mnt5"));
			trash("mnt5/share-start", &share, 0);
		}
		check(!trashhost_watch_start(0.0, 3600, 3600, at("mounts")),
			  "the threads start, their first pass an hour later");
		check(wait_for(local_full, 10) && wait_for(remote_full, 10) && path_exists(at("data/Trash/files/aged")),
			  "at the start the threads tell which trashes hold items, but leave the items");
		count = trashhost_watch_used(TRASH_ALL, used, MAX_LISTED);
		fits(snprintf(share_files, sizeof(share_files), "%s/files", share_dir), sizeof(share_files));
		for (i = 0; i < count && i < MAX_LISTED; i++)
		{
			if (!strcmp(used[i].files, at("data/Trash/files")) && home_at < 0)
				home_at = i;
			if (!strcmp(used[i].files, share_files) && share_at < 0)
				share_at = i;
		}
		fits(snprintf(got, sizeof(got), "%d trashes, home at %d, share at %d", count, home_at, share_at), sizeof(got));
		check_got(home_at == 0 && share_at > home_at && count <= MAX_LISTED,
				  "the list of both threads: the local trashes first, then those of network shares",
				  got);
		used[0].files[0] = used[1].files[0] = 0;
		check_got(trashhost_watch_used(TRASH_ALL, used, 1) == count && !strcmp(used[0].files, at("data/Trash/files")) &&
					  !used[1].files[0],
				  "a shorter list: the count of all, the first max of them",
				  used[1].files);
		nice = trash_nice_threads();
		fits(snprintf(got, sizeof(got), "%d", nice), sizeof(got));
		check_got(nice == 2, "both threads run at TRASH_NICE", got);
		trashhost_watch_kick();
		check(wait_for(aged_gone, 10), "a kick: the first pass at once, the old item goes");
		trashhost_watch_stop();
		trashhost_empty(share_dir);
	}

	// The first pass after the delay brings directorysizes up to date
	mkdir(at("src/later dir"), 0755);
	trash("src/later dir", place, NOW);
	unlink(at("data/Trash/directorysizes"));
	check_got(!trashhost_watch_start(0.0, 3600, 1, at("no-mounts")) && wait_for(sizes_one, 10),
			  "the first pass, a second after the start, writes directorysizes",
			  path_text(at("data/Trash/directorysizes")));
	trashhost_watch_stop();
	trashhost_watch_max_age(0);
}

/* The count of the changes of the trashes, for which the Trash views read
   them again: from changes_from */
static unsigned changes_from;

static int changes_counted(void)
{
	return trashhost_watch_changes() != changes_from;
}

/* A pass after a kick counts once it is done, also when the trashes hold
   the same items as before (Restore, then Delete again); a look that finds
   another number of items counts (another program); a look at the same
   trashes counts nothing */
static void changes(TrashPlace *place)
{
	char fifo[PATH_MAX + 64], where[PATH_MAX];
	int fd;

	write_path(at("no-mounts"), "");
	write_path(at("src/kept"), "kept");
	trash("src/kept", place, 0);
	changes_from = trashhost_watch_changes();
	check(!trashhost_watch_start(0.0, 3600, 0, at("no-mounts")) && wait_for(changes_counted, 10),
		  "the first pass of the threads counts a change");
	usleep(500000);
	check(!trashhost_restore(place->dir, "kept", 0, where, sizeof(where)) && !trash("src/kept", place, 0),
		  "an item restored and deleted again: the same items");
	changes_from = trashhost_watch_changes();
	trashhost_watch_kick();
	check(wait_for(changes_counted, 10), "the pass after the kick counts a change");
	trashhost_watch_stop();

	// A look every second
	check(!trashhost_watch_start(0.0, 1, 0, at("no-mounts")), "the threads start, a look every second");
	sleep(1);
	changes_from = trashhost_watch_changes();
	sleep(2);
	check(!changes_counted(), "looks at the same trashes count no change");
	write_path(at("src/other"), "other");
	trash("src/other", place, 0);
	check(wait_for(changes_counted, 5), "an item another program moved in counts at the next look");
	trashhost_watch_stop();

	// A pass that waits for a .trashinfo (a FIFO; the age makes the pass
	// read each one) counts once it is done, not at the kick
	fits(snprintf(fifo, sizeof(fifo), "%s", at("data/Trash/info/held.trashinfo")), sizeof(fifo));
	check(!mkfifo(fifo, 0600), "a FIFO holds the pass of the local trash");
	trashhost_watch_max_age(30 * DAY);
	check(!trashhost_watch_start(0.0, 3600, 3600, at("no-mounts")),
		  "the threads start, their first pass an hour later");
	sleep(1);
	trashhost_watch_kick();
	sleep(1);
	changes_from = trashhost_watch_changes();
	sleep(1);
	check(!changes_counted(), "a pass held by a .trashinfo counts nothing yet");
	if ((fd = open(fifo, O_WRONLY | O_NONBLOCK)) >= 0)
		close(fd);
	check(wait_for(changes_counted, 10), "and counts the change once it is done");
	trashhost_watch_stop();
	unlink(fifo);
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

/* count files into data/Trash/files/<name>, a directory with a .trashinfo */
static void hand_tree(const char *name, int count)
{
	char path[PATH_MAX];
	int i;

	fits(snprintf(path, sizeof(path), "data/Trash/files/%s", name), sizeof(path));
	mkdir(at(path), 0700);
	for (i = 0; i < count; i++)
	{
		fits(snprintf(path, sizeof(path), "data/Trash/files/%s/%d", name, i), sizeof(path));
		write_path(at(path), "");
	}
	fits(snprintf(path, sizeof(path), "data/Trash/info/%s.trashinfo", name), sizeof(path));
	write_path(at(path), "[Trash Info]\nPath=/planted/tree\nDeletionDate=2026-12-01T10:00:00\n");
}

static int no_progress(void)
{
	return trashhost_empty_progress() == -1;
}

/* How far Empty Trash is: in entries, so that a directory counts with what
   is in it; of the thread, from the call on */
static void progress(void)
{
	char first[PATH_MAX], got[80];
	int start, half, end, last, now, back = 0, steps = 0;

	// A directory with 3 files and a file; then a file
	check(no_progress(), "no progress while nothing empties a trash");
	fits(snprintf(first, sizeof(first), "%s", at("emptied")), sizeof(first));
	chmod(at("emptied/files"), 0700);
	trashhost_empty(first);
	mkdir(at("emptied/files/tree"), 0700);
	write_path(at("emptied/files/tree/a"), "a");
	write_path(at("emptied/files/tree/b"), "b");
	write_path(at("emptied/files/tree/c"), "c");
	trashhost_empty(at("data/Trash"));
	hand_tree("few", 11);
	trashhost_empty_begin();
	trashhost_empty_count(first);
	trashhost_empty_count(at("data/Trash"));
	start = trashhost_empty_progress();
	trashhost_empty(first);
	half = trashhost_empty_progress();
	trashhost_empty(at("data/Trash"));
	end = trashhost_empty_progress();
	trashhost_empty_end();
	fits(snprintf(got, sizeof(got), "%d, %d, %d", start, half, end), sizeof(got));
	check_got(start == 0 && half == 250 && end == 1000 && no_progress(),
			  "the progress of Empty Trash counts what is in the directories too",
			  got);

	// The thread: from the call to its end, never back
	hand_tree("many", 20000);
	check(!trashhost_watch_start(0.0, 3600, 0, at("no-mounts")) && wait_for(local_full, 10), "the thread starts");
	check(no_progress(), "its other passes have no progress");
	trashhost_watch_empty();
	for (last = 0; (now = trashhost_empty_progress()) >= 0; last = now)
	{
		back |= now < last;
		steps += now > last;
		usleep(200);
	}
	fits(snprintf(got, sizeof(got), "%d steps to %d", steps, last), sizeof(got));
	check_got(steps > 2 && !back && home_files_empty(),
			  "the progress of the thread grows and ends when the trash is empty",
			  got);
	trashhost_watch_empty();
	check(wait_for(no_progress, 10), "a trash without items ends without a progress");
	trashhost_watch_stop();
}

/* The icon of the desktop: full while a trash has an entry; Empty Trash
   through the thread; the trash in the home directory made for the icon */
static void desktop_icon(void)
{
	char name[64], out[PATH_MAX], small[16];
	struct stat st;
	int err;

	check(full(at("no-mounts"), TRASH_ALL) == 1, "full: the trash in the home directory has items");
	check(!trashhost_watch_start(0.0, 3600, 0, at("no-mounts")), "the thread starts");
	trashhost_watch_empty();
	check_got(wait_for(home_files_empty, 10) && !entries(at("data/Trash/info")),
			  "Empty Trash of the icon: the thread empties the trash, also the file without a .trashinfo",
			  "files/ and info/ empty");
	trashhost_watch_stop();
	check(full(at("no-mounts"), TRASH_ALL) == 0, "empty after Empty Trash");

	// Another file system: the trashes of each() (mounts)
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u/files", (unsigned)getuid()), sizeof(name));
	mkdir(at(name), 0700);
	check(full(at("mounts"), TRASH_ALL) == 0, "empty: a trash of another file system without items");
	fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u/files/item", (unsigned)getuid()), sizeof(name));
	write_path(at(name), "x");
	check(full(at("mounts"), TRASH_ALL) == 1, "full: an item in the trash of another file system");

	// The trashes that hold items, for the list of the icon: the home
	// directory first, then the mounts in their order, with their top
	// directories and the number of items
	{
		TrashUsed used[2];
		char want[PATH_MAX], top2[PATH_MAX], got[PATH_MAX * 2];
		int count;

		write_path(at("data/Trash/files/a"), "a");
		write_path(at("data/Trash/files/b"), "b");
		fits(snprintf(name, sizeof(name), "mnt 2/.Trash/%u/files", (unsigned)getuid()), sizeof(name));
		mkdir(at(name), 0700);
		fits(snprintf(name, sizeof(name), "mnt 2/.Trash/%u/files/x", (unsigned)getuid()), sizeof(name));
		write_path(at(name), "x");
		count = trashhost_used(at("mounts"), TRASH_ALL, used, 2);
		fits(snprintf(want, sizeof(want), "%s/mnt1/.Trash-%u/files", work, (unsigned)getuid()), sizeof(want));
		fits(snprintf(got,
					  sizeof(got),
					  "%d: %s (%s) %ld, %s (%s) %ld",
					  count,
					  used[0].files,
					  used[0].top,
					  used[0].items,
					  used[1].files,
					  used[1].top,
					  used[1].items),
			 sizeof(got));
		check_got(count == 3 && !strcmp(used[0].files, at("data/Trash/files")) && !used[0].top[0] &&
					  used[0].items == 2 && !strcmp(used[1].files, want) && !strcmp(used[1].top, at("mnt1")) &&
					  used[1].items == 1,
				  "the trashes with items: home first, then the mounts, with their tops and items",
				  got);
		strcpy(top2, at("mnt 2"));
		{
			TrashUsed all[3];

			count = trashhost_used(at("mounts"), TRASH_ALL, all, 3);
			check_got(count == 3 && !strcmp(all[2].top, top2) && all[2].items == 1,
					  "the top of a trash $topdir/.Trash/<uid>",
					  all[2].top);
		}
		check(trashhost_used(at("mounts"), TRASH_ALL, NULL, 0) == 3,
			  "the number of trashes with items, without a list");
		unlink(at("data/Trash/files/a"));
		unlink(at("data/Trash/files/b"));
		unlink(at(name));
		check(trashhost_used(at("mounts"), TRASH_ALL, NULL, 0) == 1, "a trash without items is not in the list");

		// an item only in the trash of a network share
		fits(snprintf(name, sizeof(name), "mnt1/.Trash-%u/files/item", (unsigned)getuid()), sizeof(name));
		unlink(at(name));
		fits(snprintf(name, sizeof(name), "mnt5/.Trash-%u/files/remote", (unsigned)getuid()), sizeof(name));
		write_path(at(name), "r");
		check(full(at("mounts"), TRASH_ALL) == 1 && trashhost_used(at("mounts"), TRASH_ALL, NULL, 0) == 1,
			  "full, and in the list: an item in the trash of a network share");
		check(!full(at("mounts"), TRASH_LOCAL) && !trashhost_used(at("mounts"), TRASH_LOCAL, NULL, 0) &&
				  full(at("mounts"), TRASH_REMOTE),
			  "only of the kinds asked for: the trash of a network share is no local one");
		unlink(at(name));
	}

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

/************************** The view of the Trash **************************/

typedef struct
{
	char names[4][64], paths[4][PATH_MAX];
	long long deleted[4], size[4];
	unsigned int mode[4];
	int count;
} SeenItems;

static void collect_item(const TrashEntry *item, void *data)
{
	SeenItems *seen = data;

	if (seen->count < 4)
	{
		snprintf(seen->names[seen->count], sizeof(seen->names[0]), "%s", item->name);
		snprintf(seen->paths[seen->count], sizeof(seen->paths[0]), "%s", item->path);
		seen->deleted[seen->count] = item->deleted;
		seen->size[seen->count] = item->size;
		seen->mode[seen->count] = item->mode;
	}
	seen->count++;
}

/* The index of name in seen, -1 */
static int seen_at(const SeenItems *seen, const char *name)
{
	int i;

	for (i = 0; i < seen->count && i < 4; i++)
		if (!strcmp(seen->names[i], name))
			return i;
	return -1;
}

/* A .trashinfo of the trash in the home directory with text, and a file for it */
static void hand_item(const char *name, const char *text, int file)
{
	char path[128];

	fits(snprintf(path, sizeof(path), "data/Trash/info/%s.trashinfo", name), sizeof(path));
	write_path(at(path), text);
	fits(snprintf(path, sizeof(path), "data/Trash/files/%s", name), sizeof(path));
	if (file)
		write_path(at(path), "h");
}

/* The size of directory item "dir" of the trash in the home directory */
static long long dir_item_size(void)
{
	SeenItems seen = {0};
	int dir;

	trashhost_items(at("data/Trash"), collect_item, &seen);
	dir = seen_at(&seen, "dir");
	return dir >= 0 ? seen.size[dir] : -2;
}

/* The size of a directory item from directorysizes, while its .trashinfo
   is as it was then */
static void dir_sizes(void)
{
	struct timeval times[2] = {{NOW - 60, 0}, {NOW - 60, 0}};
	unsigned long long listed = 0;
	const char *text;
	char got[64];
	long long size;

	trashhost_update_sizes(at("data/Trash"));
	text = path_text(at("data/Trash/directorysizes"));
	size = dir_item_size();
	fits(snprintf(got, sizeof(got), "%lld", size), sizeof(got));
	check_got(sscanf(text, "%llu", &listed) == 1 && size > 0 && (unsigned long long)size == listed,
			  "a directory item: the size of its tree from directorysizes",
			  got);
	check(!utimes(at("data/Trash/info/dir.trashinfo"), times) && dir_item_size() == -1,
		  "a line of directorysizes from before its .trashinfo changed does not count: -1");
	trashhost_update_sizes(at("data/Trash"));
}

/* trashhost_is_files(): the files/ of a trash of the user, by the text */
static void is_files(void)
{
	char path[PATH_MAX + 32];
	unsigned uid = (unsigned)getuid();

	check(trashhost_is_files(at("data/Trash/files")), "the files/ of the trash in the home directory");
	fits(snprintf(path, sizeof(path), "%s//", at("data/Trash/files")), sizeof(path));
	check(trashhost_is_files(path), "the same with slashes at its end");
	check(!trashhost_is_files(at("data/Trash")) && !trashhost_is_files(at("data/Trash/files/x")) &&
			  !trashhost_is_files(at("data/Trash/info")),
		  "not the trash itself, a directory in files/ or info/");
	fits(snprintf(path, sizeof(path), "/mnt/disk/.Trash-%u/files", uid), sizeof(path));
	check(trashhost_is_files(path), "$topdir/.Trash-$uid/files");
	fits(snprintf(path, sizeof(path), "/mnt/disk/.Trash/%u/files/", uid), sizeof(path));
	check(trashhost_is_files(path), "$topdir/.Trash/$uid/files/");
	fits(snprintf(path, sizeof(path), "/.Trash-%u/files", uid), sizeof(path));
	check(trashhost_is_files(path), "the trash of the root directory");
	fits(snprintf(path, sizeof(path), "/mnt/disk/.Trash-%u/files", uid + 1), sizeof(path));
	check(!trashhost_is_files(path), "not the trash of another user");
	fits(snprintf(path, sizeof(path), "/mnt/disk/x.Trash-%u/files", uid), sizeof(path));
	check(!trashhost_is_files(path), "not a name that only ends like a trash");
	fits(snprintf(path, sizeof(path), "mnt/disk/.Trash-%u/files", uid), sizeof(path));
	check(!trashhost_is_files(path), "not a relative path");
}

/* The items of a trash for the view of the Trash, and putting them back */
// Delete in the view of the Trash: items for good
static void items_remove(TrashPlace *place)
{
	char got[64], *name = malloc(PATH_MAX + 2);
	int err;

	mkdir(at("src/rm"), 0755);
	mkdir(at("src/rm/tree"), 0755);
	mkdir(at("src/rm/tree/deep"), 0755);
	write_path(at("src/rm/tree/deep/file"), "deep");
	trash("src/rm/tree", place, NOW);
	chmod(at("data/Trash/files/tree/deep"), 0555);
	err = trashhost_remove(at("data/Trash"), "tree");
	fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
	check_got(!err && !path_exists(at("data/Trash/files/tree")) && !path_exists(at("data/Trash/info/tree.trashinfo")),
			  "remove: a directory with its tree (a read-only directory in it too) and its .trashinfo",
			  got);
	err = trashhost_remove(at("data/Trash"), "no-path");
	check(!err && !path_exists(at("data/Trash/files/no-path")) && !path_exists(at("data/Trash/info/no-path.trashinfo")),
		  "remove: a file and its .trashinfo");
	err = trashhost_remove(at("data/Trash"), "no-info");
	check(!err && !path_exists(at("data/Trash/files/no-info")), "remove: a file without a .trashinfo");
	err = trashhost_remove(at("data/Trash"), "gone");
	fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
	check_got(!err, "remove: an item that is gone is no error", got);
	if (name)
	{
		memset(name, 'n', PATH_MAX);
		name[PATH_MAX] = 0;
		err = trashhost_remove(at("data/Trash"), name);
		fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
		check_got(err == ENAMETOOLONG, "remove: a path too long is ENAMETOOLONG, never a shorter path", got);
	}
	free(name);
}

static void items_restore(TrashPlace *place)
{
	SeenItems seen = {0};
	char where[PATH_MAX], got[PATH_MAX * 2], text[PATH_MAX + 64];
	int count, file, dir, err;

	trashhost_empty(at("data/Trash"));
	mkdir(at("src/res"), 0755);
	mkdir(at("src/res/dir"), 0755);
	write_path(at("src/res/one ł.txt"), "one");
	write_path(at("src/res/dir/inside"), "in");
	trash("src/res/one ł.txt", place, NOW);
	trash("src/res/dir", place, NOW);
	write_path(at("data/Trash/files/no-info"), "orphan");
	hand_item("no-file", "[Trash Info]\nPath=/tmp/no-file\nDeletionDate=2026-12-17T12:00:00\n", 0);
	hand_item("no-path", "[Trash Info]\nDeletionDate=2026-12-17T12:00:00\n", 1);
	hand_item("bad-escape", "[Trash Info]\nPath=/tmp/a%G1\nDeletionDate=2026-12-17T12:00:00\n", 1);
	hand_item("nul", "[Trash Info]\nPath=/tmp/a%00b\nDeletionDate=2026-12-17T12:00:00\n", 1);
	hand_item("relative", "[Trash Info]\nPath=tmp/relative\nDeletionDate=2026-12-17T12:00:00\n", 1);
	hand_item("no-date", "[Trash Info]\nPath=/tmp/no%2Ddate\n", 1);

	count = trashhost_items(at("data/Trash"), collect_item, &seen);
	file = seen_at(&seen, "one ł.txt");
	dir = seen_at(&seen, "dir");
	fits(snprintf(got, sizeof(got), "%d: %s, %s, %s", count, seen.names[0], seen.names[1], seen.names[2]), sizeof(got));
	check_got(count == 3 && seen.count == 3 && file >= 0 && dir >= 0 && seen_at(&seen, "no-date") >= 0,
			  "the items: a .trashinfo with a Path and a file in files/; none without a file, a .trashinfo, a "
			  "Path, with a wrong escape, %00, or a relative Path in the trash of the home directory",
			  got);
	check_got(file >= 0 && !strcmp(seen.paths[file], at("src/res/one ł.txt")) && seen.deleted[file] == NOW &&
				  S_ISREG(seen.mode[file]) && seen.size[file] == 3,
			  "an item: where it was (decoded), when it was deleted, its kind and size",
			  file >= 0 ? seen.paths[file] : "-");
	check(dir >= 0 && S_ISDIR(seen.mode[dir]) && seen.size[dir] == -1,
		  "a directory in the trash is a directory item, its size -1 without directorysizes");
	check(seen.deleted[seen_at(&seen, "no-date")] == -1, "an item without a DeletionDate: -1");
	dir_sizes();

	err = trashhost_restore(at("data/Trash"), "one ł.txt", 0, where, sizeof(where));
	check_got(!err && !strcmp(where, at("src/res/one ł.txt")) && !strcmp(path_text(at("src/res/one ł.txt")), "one") &&
				  !path_exists(at("data/Trash/files/one ł.txt")) &&
				  !path_exists(at("data/Trash/info/one ł.txt.trashinfo")),
			  "restore: the file back where it was, out of files/, its .trashinfo gone",
			  where);

	trash("src/res/one ł.txt", place, NOW);
	write_path(at("src/res/one ł.txt"), "new");
	err = trashhost_restore(at("data/Trash"), "one ł.txt", 0, where, sizeof(where));
	fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
	check_got(err == EEXIST && !strcmp(path_text(at("src/res/one ł.txt")), "new") &&
				  path_exists(at("data/Trash/files/one ł.txt")) &&
				  path_exists(at("data/Trash/info/one ł.txt.trashinfo")),
			  "the place is taken: EEXIST, the file there stays, the item and its .trashinfo too",
			  got);
	err = trashhost_restore(at("data/Trash"), "one ł.txt", TRASH_RESTORE_NUMBER, where, sizeof(where));
	check_got(!err && !strcmp(where, at("src/res/one ł.2.txt")) && !strcmp(path_text(where), "one") &&
				  !strcmp(path_text(at("src/res/one ł.txt")), "new") &&
				  !path_exists(at("data/Trash/info/one ł.txt.trashinfo")),
			  "TRASH_RESTORE_NUMBER: beside it under a numbered name",
			  where);

	fits(snprintf(text, sizeof(text), "rm -rf '%s'", at("src/res")), sizeof(text));
	check(!system(text) && !path_exists(at("src/res")), "the directory the items came from is gone");
	err = trashhost_restore(at("data/Trash"), "dir", 0, where, sizeof(where));
	check_got(!err && !strcmp(path_text(at("src/res/dir/inside")), "in"),
			  "restore into a directory that is gone: it is made again, the directory goes back whole",
			  where);

	err = trashhost_restore(at("data/Trash"), "no-path", 0, where, sizeof(where));
	fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
	check_got(err == EINVAL && path_exists(at("data/Trash/files/no-path")),
			  "a .trashinfo without a Path: EINVAL, the item stays",
			  got);
	items_remove(place);
	trashhost_empty(at("data/Trash"));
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
	{
		char where[PATH_MAX];

		err = trashhost_restore(place.dir, "x y.txt", 0, where, sizeof(where));
		check_got(!err && !strcmp(where, at("top/sub/x y.txt")) && path_exists(where),
				  "restore from the trash of another file system: back under its top directory",
				  where);
		// An item of the trash in the home directory from another file
		// system (another program copied it): no copy
		write_path(at("data/Trash/files/far.txt"), "far");
		fits(snprintf(
				 where, sizeof(where), "[Trash Info]\nPath=%s/top/far.txt\nDeletionDate=2026-12-17T12:00:00\n", work),
			 sizeof(where));
		write_path(at("data/Trash/info/far.txt.trashinfo"), where);
		err = trashhost_restore(at("data/Trash"), "far.txt", 0, where, sizeof(where));
		fits(snprintf(got, sizeof(got), "%d", err), sizeof(got));
		check_got(err == EXDEV && path_exists(at("data/Trash/files/far.txt")) && !path_exists(at("top/far.txt")),
				  "restore to another file system: EXDEV, the item stays",
				  got);
		trashhost_empty(at("data/Trash"));
	}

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
	changes(place);
	empty();
	desktop_icon();
	progress();
	is_files();
	items_restore(place);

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
