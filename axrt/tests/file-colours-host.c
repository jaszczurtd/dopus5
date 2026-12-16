/* file-colours-host <work directory>: checks
   Program/linux_file_colours_host.c, a host program. The table keeps a
   colour for each absolute path, without the trailing "/"; deleting forgets
   a path and the paths below it, Clear Colour the path alone, a rename
   moves them and drops the colours the destination had, and a whole read
   of a directory forgets the names it did not find. The file of the
   profile keeps the table sorted by path, is replaced through a new file
   and goes away with the last colour. Prints "result: PASS" when every
   check passes. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_file_colours_host.h"

static char *read_text(const char *path)
{
	static char text[4096];
	FILE *f = fopen(path, "r");
	size_t n = 0;

	text[0] = 0;
	if (f)
	{
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}
	text[n] = 0;
	return text;
}

// Names in work that start with prefix
static int files_starting(const char *prefix)
{
	DIR *dir = opendir(work);
	struct dirent *de;
	int n = 0;

	if (!dir)
		return -1;
	while ((de = readdir(dir)))
		if (!strncmp(de->d_name, prefix, strlen(prefix)))
			n++;
	closedir(dir);
	return n;
}

// The names of a directory listing for colourhost_prune()
static int listed(const char *name, void *data)
{
	const char *const *names = data;

	for (; *names; names++)
		if (!strcmp(*names, name))
			return 1;
	return 0;
}

static void check_basics(void)
{
	ColourTable *t = colourhost_new();

	check(t && colourhost_count(t) == 0, "a new table is empty");
	check(colourhost_set(t, "/home/u/a.txt", 0xff0000) == 1, "set gives a path a colour");
	check(colourhost_get(t, "/home/u", "a.txt") == 0xff0000, "get finds it by directory and name");
	check(colourhost_get(t, "/home/u/", "a.txt") == 0xff0000, "a directory with a trailing / finds it too");
	check(colourhost_get(t, "/home/u", "A.txt") == -1, "names are case sensitive");
	check(colourhost_set(t, "/home/u/a.txt", 0xff0000) == 0, "the same colour again changes nothing");
	check(colourhost_set(t, "/home/u/a.txt", 0x00ff00) == 1 && colourhost_count(t) == 1 &&
			  colourhost_get(t, "/home/u", "a.txt") == 0x00ff00,
		  "another colour replaces the first one");
	check(colourhost_set(t, "/home/u/dir/", 0x0000ff) == 1 && colourhost_get(t, "/home/u", "dir") == 0x0000ff,
		  "a folder keeps no trailing /");
	check(colourhost_set(t, "/top", 0x123456) == 1 && colourhost_get(t, "/", "top") == 0x123456,
		  "a name in / has one /");
	check(colourhost_set(t, "/home/u/b", 0x1ffffff) == 1 && colourhost_get(t, "/home/u", "b") == 0xffffff,
		  "a colour keeps 24 bits");
	check(colourhost_set(t, "home/u/rel", 1) == -1 && colourhost_set(t, "", 1) == -1 && colourhost_set(t, 0, 1) == -1,
		  "a path that is not absolute is refused");
	check(colourhost_set(t, "/home/u/new\nline", 1) == -1, "a path with a new line is refused");
	check(colourhost_get(t, "home/u", "a.txt") == -1 && colourhost_get(t, "/home/u", "") == -1,
		  "get of a relative directory or an empty name finds nothing");
	check(colourhost_count(t) == 4, "four paths have colours");
	colourhost_free(t);
}

static void check_remove_and_move(void)
{
	ColourTable *t = colourhost_new();
	char path[64];
	int i, ok;

	colourhost_set(t, "/d/a", 1);
	colourhost_set(t, "/d/a/x", 2);
	colourhost_set(t, "/d/a/x/y", 3);
	colourhost_set(t, "/d/ab", 4);
	colourhost_set(t, "/d/b", 5);
	check(colourhost_remove(t, "/d/a/") == 3 && colourhost_count(t) == 2,
		  "remove forgets a folder and what is below it");
	check(colourhost_get(t, "/d", "ab") == 4 && colourhost_get(t, "/d", "b") == 5,
		  "a name that only starts with the folder's name stays");
	check(colourhost_remove(t, "/d/none") == 0, "remove of a path without a colour forgets nothing");

	colourhost_set(t, "/d/a", 1);
	colourhost_set(t, "/d/a/x", 2);
	check(
		colourhost_unset(t, "/d/a/") == 1 && colourhost_get(t, "/d", "a") == -1 && colourhost_get(t, "/d/a", "x") == 2,
		"unset forgets the colour of a folder alone");
	check(colourhost_unset(t, "/d/a") == 0 && colourhost_unset(t, "relative") == 0,
		  "unset of a path without a colour changes nothing");
	colourhost_remove(t, "/d/a");

	colourhost_set(t, "/d/a", 1);
	colourhost_set(t, "/d/a/x", 2);
	colourhost_set(t, "/e/c", 9);
	colourhost_set(t, "/e/c/old", 8);
	check(colourhost_move(t, "/d/a", "/e/c") == 2, "a rename moves a folder and what is below it");
	check(colourhost_get(t, "/e", "c") == 1 && colourhost_get(t, "/e/c", "x") == 2,
		  "the new paths have the colours of the old ones");
	check(colourhost_get(t, "/d", "a") == -1 && colourhost_get(t, "/d/a", "x") == -1, "the old paths have none");
	check(colourhost_get(t, "/e/c", "old") == -1, "what the rename replaced loses its colour");
	check(colourhost_get(t, "/d", "ab") == 4, "a name that only starts with the old name stays");

	colourhost_set(t, "/d/b2", 7);
	check(colourhost_move(t, "/d/none", "/d/b2") == 0 && colourhost_get(t, "/d", "b2") == -1,
		  "a file without a colour that replaces one leaves none");
	check(colourhost_move(t, "/d/b", "/d/b") == 0 && colourhost_get(t, "/d", "b") == 5,
		  "a rename to the same path keeps the colour");

	for (i = 0, ok = 1; i < 2000; i++)
	{
		snprintf(path, sizeof(path), "/many/f%d", i);
		ok &= colourhost_set(t, path, i) == 1;
	}
	for (i = 0; i < 2000; i += 7)
	{
		snprintf(path, sizeof(path), "f%d", i);
		ok &= colourhost_get(t, "/many", path) == i;
	}
	check(ok && colourhost_count(t) == 2000 + 4, "2000 paths share the buckets");
	check(colourhost_remove(t, "/many") == 2000, "and go with their folder");
	colourhost_free(t);
}

static void check_prune(void)
{
	ColourTable *t = colourhost_new();
	const char *names[] = {"keep", "sub", 0}, *root_names[] = {"d", 0};

	colourhost_set(t, "/d/keep", 1);
	colourhost_set(t, "/d/gone", 2);
	colourhost_set(t, "/d/gonedir/inside", 3);
	colourhost_set(t, "/d/sub/deep", 4);
	colourhost_set(t, "/d", 5);
	colourhost_set(t, "/other/gone", 6);
	check(colourhost_prune(t, "/d/", listed, (void *)names) == 2, "a read forgets the names it did not find");
	check(colourhost_get(t, "/d", "gone") == -1 && colourhost_get(t, "/d/gonedir", "inside") == -1,
		  "with what was below them");
	check(colourhost_get(t, "/d", "keep") == 1 && colourhost_get(t, "/d/sub", "deep") == 4,
		  "found names and what is below them stay");
	check(colourhost_get(t, "/", "d") == 5 && colourhost_get(t, "/other", "gone") == 6,
		  "the directory itself and other directories stay");
	check(colourhost_prune(t, "/", listed, (void *)root_names) == 1 && colourhost_get(t, "/other", "gone") == -1,
		  "a read of / forgets what is below a name it did not find");
	colourhost_free(t);
}

static void check_file(void)
{
	ColourTable *t = colourhost_new(), *u = colourhost_new();
	const char *file = at("file-colours");
	struct stat st;

	unlink(file);
	check(colourhost_load(t, file) == 1 && colourhost_count(t) == 0, "a missing file is an empty table");
	colourhost_set(t, "/z/last", 0xabcdef);
	colourhost_set(t, "/a/first name", 0x0000ff);
	colourhost_set(t, "/m/middle", 0x102030);
	check(colourhost_save(t, file) == 1, "save writes the file");
	check(!strcmp(read_text(file),
				  "# Linux Opus: colours of files and folders (RRGGBB path)\n"
				  "0000FF /a/first name\n"
				  "102030 /m/middle\n"
				  "ABCDEF /z/last\n"),
		  "one line for each path, sorted by path");
	check(!stat(file, &st) && (st.st_mode & 0777) == 0644, "the file can be read by others");
	check(files_starting("file-colours.") == 0, "save leaves no new file behind");
	check(colourhost_load(u, file) == 1 && colourhost_count(u) == 3 && colourhost_get(u, "/a", "first name") == 0xff &&
			  colourhost_get(u, "/z", "last") == 0xabcdef,
		  "load reads the colours back");

	write_file("file-colours",
			   "# comment\n\nXYZ123 /bad/hex\n123456/no/space\n12345 /short\nff8800 /ok/lower\n000001 relative\n");
	colourhost_free(u);
	u = colourhost_new();
	check(colourhost_load(u, file) == 1 && colourhost_count(u) == 1 && colourhost_get(u, "/ok", "lower") == 0xff8800,
		  "load takes the valid lines and skips the others");

	colourhost_remove(t, "/");
	check(colourhost_count(t) == 0 && colourhost_save(t, file) == 1 && stat(file, &st) != 0,
		  "the last colour gone, the file goes");
	check(colourhost_save(t, file) == 1, "saving an empty table without a file is fine");
	check(colourhost_save(u, at("missing-dir/file-colours")) == 0, "save into a missing directory fails");
	colourhost_free(t);
	colourhost_free(u);
}

int main(int argc, char **argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: file-colours-host <work directory>\n");
		return 2;
	}
	snprintf(work, sizeof(work), "%s/file-colours", argv[1]);
	mkdir(argv[1], 0755);
	mkdir(work, 0755);
	check_basics();
	check_remove_and_move();
	check_prune();
	check_file();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed ? 1 : 0;
}
