/* AxRuntime probe: 64-bit positions and sizes on the AxRT emul-handler.
   Usage: META_DIR=<AmigaDOS directory> seek64 */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-34s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

#define G2 (2LL * 1024 * 1024 * 1024)
#define G4 (4LL * 1024 * 1024 * 1024)

int main(void)
{
	char file[300], detail[200], c;
	QUAD pos;
	BPTR fh;
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	struct
	{
		QUAD at;
		char byte;
	} marks[] = {{G2 - 1, 'A'}, {G2 + 1, 'B'}, {G4 + 1, 'C'}};
	int i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!fib || !getenv("META_DIR"))
		return 20;
	snprintf(file, sizeof(file), "%s/seek64.bin", getenv("META_DIR"));

	fh = Open((CONST_STRPTR)file, MODE_NEWFILE);
	result("open", fh != 0, file);
	if (!fh)
		return 20;

	pos = SetFileSize64(fh, G4 + 16, OFFSET_BEGINNING);
	snprintf(detail, sizeof(detail), "%lld", (long long)pos);
	result("SetFileSize64 4 GiB + 16", pos == G4 + 16, detail);

	for (i = 0; i < 3; i++)
	{
		Seek64(fh, marks[i].at, OFFSET_BEGINNING);
		pos = Seek64(fh, 0, OFFSET_CURRENT);
		snprintf(detail, sizeof(detail), "at %lld", (long long)pos);
		result(i == 0 ? "Seek64 2 GiB - 1" : i == 1 ? "Seek64 2 GiB + 1" : "Seek64 4 GiB + 1", pos == marks[i].at, detail);
		Write(fh, &marks[i].byte, 1);
	}

	pos = Seek64(fh, -2, OFFSET_END);
	pos = Seek64(fh, 0, OFFSET_CURRENT);
	snprintf(detail, sizeof(detail), "at %lld", (long long)pos);
	result("Seek64 from end", pos == G4 + 14, detail);

	/* read back */
	for (i = 0; i < 3; i++)
	{
		c = 0;
		Seek64(fh, marks[i].at, OFFSET_BEGINNING);
		Read(fh, &c, 1);
		snprintf(detail, sizeof(detail), "got '%c'", c ? c : '0');
		result("read back", c == marks[i].byte, detail);
	}

	/* size seen by ExamineFH (full size in fib_Reserved, fib_Size clamped) */
	if (ExamineFH(fh, fib))
	{
		ULONG magic;
		UQUAD size;
		memcpy(&magic, &fib->fib_Reserved[0], 4);
		memcpy(&size, &fib->fib_Reserved[4], 8);
		snprintf(detail, sizeof(detail), "fib_Size %ld, full %llu", (long)fib->fib_Size, (unsigned long long)size);
		result("ExamineFH sizes", magic == 0x53363421 && size == (UQUAD)(G4 + 16) && fib->fib_Size == 0x7FFFFFFF, detail);
	}
	else
		result("ExamineFH sizes", 0, "ExamineFH failed");

	pos = SetFileSize64(fh, G2 - 1, OFFSET_BEGINNING);
	snprintf(detail, sizeof(detail), "%lld", (long long)pos);
	result("SetFileSize64 down to 2 GiB - 1", pos == G2 - 1, detail);

	Close(fh);
	FreeDosObject(DOS_FIB, fib);
	printf("result: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}
