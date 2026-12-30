/* AxRuntime probe of the buffered files and disks of dopus5.library
   (Library/buffered_io.c, Library/diskio.c): a line longer than the buffer
   of the caller stays within it, and the next line follows it; data that
   does not fit on the disk (here a limit on the size of files, which cuts a
   write short) is an error of the call that writes it, with its reason in
   IoErr(); a device that is no disk is not opened as one. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>

#define BUFFER 2048
#define LIMIT (BUFFER + 500)

struct Library *DOpusBase;
static int fails;
static char name[64], data[2 * BUFFER];
static struct rlimit old_limit;

static void check(const char *what, int ok, long value)
{
	printf("%s %s (%ld)\n", ok ? "PASS" : "FAIL", what, value);
	if (!ok)
		fails++;
}

static void limit_files(int on)
{
	struct rlimit limit = old_limit;

	if (on)
		limit.rlim_cur = LIMIT;
	setrlimit(RLIMIT_FSIZE, &limit);
}

static long file_size(void)
{
	BPTR fh = Open((STRPTR)name, MODE_OLDFILE);
	long size = -1;

	if (fh)
	{
		Seek(fh, 0, OFFSET_END);
		size = Seek(fh, 0, OFFSET_CURRENT);
		Close(fh);
	}
	return size;
}

static void lines(void)
{
	char line[10];
	APTR file;
	long len;

	if (!(file = OpenBuf(name, MODE_NEWFILE, BUFFER)))
		return check("a new file", 0, IoErr());
	WriteBuf(file, "0123456789\n1234567\nlast", -1);
	check("a file is written", CloseBuf(file) >= 0, IoErr());
	if (!(file = OpenBuf(name, MODE_OLDFILE, BUFFER)))
		return check("the file opens", 0, IoErr());
	memset(line, '#', sizeof(line));
	len = ReadBufLine(file, line, 8);
	check("a long line is cut to the buffer", len == 7 && !strcmp(line, "0123456"), len);
	check("nothing is written after the buffer", line[8] == '#', line[8]);
	len = ReadBufLine(file, line, 8);
	check("the next line follows it, as long as the buffer allows", len == 7 && !strcmp(line, "1234567"), len);
	len = ReadBufLine(file, line, 8);
	check("the last line needs no end", len == 4 && !strcmp(line, "last"), len);
	len = ReadBufLine(file, line, 8);
	check("then the file ends", len == -1, len);
	CloseBuf(file);
}

// full: opens a file and writes what fits, all but the last block
static APTR full(void)
{
	APTR file = OpenBuf(name, MODE_NEWFILE, BUFFER);

	if (!file)
		check("a file to fill", 0, IoErr());
	else if (WriteBuf(file, data, BUFFER) != BUFFER)
		check("the first block fits", 0, IoErr());
	return file;
}

static void disk_full(void)
{
	APTR file;
	long result, error;
	char byte;

	limit_files(1);
	if ((file = full()))
	{
		SetIoErr(0);
		result = WriteBuf(file, data, BUFFER);
		error = IoErr();
		check("a buffer that does not fit is an error", result == -1, result);
		check("with its reason", error != 0, error);
		CloseBuf(file);
	}
	if ((file = full()))
	{
		SetIoErr(0);
		result = WriteBuf(file, data, sizeof(data));
		error = IoErr();
		check("so is data larger than the buffer", result == -1 && error, result);
		CloseBuf(file);
	}
	if ((file = full()))
	{
		WriteBuf(file, data, BUFFER - 1);
		result = CloseBuf(file);
		check("so is the last data, at the close", result == -1, result);
	}
	if ((file = full()))
	{
		WriteBuf(file, data, BUFFER - 1);
		result = SeekBuf(file, 0, OFFSET_BEGINNING);
		check("so is unwritten data, before a seek", result == -1, result);
		CloseBuf(file);
	}
	if ((file = full()))
	{
		WriteBuf(file, data, BUFFER - 1);
		result = ReadBuf(file, &byte, 1);
		check("and before a read", result == -1, result);
		CloseBuf(file);
	}
	limit_files(0);

	if ((file = full()))
	{
		result = WriteBuf(file, data, sizeof(data));
		check("without the limit all of it is written", result == sizeof(data) && CloseBuf(file) >= 0, result);
		check("to the file", file_size() == BUFFER + (long)sizeof(data), file_size());
	}
}

static void devices(void)
{
	struct DosList *list = LockDosList(LDF_DEVICES | LDF_READ);
	char device[32][32];
	int count = 0, opened = 0, n;

	while (count < 32 && (list = NextDosEntry(list, LDF_DEVICES)))
		snprintf(device[count++], sizeof(device[0]), "%s", AROS_BSTR_ADDR(list->dol_Name));
	UnLockDosList(LDF_DEVICES | LDF_READ);
	for (n = 0; n < count; n++)
	{
		DiskHandle *disk = OpenDisk(device[n], NULL);

		printf("%s: %s\n", device[n], disk ? "opened" : "no disk");
		if (disk)
		{
			opened++;
			CloseDisk(disk);
		}
	}
	check("devices without the data of a disk do not open as disks", count && !opened, count);
}

int main(void)
{
	BPTR lock;

	setvbuf(stdout, NULL, _IONBF, 0);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock((STRPTR) "DOpus5", lock) ||
		!(DOpusBase = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	signal(SIGXFSZ, SIG_IGN);
	getrlimit(RLIMIT_FSIZE, &old_limit);
	snprintf(name, sizeof(name), "T:fileio-%lx", (unsigned long)(IPTR)FindTask(NULL));
	memset(data, 'x', sizeof(data));
	lines();
	disk_full();
	DeleteFile((STRPTR)name);
	devices();
	CloseLibrary(DOpusBase);
	AssignLock((STRPTR) "DOpus5", 0);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
