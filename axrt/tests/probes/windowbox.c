/* AxRuntime probe: ChangeWindowBox() on a borderless window without a size
   gadget, as DOpus5 resizes its button banks. The probe opens the window
   "windowbox probe" at 40,40 with 120x80, asks ChangeWindowBox() for 240x160
   at 60,50, waits up to 10 s for IDCMP_NEWSIZE and prints "ready <width>
   <height>" with the size Intuition then has, or "ready none". The X window
   has to follow, which only the X server can tell: run-tests.sh measures it
   with xdotool, then creates the file WINDOWBOX_DONE (a path for AxRT) to let
   the probe close its window; without that file the probe waits 10 s. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/intuition.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
	struct Window *win;
	struct IntuiMessage *msg;
	const char *done = getenv("WINDOWBOX_DONE");
	int newsize = 0, width = 0, height = 0, tick;
	BPTR lock;

	setvbuf(stdout, NULL, _IOLBF, 0);
	win = OpenWindowTags(NULL,
						 WA_Title,
						 (IPTR) "windowbox probe",
						 WA_Left,
						 40,
						 WA_Top,
						 40,
						 WA_Width,
						 120,
						 WA_Height,
						 80,
						 WA_Borderless,
						 TRUE,
						 WA_IDCMP,
						 IDCMP_NEWSIZE,
						 TAG_END);
	if (!win)
	{
		printf("FAIL no window\nresult: FAIL\n");
		return 20;
	}

	// A window manager ignores requests for a window it does not manage yet
	Delay(50);
	ChangeWindowBox(win, 60, 50, 240, 160);
	for (tick = 0; tick < 100 && !newsize; tick++)
	{
		Delay(5);
		while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort)))
		{
			if (msg->Class == IDCMP_NEWSIZE)
				newsize = 1;
			ReplyMsg((struct Message *)msg);
		}
	}
	width = win->Width;
	height = win->Height;
	if (newsize)
		printf("ready %d %d\n", width, height);
	else
		printf("ready none\n");
	// Line buffering does not reach a file under AxRT
	fflush(stdout);

	for (tick = 0; tick < 100; tick++)
	{
		if (done && (lock = Lock((STRPTR)done, ACCESS_READ)))
		{
			UnLock(lock);
			break;
		}
		Delay(5);
	}
	CloseWindow(win);

	printf("%s IDCMP_NEWSIZE with the size asked for (%dx%d)\n",
		   newsize && width == 240 && height == 160 ? "PASS" : "FAIL",
		   width,
		   height);
	printf("result: %s\n", newsize && width == 240 && height == 160 ? "PASS" : "FAIL");
	return 0;
}
