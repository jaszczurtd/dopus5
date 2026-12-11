/* ExNext probe for the AxRT emul-handler: a scan that deletes each entry
   ExNext() gives it, as DOpus Delete walks a directory tree, reaches every
   entry, so the emptied directory goes too. A file system that counts
   directory positions (CIFS, ramfs) skipped one entry for each one deleted
   when ExNext() sought to its position before every read (AxRT 096). Two
   scans with their own FileInfoBlocks on one lock still keep their own
   positions, and a scan skips entries deleted after it read them ahead.
   Usage: META_DIR=<directory as an AmigaDOS path> [EXNEXT_DIR=<another
   one, which the test is about>] exnext-delete */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "probe.h"

#define FILES 200
#define SUB_FILES 60
#define SHARED_FILES 20

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-60s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

// The directory with count files in it; one a failed run left keeps its
// files and gets the missing ones
static int make_files(const char *dir, int count)
{
	char name[512];
	BPTR lock = CreateDir((CONST_STRPTR)dir);

	if (lock)
		UnLock(lock);
	else if (IoErr() != ERROR_OBJECT_EXISTS)
		return 0;
	for (int i = 0; i < count; i++)
	{
		snprintf(name, sizeof(name), "%s/file-%03d.txt", dir, i);
		BPTR fh = Open((CONST_STRPTR)name, MODE_NEWFILE);
		if (!fh)
			return 0;
		Write(fh, "x\n", 2);
		Close(fh);
	}
	return 1;
}

// Deletes what ExNext() gives in dir, a directory after its own entries,
// then dir itself; counts the deleted entries
static int delete_tree(const char *dir, int *deleted)
{
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	char name[512];
	BPTR lock;
	int ok = 0;

	if (!fib || !(lock = Lock((CONST_STRPTR)dir, ACCESS_READ)))
	{
		FreeDosObject(DOS_FIB, fib);
		return 0;
	}
	if (Examine(lock, fib))
	{
		ok = 1;
		while (ok && ExNext(lock, fib))
		{
			snprintf(name, sizeof(name), "%s/%s", dir, (char *)fib->fib_FileName);
			if (fib->fib_DirEntryType > 0)
				ok = delete_tree(name, deleted);
			else if (DeleteFile((CONST_STRPTR)name))
				++*deleted;
			else
				ok = 0;
		}
		if (ok && IoErr() != ERROR_NO_MORE_ENTRIES)
			ok = 0;
	}
	UnLock(lock);
	FreeDosObject(DOS_FIB, fib);
	return ok && DeleteFile((CONST_STRPTR)dir);
}

static void deleting_scan(const char *base)
{
	char dir[400], sub[420], detail[200];
	int deleted = 0, ok;
	BPTR lock;

	snprintf(dir, sizeof(dir), "%s/exnext-delete", base);
	snprintf(sub, sizeof(sub), "%s/sub", dir);
	ok = make_files(dir, FILES) && make_files(sub, SUB_FILES);
	ok = ok && delete_tree(dir, &deleted);
	lock = Lock((CONST_STRPTR)dir, ACCESS_READ);
	snprintf(detail,
			 sizeof(detail),
			 "(%s: %d of %d files deleted, directory %s)",
			 base,
			 deleted,
			 FILES + SUB_FILES,
			 lock ? "left" : "gone");
	if (lock)
		UnLock(lock);
	result("a scan deleting each entry ExNext gives deletes the whole tree",
		   ok && !lock && deleted == FILES + SUB_FILES,
		   detail);
}

static void shared_lock(const char *base)
{
	struct FileInfoBlock *one = AllocDosObject(DOS_FIB, NULL), *two = AllocDosObject(DOS_FIB, NULL);
	char dir[400], name[512], seen[SHARED_FILES][108], first[108] = "", other[108] = "", detail[400];
	int count = 0, unique = 1, ok = 0;
	BPTR lock = 0;

	snprintf(dir, sizeof(dir), "%s/exnext-shared", base);
	if (one && two && make_files(dir, SHARED_FILES) && (lock = Lock((CONST_STRPTR)dir, ACCESS_READ)) &&
		Examine(lock, one) && Examine(lock, two))
	{
		// three entries with the first FileInfoBlock, then the second starts
		// from the beginning, and the first goes on where it stopped
		while (count < SHARED_FILES && ExNext(lock, one))
		{
			if (count == 3 && ExNext(lock, two))
				strcpy(other, (char *)two->fib_FileName);
			strcpy(seen[count], (char *)one->fib_FileName);
			for (int i = 0; i < count; i++)
				if (!strcmp(seen[i], seen[count]))
					unique = 0;
			count++;
		}
		strcpy(first, seen[0]);
		ok = !ExNext(lock, one) && IoErr() == ERROR_NO_MORE_ENTRIES;
	}
	if (lock)
		UnLock(lock);
	snprintf(detail,
			 sizeof(detail),
			 "(%d of %d entries%s, second scan started at %s, first at %s)",
			 count,
			 SHARED_FILES,
			 unique ? "" : " with repeats",
			 other,
			 first);
	result("two scans of one lock keep their own positions",
		   ok && unique && count == SHARED_FILES && !strcmp(other, first),
		   detail);
	for (int i = 0; i < SHARED_FILES; i++)
	{
		snprintf(name, sizeof(name), "%s/file-%03d.txt", dir, i);
		DeleteFile((CONST_STRPTR)name);
	}
	DeleteFile((CONST_STRPTR)dir);
	FreeDosObject(DOS_FIB, one);
	FreeDosObject(DOS_FIB, two);
}

// A scan that read entries ahead and finds them deleted meanwhile, by its
// caller or another program, goes on to the next entry that is there
static void gone_ahead(const char *base)
{
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	char dir[400], name[512], order[SHARED_FILES][108], next[108] = "", detail[400];
	int count = 0, ok = 0;
	BPTR lock = 0;

	snprintf(dir, sizeof(dir), "%s/exnext-gone", base);
	if (fib && make_files(dir, SHARED_FILES) && (lock = Lock((CONST_STRPTR)dir, ACCESS_READ)) && Examine(lock, fib))
	{
		// the order of the entries, then a second scan that takes the first,
		// deletes all but the last and expects the last next
		while (count < SHARED_FILES && ExNext(lock, fib))
			strcpy(order[count++], (char *)fib->fib_FileName);
		if (count == SHARED_FILES && Examine(lock, fib) && ExNext(lock, fib) &&
			!strcmp((char *)fib->fib_FileName, order[0]))
		{
			for (int i = 1; i < SHARED_FILES - 1; i++)
			{
				snprintf(name, sizeof(name), "%s/%s", dir, order[i]);
				DeleteFile((CONST_STRPTR)name);
			}
			if (ExNext(lock, fib))
			{
				strcpy(next, (char *)fib->fib_FileName);
				ok = !strcmp(next, order[SHARED_FILES - 1]) && !ExNext(lock, fib) && IoErr() == ERROR_NO_MORE_ENTRIES;
			}
			else
				snprintf(next, sizeof(next), "error %ld", (long)IoErr());
		}
	}
	if (lock)
		UnLock(lock);
	snprintf(detail,
			 sizeof(detail),
			 "(after %s: %s, last %s)",
			 count ? order[0] : "?",
			 next,
			 count == SHARED_FILES ? order[SHARED_FILES - 1] : "?");
	result("a scan skips entries deleted after it read them ahead", ok, detail);
	for (int i = 0; i < SHARED_FILES; i++)
	{
		snprintf(name, sizeof(name), "%s/file-%03d.txt", dir, i);
		DeleteFile((CONST_STRPTR)name);
	}
	DeleteFile((CONST_STRPTR)dir);
	FreeDosObject(DOS_FIB, fib);
}

int main(int argc, char **argv)
{
	const char *meta = getenv("META_DIR"), *dir = getenv("EXNEXT_DIR");

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!meta)
	{
		printf("set META_DIR to an AmigaDOS directory\n");
		return 20;
	}
	deleting_scan(dir ? dir : meta);
	shared_lock(meta);
	gone_ahead(dir ? dir : meta);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 10 : 0;
}
