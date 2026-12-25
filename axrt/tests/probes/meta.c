/* Metadata probe for the AxRT emul-handler: comments, protection
   bits, dates with ticks and case rules, through the AmigaDOS API.
   Usage: META_DIR=<directory as an AmigaDOS path> meta */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-30s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

static int examine(const char *path, struct FileInfoBlock *fib)
{
	BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
	int ok = 0;
	if (lock)
	{
		ok = Examine(lock, fib);
		UnLock(lock);
	}
	return ok;
}

/* fib_Comment as a C string (AROS keeps it NUL terminated) */
static const char *comment_of(struct FileInfoBlock *fib)
{
	return (const char *)fib->fib_Comment;
}

int main(int argc, char **argv)
{
	char dir[256], file[300], upper[300], detail[200];
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	BPTR fh, lock;
	struct DateStamp ds;
	LONG prot;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!fib || !getenv("META_DIR"))
	{
		printf("set META_DIR to an AmigaDOS directory\n");
		return 20;
	}
	strcpy(dir, getenv("META_DIR"));
	snprintf(file, sizeof(file), "%s/MixedCase.txt", dir);

	fh = Open((CONST_STRPTR)file, MODE_NEWFILE);
	if (fh)
	{
		Write(fh, "meta\n", 5);
		Close(fh);
	}
	result("create file", fh != 0, file);

	/* comments */
	result("SetComment", SetComment((CONST_STRPTR)file, (CONST_STRPTR)"Probe comment"), NULL);
	examine(file, fib);
	snprintf(detail, sizeof(detail), "[%s]", comment_of(fib));
	result("Examine comment", !strcmp(comment_of(fib), "Probe comment"), detail);
	{
		int found = 0;
		lock = Lock((CONST_STRPTR)dir, SHARED_LOCK);
		if (lock && Examine(lock, fib))
			while (ExNext(lock, fib))
				if (!strcmp((char *)fib->fib_FileName, "MixedCase.txt"))
				{
					found = !strcmp(comment_of(fib), "Probe comment");
					break;
				}
		if (lock)
			UnLock(lock);
		result("ExNext comment", found, NULL);
	}

	/* protection: H S P A plus owner D, group and other bits */
	prot = FIBF_SCRIPT | FIBF_PURE | FIBF_ARCHIVE | (1 << 7) | FIBF_DELETE | FIBF_GRP_READ | FIBF_GRP_DELETE | FIBF_OTR_READ |
		   FIBF_OTR_DELETE;
	result("SetProtection", SetProtection((CONST_STRPTR)file, prot), NULL);
	examine(file, fib);
	snprintf(detail, sizeof(detail), "set %08lx got %08lx", (unsigned long)prot, (unsigned long)fib->fib_Protection);
	result("Examine protection", fib->fib_Protection == prot, detail);
	prot = FIBF_WRITE | FIBF_EXECUTE | FIBF_DELETE;
	result("protect read-only file", SetProtection((CONST_STRPTR)file, prot), NULL);
	result("read-only with delete protection", examine(file, fib) && fib->fib_Protection == prot, NULL);
	SetProtection((CONST_STRPTR)file, 0);
	examine(file, fib);
	snprintf(detail, sizeof(detail), "got %08lx", (unsigned long)fib->fib_Protection);
	result("protection back to 0", (fib->fib_Protection & 0xff) == 0, detail);

	/* date with ticks */
	ds.ds_Days = 17500;
	ds.ds_Minute = 600;
	ds.ds_Tick = 1237; /* 24 s and 37 ticks */
	result("SetFileDate", SetFileDate((CONST_STRPTR)file, &ds), NULL);
	examine(file, fib);
	snprintf(detail, sizeof(detail), "set %ld/%ld/%ld got %ld/%ld/%ld", (long)ds.ds_Days, (long)ds.ds_Minute, (long)ds.ds_Tick,
			 (long)fib->fib_Date.ds_Days, (long)fib->fib_Date.ds_Minute, (long)fib->fib_Date.ds_Tick);
	result("Examine date", fib->fib_Date.ds_Days == ds.ds_Days && fib->fib_Date.ds_Minute == ds.ds_Minute &&
							   fib->fib_Date.ds_Tick == ds.ds_Tick,
		   detail);

	/* case: lookup ignores case, the stored name keeps it */
	snprintf(upper, sizeof(upper), "%s/MIXEDCASE.TXT", dir);
	lock = Lock((CONST_STRPTR)upper, SHARED_LOCK);
	result("Lock other case", lock != 0, upper);
	if (lock)
	{
		Examine(lock, fib);
		snprintf(detail, sizeof(detail), "name [%s]", (char *)fib->fib_FileName);
		result("name keeps its case", !strcmp((char *)fib->fib_FileName, "MixedCase.txt"), detail);
		UnLock(lock);
	}

	/* comment removal */
	SetComment((CONST_STRPTR)file, (CONST_STRPTR)"");
	examine(file, fib);
	result("comment removed", comment_of(fib)[0] == 0, NULL);
	SetComment((CONST_STRPTR)file, (CONST_STRPTR)"Left for getfattr");

	FreeDosObject(DOS_FIB, fib);
	printf("result: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}
