/* Helpers of the host tests that work in a fixture directory (one program
   each, built by run-tests.sh with gcc): the test sets work to the fixture
   directory, check() prints PASS or FAIL and records a failure in failed,
   check_got() also prints what the test got, fits() stops the test when a
   text did not fit its buffer, at() names a file of the fixture (the last
   eight results stay valid), write_file() writes a text file there and
   write_path() one at a path, path_text() reads one (up to 8 KiB, "" for
   none) and path_exists() tells whether a path names anything, a broken
   link too. A test uses the helpers it needs. */
#ifndef HOST_FIXTURE_H
#define HOST_FIXTURE_H

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#define FIXTURE_HELPER static __attribute__((unused))

static int failed;
static char work[1024];

FIXTURE_HELPER void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

FIXTURE_HELPER void check_got(int ok, const char *what, const char *got)
{
	printf("%s %s (%s)\n", ok ? "PASS" : "FAIL", what, got);
	if (!ok)
		failed = 1;
}

/* written: the result of snprintf() into a buffer of size bytes */
FIXTURE_HELPER void fits(int written, size_t size)
{
	if (written < 0 || (size_t)written >= size)
	{
		printf("FAIL a text of the test too long\nresult: FAIL\n");
		exit(1);
	}
}

FIXTURE_HELPER const char *at(const char *name)
{
	static char paths[8][PATH_MAX];
	static int next;
	char *path = paths[next++ & 7];

	fits(snprintf(path, sizeof(paths[0]), "%s/%s", work, name), sizeof(paths[0]));
	return path;
}

FIXTURE_HELPER void write_path(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f)
	{
		fputs(text, f);
		fclose(f);
	}
}

FIXTURE_HELPER void write_file(const char *name, const char *text)
{
	write_path(at(name), text);
}

FIXTURE_HELPER const char *path_text(const char *path)
{
	static char text[8192];
	size_t len = 0;
	FILE *f = fopen(path, "r");

	if (f)
	{
		len = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}
	text[len] = 0;
	return text;
}

FIXTURE_HELPER int path_exists(const char *path)
{
	struct stat st;

	return !lstat(path, &st);
}

#endif
