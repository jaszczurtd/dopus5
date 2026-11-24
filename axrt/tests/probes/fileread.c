/* File read probe for the AxRT emul-handler: reading a file through
   MODE_OLDFILE or a lock is a read for Linux too, so a notification on its
   drawer stays quiet (a lister does not read its drawer again when DOpus
   reads a file), while writing through the same kind of handle still works,
   keeps the position and notifies. MODE_NEWFILE does not open a file the
   user may not write. A file or drawer that the user may not read gives
   ERROR_READ_PROTECTED to Open() and Lock().
   Usage: META_DIR=<directory as an AmigaDOS path> fileread */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/notify.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

static int fails;
static ULONG mask;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-44s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

/* A notification within about two seconds (the handler polls inotify) */
static int notified(void)
{
	int i;

	for (i = 0; i < 40; i++)
	{
		if (SetSignal(0, mask) & mask)
			return 1;
		Delay(3);
	}
	return 0;
}

static void write_file(const char *path, const char *text)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_NEWFILE);

	if (fh)
	{
		Write(fh, (APTR)text, strlen(text));
		Close(fh);
	}
}

static void read_back(const char *path, char *out, int len)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
	LONG got = 0;

	out[0] = 0;
	if (fh)
	{
		got = Read(fh, out, len - 1);
		Close(fh);
	}
	out[got > 0 ? got : 0] = 0;
}

int main(int argc, char **argv)
{
	char dir[256], file[300], ro[300], noread[300], nodir[300], buf[64], detail[120];
	LONG open_err, lock_err, dir_err;
	BPTR dirlock;
	struct NotifyRequest nr;
	BYTE sig;
	BPTR fh, lock;
	LONG got, err;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!getenv("META_DIR") || (sig = AllocSignal(-1)) == -1)
	{
		printf("set META_DIR to an AmigaDOS directory\n");
		return 20;
	}
	snprintf(dir, sizeof(dir), "%s/fileread", getenv("META_DIR"));
	snprintf(file, sizeof(file), "%s/data.txt", dir);
	snprintf(ro, sizeof(ro), "%s/readonly.txt", dir);
	snprintf(noread, sizeof(noread), "%s/noread.txt", dir);
	snprintf(nodir, sizeof(nodir), "%s/noread.dir", dir);
	if ((lock = CreateDir((CONST_STRPTR)dir)))
		UnLock(lock);
	write_file(file, "abcdef");
	write_file(ro, "fixed");
	SetProtection((CONST_STRPTR)ro, FIBF_WRITE | FIBF_DELETE);
	mask = 1UL << sig;

	memset(&nr, 0, sizeof(nr));
	nr.nr_Name = (STRPTR)dir;
	nr.nr_Flags = NRF_SEND_SIGNAL;
	nr.nr_stuff.nr_Signal.nr_Task = FindTask(NULL);
	nr.nr_stuff.nr_Signal.nr_SignalNum = sig;
	if (!StartNotify(&nr))
	{
		printf("StartNotify failed\n");
		return 20;
	}
	Delay(50);
	SetSignal(0, mask);

	/* reading through MODE_OLDFILE */
	got = -1;
	if ((fh = Open((CONST_STRPTR)file, MODE_OLDFILE)))
	{
		got = Read(fh, buf, sizeof(buf) - 1);
		Close(fh);
	}
	snprintf(detail, sizeof(detail), "(read %ld)", (long)got);
	result("MODE_OLDFILE read sends no notification", got == 6 && !notified(), detail);

	/* an exclusive lock */
	if ((lock = Lock((CONST_STRPTR)file, EXCLUSIVE_LOCK)))
		UnLock(lock);
	result("exclusive lock sends no notification", lock && !notified(), 0);

	/* writing through MODE_OLDFILE after a read: position kept */
	got = -1;
	if ((fh = Open((CONST_STRPTR)file, MODE_OLDFILE)))
	{
		Read(fh, buf, 2);
		got = Write(fh, "XY", 2);
		Close(fh);
	}
	read_back(file, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(wrote %ld, file \"%s\")", (long)got, buf);
	result("MODE_OLDFILE write at the read position", got == 2 && !strcmp(buf, "abXYef"), detail);
	result("the write notifies", notified(), 0);

	/* SetFileSize() through MODE_OLDFILE */
	got = -1;
	if ((fh = Open((CONST_STRPTR)file, MODE_OLDFILE)))
	{
		got = SetFileSize(fh, 3, OFFSET_BEGINNING);
		Close(fh);
	}
	read_back(file, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(SetFileSize %ld, file \"%s\")", (long)got, buf);
	result("MODE_OLDFILE SetFileSize()", got == 3 && !strcmp(buf, "abX"), detail);
	notified();

	/* a file without write permission: reading works, writing is refused
	   (root may write it anyway, as with any Linux program) */
	got = -1;
	err = 0;
	if ((fh = Open((CONST_STRPTR)ro, MODE_OLDFILE)))
	{
		got = Read(fh, buf, sizeof(buf) - 1);
		if (Write(fh, "Z", 1) == -1)
			err = IoErr();
		Close(fh);
	}
	read_back(ro, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(read %ld, write error %ld, file \"%s\")", (long)got, (long)err, buf);
	if (geteuid() == 0)
		result("read-only file: read works (root may write)", got == 5, detail);
	else
		result("read-only file: read works, write refused",
			   got == 5 && err == ERROR_WRITE_PROTECTED && !strcmp(buf, "fixed"),
			   detail);

	/* MODE_NEWFILE on it empties the file at once, a write: refused, and the
	   file keeps its contents (root may write it) */
	if (geteuid() != 0)
	{
		err = 0;
		if ((fh = Open((CONST_STRPTR)ro, MODE_NEWFILE)))
			Close(fh);
		else
			err = IoErr();
		read_back(ro, buf, sizeof(buf));
		snprintf(detail, sizeof(detail), "(error %ld, file \"%s\")", (long)err, buf);
		result("read-only file: MODE_NEWFILE refused, contents kept",
			   !fh && err == ERROR_WRITE_PROTECTED && !strcmp(buf, "fixed"),
			   detail);
	}

	EndNotify(&nr);

	/* a file and a drawer that the user may not read (mode 0200 and 0300):
	   reading is refused as read protection, not write protection */
	write_file(noread, "hidden");
	SetProtection((CONST_STRPTR)noread, FIBF_READ | FIBF_EXECUTE);
	if ((dirlock = CreateDir((CONST_STRPTR)nodir)))
		UnLock(dirlock);
	SetProtection((CONST_STRPTR)nodir, FIBF_READ);
	open_err = lock_err = dir_err = 0;
	if ((fh = Open((CONST_STRPTR)noread, MODE_OLDFILE)))
		Close(fh);
	else
		open_err = IoErr();
	if ((lock = Lock((CONST_STRPTR)noread, ACCESS_READ)))
		UnLock(lock);
	else
		lock_err = IoErr();
	if ((dirlock = Lock((CONST_STRPTR)nodir, ACCESS_READ)))
		UnLock(dirlock);
	else
		dir_err = IoErr();
	snprintf(
		detail, sizeof(detail), "(Open %ld, Lock %ld, drawer Lock %ld)", (long)open_err, (long)lock_err, (long)dir_err);
	if (geteuid() == 0)
		result("unreadable file and drawer (root reads them)", fh && lock && dirlock, detail);
	else
		result("unreadable file and drawer: read protected",
			   !fh && !lock && !dirlock && open_err == ERROR_READ_PROTECTED && lock_err == ERROR_READ_PROTECTED &&
				   dir_err == ERROR_READ_PROTECTED,
			   detail);

	FreeSignal(sig);
	SetProtection((CONST_STRPTR)ro, 0);
	SetProtection((CONST_STRPTR)noread, 0);
	SetProtection((CONST_STRPTR)nodir, 0);
	DeleteFile((CONST_STRPTR)file);
	DeleteFile((CONST_STRPTR)ro);
	DeleteFile((CONST_STRPTR)noread);
	DeleteFile((CONST_STRPTR)nodir);
	DeleteFile((CONST_STRPTR)dir);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 5 : 0;
}
