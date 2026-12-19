/* share-host: checks Program/linux_share_host.c, a host program. The icon of
   a network share on the desktop comes from a thread, so that no task of
   DOpus waits for the share: the thread copies the Disk.info at the top of
   the share into the cache of DOpus ($XDG_CACHE_HOME/dopus5/shares), each
   copy under a new name with its own number, and takes the copy away when
   the Disk.info is gone. Nothing is known before the first look; a look
   that finds the Disk.info as it was (size and time) keeps the copy. The
   desktop learns once that an answer changed. Copies of a DOpus that is
   gone leave the cache at the first look. Directories stand in for the
   shares. Prints "result: PASS" when every check passes. */
#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_share_host.h"

/* The thread may take that long for a look (in steps of 10 ms) */
#define LOOK_WAIT 500

static void sleep_ms(long ms)
{
	struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};

	nanosleep(&t, NULL);
}

/* Waits until root answers other than not, with its copy in file; the answer */
static unsigned int answer_not(const char *root, unsigned int not, char *file, size_t len)
{
	unsigned int got = not ;
	int i;

	for (i = 0; i < LOOK_WAIT && (got = sharehost_icon(root, 0, file, len)) == not ; i++)
		sleep_ms(10);
	return got;
}

/* A copy of a DOpus that is gone, in the cache */
static const char *dead_copy(const char *cache)
{
	static char path[PATH_MAX];
	pid_t child = fork();

	if (!child)
		_exit(0);
	waitpid(child, NULL, 0);
	fits(snprintf(path, sizeof(path), "%s/share-p%ld-1.info", cache, (long)child), sizeof(path));
	write_path(path, "old");
	return path;
}

/* The shares, the cache, the copy of b known last and its number */
static char share_a[PATH_MAX], share_b[PATH_MAX], share_c[PATH_MAX], cache[PATH_MAX], known[PATH_MAX];
static unsigned int known_serial;

/* path is a copy of this DOpus in the cache */
static int own_copy(const char *path)
{
	char prefix[64];
	size_t len = strlen(path);

	fits(snprintf(prefix, sizeof(prefix), "/share-p%ld-", (long)getpid()), sizeof(prefix));
	return !strncmp(path, cache, strlen(cache)) && !strncmp(path + strlen(cache), prefix, strlen(prefix)) && len > 5 &&
		   !strcmp(path + len - 5, ".info");
}

/* The first look: a share without a Disk.info, then one with it */
static void first_look(const char *dead)
{
	char file[PATH_MAX], got[PATH_MAX + 64];

	check(!sharehost_icon(share_a, 1, file, sizeof(file)) && !sharehost_icon(share_b, 1, file, sizeof(file)),
		  "nothing is known before the first look");
	known_serial = answer_not(share_b, 0, file, sizeof(file));
	fits(snprintf(got, sizeof(got), "%u %s", known_serial, file), sizeof(got));
	check_got(known_serial >= 1 && own_copy(file) && !strcmp(path_text(file), "icon one"),
			  "a Disk.info: its copy in the cache, a .info of this DOpus, with a number",
			  got);
	strcpy(known, file);
	check(sharehost_icons_changed() && !sharehost_icons_changed(), "the desktop learns of it once");
	check(!sharehost_icon(share_a, 0, file, sizeof(file)), "a share without a Disk.info: no copy");
	check(!path_exists(dead), "the copy of a DOpus that is gone left the cache");
	check(!sharehost_icon(share_b, 0, file, 4) && sharehost_icon(share_b, 0, NULL, 0) == known_serial,
		  "no path into a buffer too short; the number without a buffer");
}

/* The same Disk.info again: the same copy (c looks after b) */
static void same_look(void)
{
	char file[PATH_MAX], got[PATH_MAX + 64];
	unsigned int again;

	sharehost_icon(share_b, 1, NULL, 0);
	sharehost_icon(share_c, 1, NULL, 0);
	answer_not(share_c, 0, NULL, 0);
	again = sharehost_icon(share_b, 0, file, sizeof(file));
	fits(snprintf(got, sizeof(got), "%u %s", again, file), sizeof(got));
	check_got(
		again == known_serial && !strcmp(file, known) && path_exists(known), "the same Disk.info keeps its copy", got);
	sharehost_icons_changed();
}

/* A changed Disk.info: a new copy under a new name, the old one gone */
static void changed_look(void)
{
	char file[PATH_MAX], got[PATH_MAX + 64];
	unsigned int two;

	write_file("b/Disk.info", "icon two, longer");
	sharehost_icon(share_b, 1, NULL, 0);
	two = answer_not(share_b, known_serial, file, sizeof(file));
	fits(snprintf(got, sizeof(got), "%u %s", two, file), sizeof(got));
	check_got(two && two != known_serial && strcmp(file, known) && !strcmp(path_text(file), "icon two, longer") &&
				  !path_exists(known) && sharehost_icons_changed(),
			  "a changed Disk.info: a new copy with another number, the old copy gone, the desktop told",
			  got);
	strcpy(known, file);
	known_serial = two;
}

/* The Disk.info gone: the copy too */
static void gone_look(void)
{
	char file[PATH_MAX], got[32];
	unsigned int n;

	unlink(at("b/Disk.info"));
	sharehost_icon(share_b, 1, NULL, 0);
	n = answer_not(share_b, known_serial, file, sizeof(file));
	fits(snprintf(got, sizeof(got), "%u", n), sizeof(got));
	check_got(!n && !path_exists(known) && sharehost_icons_changed(),
			  "a Disk.info gone: no copy, its copy gone, the desktop told",
			  got);
}

int main(void)
{
	char command[PATH_MAX + 16];
	const char *tmp = getenv("TMPDIR");

	fits(snprintf(work, sizeof(work), "%s/share-host-XXXXXX", tmp && *tmp ? tmp : "/tmp"), sizeof(work));
	if (!mkdtemp(work))
	{
		perror("mkdtemp");
		return 1;
	}
	setenv("XDG_CACHE_HOME", at("cache"), 1);
	fits(snprintf(cache, sizeof(cache), "%s/dopus5/shares", at("cache")), sizeof(cache));
	mkdir(at("cache"), 0700);
	mkdir(at("cache/dopus5"), 0700);
	mkdir(cache, 0700);
	strcpy(share_a, at("a"));
	strcpy(share_b, at("b"));
	strcpy(share_c, at("c"));
	mkdir(share_a, 0755);
	mkdir(share_b, 0755);
	mkdir(share_c, 0755);
	write_file("b/Disk.info", "icon one");
	write_file("c/Disk.info", "icon c");

	first_look(dead_copy(cache));
	same_look();
	changed_look();
	gone_look();

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	fits(snprintf(command, sizeof(command), "rm -rf '%s'", work), sizeof(command));
	if (system(command))
		return 1;
	return failed;
}
