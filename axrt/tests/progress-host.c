/* progress-host: checks the progress window of Copy on Linux, two host
   modules. Library/linux_dialog_rate.c gives the line of the window: the
   bytes done (of the total, when DOpus counted it), the speed of the last
   3 s, the average without the time paused and the time left at the
   average; "paused" while paused; nothing before any bytes and without a
   total; fewer bytes than before start the count again.
   Program/linux_size_host.c counts the bytes before Copy starts: regular
   files below a path, symbolic links as links; a path it cannot read, or
   more entries than the limit, leave the size unknown. It also gives the
   lister the size and the time of a file that is being written. Prints
   "result: PASS" when every check passes. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_dialog_rate.h"
#include "linux_size_host.h"

#define SECOND G_USEC_PER_SEC
#define MB 1000000ULL

/* The line at now, "" for none; GLib puts a no-break space before a unit,
   compared as a space */
static void line_is(const struct ProgressRate *rate, gint64 now, guint64 total, const char *want, const char *what)
{
	char *text = progress_rate_text(rate, now, total), *space;

	while (text && (space = strstr(text, "\xC2\xA0")))
		memmove(space, space + 1, strlen(space)), *space = ' ';
	check_got(!strcmp(text ? text : "", want), what, text ? text : "none");
	g_free(text);
}

static void rate(void)
{
	struct ProgressRate r = {0};

	line_is(&r, SECOND, 0, "", "no line before any bytes and without a total");
	line_is(&r, SECOND, 10 * MB, "0 bytes of 10.0 MB", "a total alone shows before the first bytes");

	// 1 MB a second from t = 10 s
	progress_rate_add(&r, 10 * SECOND, 0);
	progress_rate_add(&r, 11 * SECOND, 1 * MB);
	progress_rate_add(&r, 12 * SECOND, 2 * MB);
	line_is(&r,
			12 * SECOND,
			10 * MB,
			"2.0 MB of 10.0 MB, 1.0 MB/s (average 1.0 MB/s), 9 s left",
			"bytes, the speed, the average and the time left");
	line_is(&r, 12 * SECOND, 0, "2.0 MB, 1.0 MB/s (average 1.0 MB/s)", "without a total no time left");

	// The current speed covers the last 3 s, the average all of it
	progress_rate_add(&r, 13 * SECOND, 6 * MB);
	line_is(&r,
			13 * SECOND,
			10 * MB,
			"6.0 MB of 10.0 MB, 2.0 MB/s (average 2.0 MB/s), 3 s left",
			"the current speed covers the last 3 s");
	progress_rate_add(&r, 15 * SECOND, 6 * MB);
	line_is(&r,
			15 * SECOND,
			10 * MB,
			"6.0 MB of 10.0 MB, 1.3 MB/s (average 1.2 MB/s), 4 s left",
			"a pause in the data slows both");

	// Paused for 10 s: the average leaves that time out
	progress_rate_pause(&r, 15 * SECOND, TRUE);
	line_is(&r, 20 * SECOND, 10 * MB, "6.0 MB of 10.0 MB, paused", "paused");
	progress_rate_pause(&r, 25 * SECOND, FALSE);
	progress_rate_add(&r, 25 * SECOND, 6 * MB);
	line_is(&r,
			25 * SECOND,
			10 * MB,
			"6.0 MB of 10.0 MB, average 1.2 MB/s, 4 s left",
			"after Resume no current speed yet, the average without the pause");
	progress_rate_add(&r, 26 * SECOND, 7 * MB);
	line_is(&r,
			26 * SECOND,
			10 * MB,
			"7.0 MB of 10.0 MB, 1.0 MB/s (average 1.2 MB/s), 3 s left",
			"the current speed again after Resume");
	line_is(&r,
			40 * SECOND,
			10 * MB,
			"7.0 MB of 10.0 MB, 0 bytes/s (average 350.0 kB/s), 9 s left",
			"no data for a while: no speed");

	// Minutes and hours left
	line_is(
		&r, 26 * SECOND, 1000 * MB, "7.0 MB of 1.0 GB, 1.0 MB/s (average 1.2 MB/s), 14 min 12 s left", "minutes left");
	line_is(
		&r, 26 * SECOND, 10000 * MB, "7.0 MB of 10.0 GB, 1.0 MB/s (average 1.2 MB/s), 2 h 22 min left", "hours left");

	// Another operation in the same window
	progress_rate_add(&r, 50 * SECOND, 1 * MB);
	line_is(&r, 50 * SECOND, 0, "1.0 MB", "fewer bytes start the count again");
}

static void size(void)
{
	unsigned long long total = 5;
	unsigned long left = 100;
	char tree[PATH_MAX], file[PATH_MAX];

	snprintf(tree, sizeof(tree), "%s", at("tree"));
	check(!mkdir(tree, 0700) && !mkdir(at("tree/sub"), 0700) && !mkdir(at("tree/empty"), 0700), "the tree");
	write_file("tree/a", "0123456789");
	write_file("tree/sub/b", "01234");
	snprintf(file, sizeof(file), "%s", at("tree/a"));
	check(!symlink(file, at("tree/link")), "a link to a file");
	check(!symlink(at("tree"), at("tree/sub/loop")), "a link to the tree");

	check(sizehost_add(tree, &total, &left) == 1, "a local tree has a size");
	check_got(total == 20, "the files of the tree add up, links not followed", total == 20 ? "20" : "other");
	check(left == 100 - 7, "each entry counts against the limit");

	left = 3;
	total = 0;
	check(sizehost_add(tree, &total, &left) == 0, "more entries than the limit: unknown");
	check(total == 0, "an unknown size adds nothing");

	left = 100;
	check(sizehost_add(file, &total, &left) == 1 && total == 10, "a single file");
	check(sizehost_add(at("missing"), &total, &left) == 0 && total == 10, "a missing path: unknown");

	check(!chmod(at("tree/sub"), 0), "a directory without access");
	left = 100;
	total = 0;
	check(geteuid() == 0 || sizehost_add(tree, &total, &left) == 0, "a directory it cannot read: unknown");
	chmod(at("tree/sub"), 0700);
}

/* What the lister shows of a file while a program writes it */
static void file(void)
{
	unsigned long long size = 0;
	long long modified = 0;
	struct timespec times[2] = {{1700000000, 0}, {1700000001, 500000000}};

	write_file("written", "0123456789");
	check(!utimensat(AT_FDCWD, at("written"), times, 0), "the time of a file");
	check(sizehost_file(at("written"), &size, &modified) == 1 && size == 10 && modified == 1700000001,
		  "the size and the time of a file");
	check(!truncate(at("written"), 5000000000LL) && sizehost_file(at("written"), &size, &modified) == 1 &&
			  size == 5000000000ULL,
		  "a size beyond 32 bits");
	check(!symlink("written", at("written-link")) && !sizehost_file(at("written-link"), &size, &modified),
		  "a link is no regular file");
	check(!mkdir(at("written-dir"), 0700) && !sizehost_file(at("written-dir"), &size, &modified),
		  "neither is a directory");
	check(!sizehost_file(at("nothing"), &size, &modified) && size == 5000000000ULL, "a missing file changes nothing");
}

int main(void)
{
	const char *tmp = getenv("TMPDIR");
	char command[PATH_MAX + 16];

	fits(snprintf(work, sizeof(work), "%s/progress-host-XXXXXX", tmp && *tmp ? tmp : "/tmp"), sizeof(work));
	if (!mkdtemp(work))
	{
		perror("mkdtemp");
		return 1;
	}
	setenv("LC_ALL", "C", 1);
	rate();
	size();
	file();
	fits(snprintf(command, sizeof(command), "rm -rf '%s'", work), sizeof(command));
	if (system(command))
		failed = 1;
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
