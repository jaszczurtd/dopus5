/* AxRuntime probe: dialogs of the Linux desktop for the simple requesters of
   dopus5.library (Library/linux_dialog.c). The probe assigns DOpus5: to
   DIALOGS_DOPUS (the DOpus5 directory of the run directory, AxRT path),
   sets dopus/LinuxFrames to 1 (the window frames of the Linux desktop, which
   switch the dialogs on), opens DOpus5:Libs/dopus5.library and the window
   "dialogs probe" at 60,60 with 300x160 and a button gadget at 20,40 with
   100x20, activated, and prints "ready". run-tests.sh drives it with files,
   as probes/frames.c: DIALOGS_STEP is an AxRT path prefix, and the file
   <prefix><n> asks for step n:
	 1  SimpleRequest(window, "dialogs title", "One|Two|Three", "dialogs text")
		and "result <n>"
	 2  the same while the window has an empty Intuition requester, as
		SetWindowBusy() puts there, and "result <n>"
	 3  an empty requester in the window, "blocked"; 4 ends it, "unblocked"
	 5  DoSimpleRequest() with SRF_SIGNAL: a process of the probe sends the
		signal when the file <prefix>6 appears; "result <n>"
	 7  SimpleRequestTags(window, "dialogs format", "One|Two",
		"dialogs %ld of %ld: %s", 3, 7, "end"), which passes IPTRs, and
		"result <n>"
	 9  end
   Meanwhile the probe prints "event gadgetup" for the button. Without
   DIALOGS_STEP it ends after 10 s. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/intuition.h>
#include <dos/dostags.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "probe.h"

struct Library *DOpusBase;

static struct Window *win;
static const char *prefix;
static struct Task *main_task;
static BYTE signal_bit = -1;
static volatile int sender_done;

static void events(void)
{
	struct IntuiMessage *msg;

	while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort)))
	{
		if (msg->Class == IDCMP_GADGETUP)
			printf("event gadgetup\n");
		ReplyMsg((struct Message *)msg);
	}
	fflush(stdout);
}

static void simple(void)
{
	long r = SimpleRequest(win, "dialogs title", "One|Two|Three", "dialogs text", 0, 0, 0, 0);

	printf("result %ld\n", r);
	fflush(stdout);
}

static void formatted(void)
{
	long r = SimpleRequestTags(win, "dialogs format", "One|Two", "dialogs %ld of %ld: %s", 3, 7, "end");

	printf("result %ld\n", r);
	fflush(stdout);
}

// The process that sends the signal of step 5 once <prefix>6 appears
static void sender(void)
{
	int i;

	for (i = 0; i < 600 && !probe_step(prefix, 6); i++)
		Delay(5);
	Signal(main_task, 1UL << signal_bit);
	sender_done = 1;
}

static void with_signal(void)
{
	char *gadgets[] = {"Yes", "No", 0};
	int values[] = {1, 0};
	struct DOpusSimpleRequest req;
	short r;

	memset(&req, 0, sizeof(req));
	req.title = "dialogs signal";
	req.message = "dialogs text";
	req.gadgets = gadgets;
	req.return_values = values;
	req.flags = SRF_SIGNAL;
	req.ipc = (IPCData *)(IPTR)signal_bit;
	sender_done = 0;
	if (!CreateNewProcTags(NP_Entry, (IPTR)sender, NP_Name, (IPTR) "dialogs sender", TAG_END))
	{
		printf("result none (no process)\n");
		return;
	}
	r = DoSimpleRequest(win, &req);
	printf("result %d\n", r);
	fflush(stdout);
	while (!sender_done)
		Delay(1);
}

int main(void)
{
	const char *dir = getenv("DIALOGS_DOPUS");
	struct Gadget button;
	struct Requester busy;
	BPTR lock;
	int ticks = 0, blocked = 0;

	prefix = getenv("DIALOGS_STEP");
	main_task = FindTask(0);
	if (!dir || !(lock = Lock((STRPTR)dir, ACCESS_READ)) || !AssignLock("DOpus5", lock))
	{
		printf("result: FAIL (DOpus5: %s)\n", dir ? dir : "-");
		return 1;
	}
	SetVar("dopus/LinuxFrames", "1", 1, GVF_GLOBAL_ONLY);
	if (!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		AssignLock("DOpus5", 0);
		return 1;
	}
	signal_bit = AllocSignal(-1);

	memset(&button, 0, sizeof(button));
	button.LeftEdge = 20;
	button.TopEdge = 40;
	button.Width = 100;
	button.Height = 20;
	button.Flags = GFLG_GADGHCOMP;
	button.Activation = GACT_RELVERIFY;
	button.GadgetType = GTYP_BOOLGADGET;
	button.GadgetID = 1;

	win = OpenWindowTags(0,
						 WA_Left,
						 60,
						 WA_Top,
						 60,
						 WA_Width,
						 300,
						 WA_Height,
						 160,
						 WA_Title,
						 (IPTR) "dialogs probe",
						 WA_DragBar,
						 TRUE,
						 WA_DepthGadget,
						 TRUE,
						 WA_Activate,
						 TRUE,
						 WA_Gadgets,
						 (IPTR)&button,
						 WA_IDCMP,
						 IDCMP_GADGETUP,
						 TAG_END);
	if (!win)
	{
		printf("result: FAIL (window)\n");
		CloseLibrary(DOpusBase);
		AssignLock("DOpus5", 0);
		return 1;
	}
	printf("ready\n");
	fflush(stdout);

	for (;;)
	{
		events();
		if (probe_step(prefix, 1))
			simple();
		if (probe_step(prefix, 2))
		{
			InitRequester(&busy);
			if (Request(&busy, win))
			{
				simple();
				EndRequest(&busy, win);
			}
			else
				printf("result none (no requester)\n");
			fflush(stdout);
		}
		if (probe_step(prefix, 3))
		{
			InitRequester(&busy);
			blocked = Request(&busy, win) ? 1 : 0;
			printf("blocked %d\n", blocked);
			fflush(stdout);
		}
		if (probe_step(prefix, 4))
		{
			if (blocked)
				EndRequest(&busy, win);
			blocked = 0;
			printf("unblocked\n");
			fflush(stdout);
		}
		if (probe_step(prefix, 5))
			with_signal();
		if (probe_step(prefix, 7))
			formatted();
		if (probe_step(prefix, 9) || (!prefix && ++ticks > 100))
			break;
		Delay(5);
	}

	if (blocked)
		EndRequest(&busy, win);
	CloseWindow(win);
	if (signal_bit >= 0)
		FreeSignal(signal_bit);
	SetVar("dopus/LinuxFrames", "0", 1, GVF_GLOBAL_ONLY);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	printf("result: PASS\n");
	return 0;
}
