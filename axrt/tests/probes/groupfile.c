/* The file of an icon of a program group (group_write_data() in
   Program/groups_new.c): a new one takes the place of the old one only when
   it is complete, so a write or a Rename() that fails keeps the old one and
   leaves no other file, and a file that has the name of the temporary one
   stays. The source of the program is compiled into the probe; the functions
   that this does not reach stay unresolved. */
#include "../../../source/Program/dopus.h"
#include <stdio.h>
#include <string.h>

// Data of the program
struct Library *DOpusBase;
struct DOpusLocale locale;
GUI_Glue *GUI;

// Which calls of a check fail: Rename() by its number from 1 or onto a file
// that is there, as on AmigaOS, and every write
static int renames, rename_fails, rename_replaces, writes_fail;
static int failures;

static int there(const char *name)
{
	BPTR lock = Lock((STRPTR)name, ACCESS_READ);

	if (lock)
		UnLock(lock);
	return lock != 0;
}

static LONG test_rename(const char *from, const char *to)
{
	if (++renames == rename_fails || (!rename_replaces && there(to)))
		return 0;
	return Rename((STRPTR)from, (STRPTR)to);
}

static long test_write(APTR file, char *data, long size)
{
	return writes_fail ? -1 : WriteBuf(file, data, size);
}

#undef Rename
#define Rename(from, to) test_rename(from, to)
#undef WriteBuf
#define WriteBuf(file, data, size) test_write(file, data, size)
#include "../../../source/Program/groups_new.c"

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

static char drawer[32], shortcut[64];

// How many files the drawer has
static int files(void)
{
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, 0);
	BPTR lock = Lock(drawer, ACCESS_READ);
	int count = 0;

	if (fib && lock && Examine(lock, fib))
		while (ExNext(lock, fib))
			count++;
	if (lock)
		UnLock(lock);
	FreeDosObject(DOS_FIB, fib);
	return count;
}

// The shortcut is a whole file for that path
static int holds(const char *path)
{
	char text[64] = "";
	BPTR file = Open(shortcut, MODE_OLDFILE);
	LONG size, length = strlen(path);

	if (!file)
		return 0;
	size = Read(file, text, sizeof(text));
	Close(file);
	return size == 4 + length + 1 + 8 && !memcmp(text, "GRP\0", 4) && !memcmp(text + 4, path, length);
}

// Write the shortcut for that path; fails is the number of the Rename() that fails
static BOOL write_path(char *path, int fails)
{
	renames = 0;
	rename_fails = fails;
	return group_write_data(shortcut, path, 10, 20, 0);
}

int main(int argc, char **argv)
{
	char taken[64], name[96];
	BPTR opus = Lock("DOpus5", ACCESS_READ);
	int replaces;

	if (!opus || !AssignLock("DOpus5", opus) || !(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL no dopus5.library\n");
		return 1;
	}
	snprintf(drawer, sizeof(drawer), "T:groupfile-%lx", (unsigned long)(IPTR)FindTask(0));
	snprintf(shortcut, sizeof(shortcut), "%s/Editor", drawer);
	UnLock(CreateDir(drawer));

	check(write_path("SYS:First", 0) && holds("SYS:First") && files() == 1, "a new shortcut");
	for (replaces = 0; replaces < 2; replaces++)
	{
		const char *system = replaces ? "Rename() that replaces" : "Rename() that does not replace";

		rename_replaces = replaces;
		write_path("SYS:First", 0);
		snprintf(name, sizeof(name), "%s: the new file takes the place", system);
		check(write_path("SYS:Second", 0) && holds("SYS:Second") && files() == 1, name);
		writes_fail = 1;
		snprintf(name, sizeof(name), "%s: a failed write keeps the old file", system);
		check(!write_path("SYS:Third", 0) && holds("SYS:Second") && files() == 1, name);
		writes_fail = 0;
	}

	rename_replaces = 0;
	check(!write_path("SYS:Third", 2) && holds("SYS:Second") && files() == 1,
		  "the old file stays when it cannot be set aside");
	check(!write_path("SYS:Third", 3) && holds("SYS:Second") && files() == 1,
		  "the old file comes back when the new one does not take its place");

	// The name the temporary file gets first
	snprintf(taken, sizeof(taken), "%s/safe%lx", drawer, (unsigned long)(ULONG)(IPTR)FindTask(0));
	strcpy(name, shortcut);
	strcpy(shortcut, taken);
	check(write_path("SYS:Taken", 0) && holds("SYS:Taken"), "a shortcut with the name of the temporary file");
	strcpy(shortcut, name);
	write_path("SYS:Fourth", 0);
	check(holds("SYS:Fourth") && there(taken) && files() == 2, "which stays when another one is written");

	DeleteFile(taken);
	DeleteFile(shortcut);
	DeleteFile(drawer);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
