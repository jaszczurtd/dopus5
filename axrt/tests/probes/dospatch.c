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

#define FAILED_DELETES 100
#define WAIT_TICKS (10 * 50)
#define VEC_ADDPORT 59
#define VEC_ALLOCVEC 114
#define VEC_FREEVEC 115

struct Library *DOpusBase;
static struct Task *main_task;
static APTR alloc_vec, free_vec;
static int fails, kept;

static void check(const char *what, int ok, long value)
{
	printf("%s %s (%ld)\n", ok ? "PASS" : "FAIL", what, value);
	if (!ok)
		fails++;
}

// The vectors of the probe count what its own task keeps
AROS_LH2(APTR,
		 counted_alloc,
		 AROS_LHA(IPTR, size, D0),
		 AROS_LHA(ULONG, flags, D1),
		 struct ExecBase *,
		 base,
		 VEC_ALLOCVEC,
		 Exec)
{
	AROS_LIBFUNC_INIT
	APTR memory =
		AROS_CALL2(APTR, alloc_vec, AROS_LCA(IPTR, size, D0), AROS_LCA(ULONG, flags, D1), struct ExecBase *, base);

	if (memory && FindTask(NULL) == main_task)
		kept++;
	return memory;
	AROS_LIBFUNC_EXIT
}

AROS_LH1(void, counted_free, AROS_LHA(APTR, memory, A1), struct ExecBase *, base, VEC_FREEVEC, Exec)
{
	AROS_LIBFUNC_INIT
	if (memory && FindTask(NULL) == main_task)
		kept--;
	AROS_CALL1NR(void, free_vec, AROS_LCA(APTR, memory, A1), struct ExecBase *, base);
	AROS_LIBFUNC_EXIT
}

static void failed_deletes(const char *dir)
{
	int n, deleted = 0;

	// Other tasks can enter either vector before SetFunction returns.
	alloc_vec = __AROS_GETVECADDR(SysBase, VEC_ALLOCVEC);
	free_vec = __AROS_GETVECADDR(SysBase, VEC_FREEVEC);
	SetFunction(&SysBase->LibNode, -VEC_ALLOCVEC * LIB_VECTSIZE, AROS_SLIB_ENTRY(counted_alloc, Exec, VEC_ALLOCVEC));
	SetFunction(&SysBase->LibNode, -VEC_FREEVEC * LIB_VECTSIZE, AROS_SLIB_ENTRY(counted_free, Exec, VEC_FREEVEC));
	for (n = 0; n < FAILED_DELETES; n++)
		deleted += DeleteFile((STRPTR)dir) != 0;
	SetFunction(&SysBase->LibNode, -VEC_FREEVEC * LIB_VECTSIZE, free_vec);
	SetFunction(&SysBase->LibNode, -VEC_ALLOCVEC * LIB_VECTSIZE, alloc_vec);
	check("a drawer with files in it is not deleted", !deleted, deleted);
	check("the failed deletes keep no memory", !kept, kept);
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
