/* copy-host: checks Program/linux_copy_host.c, a host program. Copy asks
   the host what is at a name: nothing (also when only a name that differs
   in case is there), a symbolic link (also one that leads nowhere or to
   itself) or another object. A link copies as a link with its target as it
   is: relative, leading nowhere, to itself, to a directory; a name that is
   taken stays as it is. Prints "result: PASS" when every check passes. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_copy_host.h"

static int failed;
static char dir[256];

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

static const char *at(const char *name)
{
	static char path[2][512];
	static int which;

	which ^= 1;
	snprintf(path[which], sizeof(path[which]), "%s/%s", dir, name);
	return path[which];
}

static int put(const char *name, const char *text)
{
	FILE *f = fopen(at(name), "w");

	return f && fputs(text, f) >= 0 && !fclose(f);
}

/* The target of a link, "" for none */
static const char *target(const char *name)
{
	static char buf[PATH_MAX];
	ssize_t len = readlink(at(name), buf, sizeof(buf) - 1);

	buf[len < 0 ? 0 : len] = 0;
	return buf;
}

int main(void)
{
	static const char *const links[][2] = {
		{"file-link", "target.txt"},
		{"dir-link", "../tree"},
		{"broken", "missing"},
		{"loop", "loop"},
		{"absolute", "/nonexistent/at/all"},
	};
	unsigned int i;
	char copy[64];

	snprintf(dir, sizeof(dir), "%s/copy-host-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(dir))
	{
		perror("mkdtemp");
		return 1;
	}
	check(put("Makefile", "upper") && mkdir(at("sub"), 0700) == 0 && put("target.txt", "t"), "the tree is made");
	for (i = 0; i < sizeof(links) / sizeof(links[0]); i++)
		if (symlink(links[i][1], at(links[i][0])))
			check(0, "a link is made");

	check(copyhost_kind(at("Makefile")) == COPYHOST_OTHER, "a file is there");
	check(copyhost_kind(at("makefile")) == COPYHOST_NONE, "its name in another case is free");
	check(copyhost_kind(at("sub")) == COPYHOST_OTHER, "a directory is there");
	check(copyhost_kind(at("nothing/below")) == COPYHOST_NONE, "a name below nothing is free");
	check(copyhost_kind(at("Makefile/below")) == COPYHOST_NONE, "a name below a file is free");
	check(copyhost_kind(at("broken")) == COPYHOST_LINK, "a link that leads nowhere is there, as a link");
	check(copyhost_kind(at("loop")) == COPYHOST_LINK, "a link to itself is there, as a link");
	check(copyhost_kind(at("file-link")) == COPYHOST_LINK, "a link to a file is a link");

	for (i = 0; i < sizeof(links) / sizeof(links[0]); i++)
	{
		snprintf(copy, sizeof(copy), "sub/%s", links[i][0]);
		check(copyhost_copy_link(at(links[i][0]), at(copy)) == 0 && !strcmp(target(copy), links[i][1]), links[i][0]);
	}
	check(copyhost_copy_link(at("broken"), at("Makefile")) == EEXIST && !strcmp(target("Makefile"), ""),
		  "a name that is taken stays");
	check(copyhost_copy_link(at("Makefile"), at("sub/not-a-link")) == EINVAL &&
			  copyhost_kind(at("sub/not-a-link")) == COPYHOST_NONE,
		  "a file is not a link to copy");
	check(copyhost_copy_link(at("gone"), at("sub/gone")) == ENOENT, "a link that is not there");

	if (!failed)
	{
		char cmd[PATH_MAX + 16];

		snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
		if (system(cmd))
			check(0, "the tree is removed");
	}
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
