/* AxRuntime probe of CLI_Launch() with a program that is waited for
   (Library/launcher.c). A short program can end before SystemTags() returns
   to the launcher, and its exit code frees the launch packet: the launcher
   must not touch it any more, and the caller must still get its reply. The
   probe makes that certain with a System() of its own, which returns once its
   program is gone.
   A packet that the launcher does not take is freed by its sender. A program
   that can't be started gives 0, and the open count of the library,
   which running programs hold, comes back every time. */
#include <aros/libcall.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <dos/dostags.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "probe-memory.h"

#define WAIT_TICKS (10 * 50)
#define PROGRAM_NAME "launch probe program"

struct Library *DOpusBase;
static struct Task *main_task;
static BYTE done_signal = -1;
static const char *command;
static int fails, base_count, program_ran;
static volatile int launched;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		fails++;
}

static void program(void)
{
	program_ran = 1;
}

static BOOL program_there(void)
{
	BOOL there;

	Forbid();
	there = FindTask((STRPTR)PROGRAM_NAME) != NULL;
	Permit();
	return there;
}

// ends_first: System() whose program has ended before it returns
AROS_LH2(LONG,
		 ends_first,
		 AROS_LHA(CONST_STRPTR, name, D1),
		 AROS_LHA(const struct TagItem *, tags, D2),
		 struct DosLibrary *,
		 base,
		 101,
		 Dos)
{
	AROS_LIBFUNC_INIT(void) name;
	BPTR in = (BPTR)GetTagData(SYS_Input, 0, tags), out = (BPTR)GetTagData(SYS_Output, 0, tags);

	if (!CreateNewProcTags(NP_Entry,
						   (IPTR)program,
						   NP_Name,
						   (IPTR)PROGRAM_NAME,
						   NP_ExitCode,
						   GetTagData(NP_ExitCode, 0, tags),
						   NP_ExitData,
						   GetTagData(NP_ExitData, 0, tags),
						   TAG_DONE))
		return -1;
	while (program_there())
		Delay(1);
	if (in)
		Close(in);
	if (out)
		Close(out);
	return 0;
	AROS_LIBFUNC_EXIT
}

AROS_LH2(LONG,
		 no_shell,
		 AROS_LHA(CONST_STRPTR, name, D1),
		 AROS_LHA(const struct TagItem *, tags, D2),
		 struct DosLibrary *,
		 base,
		 101,
		 Dos)
{
	AROS_LIBFUNC_INIT(void) name;
	(void)tags;
	return -1;
	AROS_LIBFUNC_EXIT
}

static void caller(void)
{
	launched = CLI_Launch((char *)command,
						  (struct Screen *)-1,
						  0,
						  Open((STRPTR) "NIL:", MODE_OLDFILE),
						  Open((STRPTR) "NIL:", MODE_NEWFILE),
						  1,
						  0);
	Signal(main_task, 1UL << done_signal);
}

static int count_is(int count)
{
	int ticks;

	for (ticks = 0; ticks < WAIT_TICKS && DOpusBase->lib_OpenCnt != count; ticks++)
		Delay(1);
	return DOpusBase->lib_OpenCnt == count;
}

// launch: starts a caller of its own, as one without a reply waits forever
static int launch(const char *name)
{
	command = name;
	launched = -1;
	SetSignal(0, 1UL << done_signal);
	return CreateNewProcTags(NP_Entry, (IPTR)caller, NP_Name, (IPTR) "launch probe caller", TAG_DONE) != NULL;
}

static int replied(void)
{
	int ticks;

	for (ticks = 0; ticks < WAIT_TICKS && !(SetSignal(0, 0) & (1UL << done_signal)); ticks++)
		Delay(1);
	return ticks < WAIT_TICKS;
}

// refused: launches while the launcher takes no commands, as when it ends
static void refused(short wait)
{
	struct Task *launcher = FindTask((STRPTR) "DO_LAUNCHER");
	IPCData *ipc = launcher ? (IPCData *)launcher->tc_UserData : NULL;
	int result = -1, left = -1;

	if (ipc)
	{
		ipc->flags |= IPCF_INVALID;
		kept_start();
		result = CLI_Launch((char *)"refused",
							(struct Screen *)-1,
							0,
							Open((STRPTR) "NIL:", MODE_OLDFILE),
							Open((STRPTR) "NIL:", MODE_NEWFILE),
							wait,
							0) ||
				 WB_Launch((char *)"refused", (struct Screen *)-1, wait);
		left = kept_stop();
		ipc->flags &= ~IPCF_INVALID;
	}
	printf("%s: result %d, %d blocks left\n", wait ? "with wait" : "without wait", result, left);
	check("a program the launcher does not take gives 0", !result);
	check("and its packet is freed with the files in it", !left);
}

static int run(void)
{
	APTR system = SetFunction((struct Library *)DOSBase, -101 * LIB_VECTSIZE, AROS_SLIB_ENTRY(no_shell, Dos, 101));
	int done = launch("no shell") && replied();

	check("a program that can't be started gives a reply", done);
	check("the reply is 0", launched == 0);
	check("the open count of the library comes back", count_is(base_count));
	if (!done)
		return 0;

	refused(0);
	refused(1);

	SetFunction((struct Library *)DOSBase, -101 * LIB_VECTSIZE, AROS_SLIB_ENTRY(ends_first, Dos, 101));
	done = launch("ends first") && replied();
	SetFunction((struct Library *)DOSBase, -101 * LIB_VECTSIZE, system);
	check("the program that ends before SystemTags() returns has run", program_ran);
	check("its caller gets the reply", done && launched == 1);
	check("the open count comes back after it", count_is(base_count));
	if (!done)
		return 0;

	done = launch("C:Wait 1");
	check("a running program holds the library open", done && count_is(base_count + 1));
	done = done && replied();
	check("the caller gets the reply at its end", done && launched == 1);
	check("the open count comes back at its end", count_is(base_count));
	return done;
}

int main(void)
{
	BPTR lock;
	int done;

	setvbuf(stdout, NULL, _IOLBF, 0);
	main_task = FindTask(0);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock((STRPTR) "DOpus5", lock) ||
		!(DOpusBase = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0)) || (done_signal = AllocSignal(-1)) < 0)
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	base_count = DOpusBase->lib_OpenCnt;
	done = run();
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	fflush(stdout);

	// A caller still waiting would keep the process from ending
	if (!done)
		_exit(1);
	FreeSignal(done_signal);
	CloseLibrary(DOpusBase);
	AssignLock((STRPTR) "DOpus5", 0);
	return fails != 0;
}
