/* Upstream 049: a clip write of dopus5.library that ends short still sends
   CMD_UPDATE when the clip closes. A write that has started holds the
   clipboard unit until CMD_UPDATE, so without it the next writer of another
   task waits for ever, as long as the unit stays open (clipboard.device
   frees a unit, and its lock, when the last opener closes it: here another
   handle keeps it open). RAM: of AxRT (where the clips are) is a directory
   of the host: a file size limit (RLIMIT_FSIZE) lets the header of the clip
   through and cuts its text short.
   Run from the run directory: DOpus5/Libs/dopus5.library is there. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

#define UNIT 7
#define WAIT_TICKS (5 * 50)

struct Library *DOpusBase;
static struct Task *main_task;
static BYTE done_signal = -1;
static volatile int second_wrote = -1;

// Another task writes to the same unit once the first clip is closed
static void second_writer(void)
{
	struct ClipHandle *clip = OpenClipBoard(UNIT);

	second_wrote = clip && WriteClipString(clip, "second", 6);
	if (clip)
		CloseClipBoard(clip);
	Signal(main_task, 1UL << done_signal);
}

int main(void)
{
	static char text[4000];
	struct rlimit old, low;
	struct ClipHandle *clip, *keeper;
	BPTR lock;
	BOOL first;
	int ticks, ok = 0;

	main_task = FindTask(0);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock("DOpus5", lock))
	{
		printf("result: FAIL (no DOpus5 directory here)\n");
		return 1;
	}
	if (!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)) || (done_signal = AllocSignal(-1)) < 0)
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}

	// The first clip: a whole header, then a text that stops at 1024 bytes
	memset(text, 'x', sizeof(text));
	signal(SIGXFSZ, SIG_IGN);
	getrlimit(RLIMIT_FSIZE, &old);
	low = old;
	low.rlim_cur = 1024;
	if (!(keeper = OpenClipBoard(UNIT)) || !(clip = OpenClipBoard(UNIT)))
	{
		printf("result: FAIL (no clipboard unit %d)\n", UNIT);
		return 1;
	}
	setrlimit(RLIMIT_FSIZE, &low);
	first = WriteClipString(clip, text, sizeof(text));
	setrlimit(RLIMIT_FSIZE, &old);
	CloseClipBoard(clip);
	printf("short write: WriteClipString=%d\n", (int)first);

	// Only a write that failed tests anything
	if (first)
		printf("setup failed: the size limit did not cut the clip short\n");
	else if (!CreateNewProcTags(NP_Entry, (IPTR)second_writer, NP_Name, (IPTR) "clipupdate writer", TAG_DONE))
		printf("setup failed: no second process\n");
	else
	{
		for (ticks = 0; ticks < WAIT_TICKS && !(SetSignal(0, 0) & (1UL << done_signal)); ticks++)
			Delay(1);
		printf("second writer: %s\n",
			   ticks < WAIT_TICKS ? (second_wrote == 1 ? "wrote its clip" : "failed") : "still waits after 5 s");
		ok = ticks < WAIT_TICKS && second_wrote == 1;
	}
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	fflush(stdout);

	// A writer still waiting for the unit would keep the process from ending
	if (!ok)
		_exit(1);
	CloseClipBoard(keeper);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	return 0;
}
