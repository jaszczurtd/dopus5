/* AxRuntime probe: the frame of an Intuition window on the X server. The
   probe opens "frames probe" at 60,60 with 300x160: a title, the drag bar,
   the close, depth and size gadgets, activated (WFLG_ACTIVATE), and prints
   "ready <BorderTop>". With FRAMES_HOST set the window asks for the frame
   of the window manager (WA_HostDecoration); FRAMES_NOCLOSE leaves out the
   close gadget. run-tests.sh looks at the X window and drives the probe
   with files: FRAMES_STEP is an AxRT path prefix, and the file <prefix><n>
   asks for step n:
	 1  RefreshWindowFrame(), then "refreshed"
	 2  "box <left> <top> <width> <height>" of the window in Intuition
	 9  close the window and end
   Meanwhile the probe prints the IntuiMessages of the window as
   "event closewindow" and "event newsize <width> <height>". Without
   FRAMES_STEP it ends after 10 s. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/intuition.h>
#include <intuition/extensions.h>
#include <stdio.h>
#include <stdlib.h>

// A runtime without the tag ignores it (the tests then fail)
#ifndef WA_HostDecoration
	#define WA_HostDecoration (WA_Dummy + 170)
#endif

static struct Window *win;
static const char *prefix;

// step_asked: the file of step n exists (and is removed)
static int step_asked(int n)
{
	char name[512];
	BPTR lock;

	if (!prefix)
		return 0;
	snprintf(name, sizeof(name), "%s%d", prefix, n);
	if (!(lock = Lock((STRPTR)name, ACCESS_READ)))
		return 0;
	UnLock(lock);
	DeleteFile((STRPTR)name);
	return 1;
}

// events: print and reply the IntuiMessages that came
static void events(void)
{
	struct IntuiMessage *msg;

	while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort)))
	{
		ULONG class = msg->Class;

		ReplyMsg((struct Message *)msg);
		if (class == IDCMP_CLOSEWINDOW)
			printf("event closewindow\n");
		else if (class == IDCMP_NEWSIZE)
			printf("event newsize %d %d\n", win->Width, win->Height);
		fflush(stdout);
	}
}

int main(void)
{
	int tick, done = 0;

	setvbuf(stdout, NULL, _IOLBF, 0);
	prefix = getenv("FRAMES_STEP");
	win = OpenWindowTags(NULL,
						 WA_Title,
						 (IPTR) "frames probe",
						 WA_Left,
						 60,
						 WA_Top,
						 60,
						 WA_Width,
						 300,
						 WA_Height,
						 160,
						 WA_MinWidth,
						 120,
						 WA_MinHeight,
						 80,
						 WA_MaxWidth,
						 ~0,
						 WA_MaxHeight,
						 ~0,
						 WA_DragBar,
						 TRUE,
						 WA_CloseGadget,
						 getenv("FRAMES_NOCLOSE") ? FALSE : TRUE,
						 WA_DepthGadget,
						 TRUE,
						 WA_SizeGadget,
						 TRUE,
						 WA_Activate,
						 TRUE,
						 WA_HostDecoration,
						 getenv("FRAMES_HOST") ? TRUE : FALSE,
						 WA_IDCMP,
						 IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE,
						 TAG_END);
	if (!win)
	{
		printf("FAIL no window\nresult: FAIL\n");
		return 20;
	}
	printf("ready %d\n", win->BorderTop);
	// Line buffering does not reach a file under AxRT
	fflush(stdout);

	for (tick = 0; !done && tick < (prefix ? 2400 : 200); tick++)
	{
		Delay(5);
		events();
		if (step_asked(1))
		{
			RefreshWindowFrame(win);
			printf("refreshed\n");
			fflush(stdout);
		}
		if (step_asked(2))
		{
			printf("box %d %d %d %d\n", win->LeftEdge, win->TopEdge, win->Width, win->Height);
			fflush(stdout);
		}
		if (step_asked(9))
			done = 1;
	}
	CloseWindow(win);
	printf("result: PASS\n");
	return 0;
}
