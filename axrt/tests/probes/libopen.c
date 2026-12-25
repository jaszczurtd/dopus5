/* AxRuntime probe: a failed open of dopus5.library leaves its open count as
   it was (Library/libinit.c, LibOpen). The probe assigns DOpus5: to
   DOPUS_DIR and LIBS: to an empty directory of T:, so that the library loads
   from DOpus5:Libs but its init cannot open the system libraries it needs
   (gadtools.library and the following ones, which the probe has not opened).
   OpenLibrary() must fail and leave lib_OpenCnt at 0; with LIBS: restored the
   library opens with a count of 1 and closes back to 0. The probe also
   denies it a font, the class name of its list views and each of the
   launcher's required ports in turn, checking that it can open afterwards. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <aros/libcall.h>
#include <intuition/classes.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIBS_DIRS 16

static BPTR libs_dirs[LIBS_DIRS];
static int libs_count, fails;
static APTR create_port, delete_port;
static int fail_port, launcher_calls, port_freed;

static void check(const char *what, int ok, long value)
{
	printf("%s %s (%ld)\n", ok ? "PASS" : "FAIL", what, value);
	if (!ok)
		fails++;
}

// open_count: lib_OpenCnt of dopus5.library in the library list, -1 when it
// is not there
static long open_count(void)
{
	struct Library *lib;
	long count;

	Forbid();
	lib = (struct Library *)FindName(&SysBase->LibList, (STRPTR) "dopus5.library");
	count = lib ? (long)lib->lib_OpenCnt : -1;
	Permit();
	return count;
}

// libs_save: copies of the locks of every directory of LIBS:
static void libs_save(void)
{
	struct DevProc *dvp = NULL;

	while (libs_count < LIBS_DIRS && (dvp = GetDeviceProc((STRPTR) "LIBS:", dvp)))
	{
		if (dvp->dvp_Lock)
			libs_dirs[libs_count++] = DupLock(dvp->dvp_Lock);
		if (!(dvp->dvp_Flags & DVPF_ASSIGN))
			break;
	}
	if (dvp)
		FreeDeviceProc(dvp);
}

static int libs_restore(void)
{
	int ok = libs_count > 0 && AssignLock((STRPTR) "LIBS", libs_dirs[0]);
	int i;

	for (i = 1; ok && i < libs_count; i++)
		ok = AssignAdd((STRPTR) "LIBS", libs_dirs[i]);
	return ok;
}

AROS_LH1(struct TextFont *, no_font, AROS_LHA(struct TextAttr *, attr, A0), struct GfxBase *, base, 12, Graphics)
{
	AROS_LIBFUNC_INIT(void) attr;
	return NULL;
	AROS_LIBFUNC_EXIT
}

static int in_launcher(void)
{
	const char *name = (const char *)FindTask(NULL)->tc_Node.ln_Name;

	return name && !strcmp(name, "DO_LAUNCHER");
}

AROS_LH0(struct MsgPort *, limited_port, struct ExecBase *, base, 111, Exec)
{
	AROS_LIBFUNC_INIT
	if (in_launcher() && ++launcher_calls == fail_port)
		return NULL;
	return AROS_CALL0(struct MsgPort *, create_port, struct ExecBase *, base);
	AROS_LIBFUNC_EXIT
}

AROS_LH1(void, record_delete, AROS_LHA(struct MsgPort *, port, A0), struct ExecBase *, base, 112, Exec)
{
	AROS_LIBFUNC_INIT
	if (port && in_launcher() && port->mp_SigTask == FindTask(NULL))
		port_freed++;
	AROS_CALL1NR(void, delete_port, AROS_LCA(struct MsgPort *, port, A0), struct ExecBase *, base);
	AROS_LIBFUNC_EXIT
}

// opens: dopus5.library opens with a count of 1 and closes back to 0
static void opens(const char *when)
{
	struct Library *base = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0);

	printf("dopus5.library %s\n", when);
	check("it opens", base != NULL, (long)(IPTR)base);
	check("the open count is 1 while it is open", open_count() == 1, open_count());
	if (base)
		CloseLibrary(base);
	check("the open count is 0 after the close", open_count() == 0, open_count());
}

// fails_to_open: no base and an open count of 0
static void fails_to_open(const char *when)
{
	struct Library *base = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0);

	printf("dopus5.library %s\n", when);
	check("it does not open", !base, (long)(IPTR)base);
	if (base)
		CloseLibrary(base);
	check("the failed open leaves the open count at 0", open_count() == 0, open_count());
}

// failed_setup: the setup of the library itself fails (UserLibInit())
static void failed_setup(void)
{
	APTR open_font = SetFunction((struct Library *)GfxBase, -12 * LIB_VECTSIZE, AROS_SLIB_ENTRY(no_font, Graphics, 12));
	Class *cl;

	fails_to_open("without a font");
	SetFunction((struct Library *)GfxBase, -12 * LIB_VECTSIZE, open_font);
	opens("with the font back");

	if (!(cl = MakeClass((STRPTR) "dopuslistviewgclass", (STRPTR) "gadgetclass", NULL, 0, 0)))
	{
		check("the class of the probe", 0, 0);
		return;
	}
	AddClass(cl);
	fails_to_open("with its last class name taken");
	FreeClass(cl);
	opens("with the class name free");
}

static void failed_launcher(int which)
{
	fail_port = which;
	launcher_calls = port_freed = 0;
	// Other tasks can enter either vector before SetFunction returns.
	delete_port = __AROS_GETVECADDR(SysBase, 112);
	create_port = __AROS_GETVECADDR(SysBase, 111);
	SetFunction(&SysBase->LibNode, -112 * LIB_VECTSIZE, AROS_SLIB_ENTRY(record_delete, Exec, 112));
	SetFunction(&SysBase->LibNode, -111 * LIB_VECTSIZE, AROS_SLIB_ENTRY(limited_port, Exec, 111));
	fails_to_open(which == 1   ? "without the command port"
				  : which == 2 ? "without the IPC reply port"
							   : "without the Workbench reply port");
	SetFunction(&SysBase->LibNode, -111 * LIB_VECTSIZE, create_port);
	SetFunction(&SysBase->LibNode, -112 * LIB_VECTSIZE, delete_port);
	check("the launcher reached the denied port", launcher_calls == which, launcher_calls);
	check("the launcher freed every earlier port", port_freed == which - 1, port_freed);
	opens("after the failed launcher");
}

int main(void)
{
	const char *dir = getenv("DOPUS_DIR");
	char empty[64];
	BPTR lock;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!dir || !(lock = Lock((STRPTR)dir, ACCESS_READ)) || !AssignLock((STRPTR) "DOpus5", lock))
	{
		printf("result: FAIL (DOpus5: %s)\n", dir ? dir : "-");
		return 1;
	}
	libs_save();
	snprintf(empty, sizeof(empty), "T:dopus-libopen-%lx", (unsigned long)(IPTR)FindTask(NULL));
	if (!libs_count || !(lock = CreateDir((STRPTR)empty)) || !AssignLock((STRPTR) "LIBS", lock))
	{
		printf("result: FAIL (LIBS: %d directories, %s)\n", libs_count, empty);
		return 1;
	}

	fails_to_open("without its system libraries");

	if (!libs_restore())
	{
		DeleteFile((STRPTR)empty);
		printf("result: FAIL (LIBS: not restored)\n");
		return 1;
	}
	DeleteFile((STRPTR)empty);
	opens("with LIBS: back");
	failed_setup();
	failed_launcher(1);
	failed_launcher(2);
	failed_launcher(3);

	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
