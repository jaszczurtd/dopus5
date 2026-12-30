/* AxRuntime probe of the patched DOS functions (Library/dos_patch.c): a
   DeleteFile() that fails keeps no memory, and a file that was written to
   gives one notification with its size when it is closed, also when writes to
   two files alternate. A file that was only read gives none. DOpus itself
   leaves these patches out on Linux; the code is shared with AmigaOS. */
#include <aros/libcall.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <string.h>
#include "probe-memory.h"

#define FAILED_DELETES 100
#define WAIT_TICKS (10 * 50)
#define VEC_ADDPORT 59

struct Library *DOpusBase;
static struct Task *main_task;
static int fails;

static void check(const char *what, int ok, long value)
{
	printf("%s %s (%ld)\n", ok ? "PASS" : "FAIL", what, value);
	if (!ok)
		fails++;
}

static void failed_deletes(const char *dir)
{
	int n, left, deleted = 0;

	kept_start();
	for (n = 0; n < FAILED_DELETES; n++)
		deleted += DeleteFile((STRPTR)dir) != 0;
	left = kept_stop();
	check("a drawer with files in it is not deleted", !deleted, deleted);
	check("the failed deletes keep no memory", !left, left);
}

// closed: takes the messages from the port; the number of DNF_DOS_CLOSE among
// them, and the sum of the sizes of their files
static int closed(struct MsgPort *port, long *size)
{
	DOpusNotify *msg;
	int count = 0;

	*size = 0;
	while ((msg = (DOpusNotify *)GetMsg(port)))
	{
		if (msg->dn_Flags & DNF_DOS_CLOSE)
		{
			count++;
			*size += msg->dn_Fib ? (long)msg->dn_Fib->fib_Size : 0;
		}
		ReplyFreeMsg(msg);
	}
	return count;
}

static void written_files(struct MsgPort *port, const char *first, const char *second)
{
	BPTR one = Open((STRPTR)first, MODE_NEWFILE), two = Open((STRPTR)second, MODE_NEWFILE);
	long size;
	int count;

	if (one && two)
	{
		Write(one, "one", 3);
		Write(two, "two", 3);
		Write(one, "+", 1);
	}
	if (one)
		Close(one);
	if (two)
		Close(two);
	count = closed(port, &size);
	check("two files written in turns give a notification each", one && two && count == 2, count);
	check("with their sizes", size == 7, size);

	if ((one = Open((STRPTR)first, MODE_OLDFILE)))
	{
		char text[4];

		Read(one, text, sizeof(text));
		Close(one);
	}
	count = closed(port, &size);
	check("a file that was only read gives none", one && !count, count);
}

// patch_dos: installs the patches of the library again, with those of DOS or
// without
static void patch_dos(ULONG flag)
{
	check("the patches come off", WB_Remove_Patch(), 0);
	SetLibraryFlags(flag, LIBDF_DOS_PATCH);
	WB_Install_Patch();
}

int main(void)
{
	char dir[64], first[80], second[80];
	struct MsgPort *port;
	APTR request, add_port = __AROS_GETVECADDR(SysBase, VEC_ADDPORT);
	BPTR lock;
	int ticks;

	setvbuf(stdout, NULL, _IOLBF, 0);
	main_task = FindTask(NULL);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock((STRPTR) "DOpus5", lock) ||
		!(DOpusBase = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	// The launcher patches its functions after the library is open
	for (ticks = 0; ticks < WAIT_TICKS && __AROS_GETVECADDR(SysBase, VEC_ADDPORT) == add_port; ticks++)
		Delay(1);
	snprintf(dir, sizeof(dir), "T:dospatch-%lx", (unsigned long)(IPTR)main_task);
	snprintf(first, sizeof(first), "%s/first", dir);
	snprintf(second, sizeof(second), "%s/second", dir);
	port = CreateMsgPort();
	request = port ? AddNotifyRequest(DN_DOS_ACTION, 0, port) : NULL;
	lock = CreateDir((STRPTR)dir);
	if (request && lock)
	{
		UnLock(lock);
		patch_dos(LIBDF_DOS_PATCH);
		written_files(port, first, second);
		failed_deletes(dir);
		patch_dos(0);
		DeleteFile((STRPTR)first);
		DeleteFile((STRPTR)second);
		DeleteFile((STRPTR)dir);
	}
	else
		check("the notification request and the drawer", 0, IoErr());
	RemoveNotifyRequest(request);
	DeleteMsgPort(port);
	CloseLibrary(DOpusBase);
	AssignLock((STRPTR) "DOpus5", 0);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
