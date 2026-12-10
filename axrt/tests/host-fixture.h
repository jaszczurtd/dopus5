/* Helpers of the host tests that work in a fixture directory (one program
   each, built by run-tests.sh with gcc): the test sets work to the fixture
   directory, check() prints PASS or FAIL and records a failure in failed,
   at() names a file of the fixture (the last four results stay valid) and
   write_file() writes a text file there. */
#ifndef HOST_FIXTURE_H
#define HOST_FIXTURE_H

#include <stdio.h>

static int failed;
static char work[1024];

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

static const char *at(const char *name)
{
	static char paths[4][1200];
	static int next;
	char *path = paths[next++ & 3];

	snprintf(path, sizeof(paths[0]), "%s/%s", work, name);
	return path;
}

static void write_file(const char *name, const char *text)
{
	FILE *f = fopen(at(name), "w");

	if (f)
	{
		fputs(text, f);
		fclose(f);
	}
}

#endif
