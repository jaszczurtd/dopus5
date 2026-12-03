/* A framed window without a size gadget can briefly be smaller than its borders. */
#include <stdio.h>
#include <intuition/intuition.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>

static int resize(struct Window *window, int width, int height)
{
	ChangeWindowBox(window, window->LeftEdge, window->TopEdge, width, height);
	for (int poll = 0; poll < 40; ++poll)
	{
		Delay(2);
		struct Message *message;
		while ((message = GetMsg(window->UserPort)))
			ReplyMsg(message);
		if (window->Width == width && window->Height == height)
		{
			RefreshWindowFrame(window);
			Delay(5);
			printf("refreshed %d x %d\n", window->Width, window->Height);
			fflush(stdout);
			return 1;
		}
	}
	return 0;
}

int main(void)
{
	struct Window *window = OpenWindowTags(NULL,
										   WA_Title,
										   (IPTR) "small frame probe",
										   WA_Left,
										   60,
										   WA_Top,
										   60,
										   WA_Width,
										   300,
										   WA_Height,
										   160,
										   WA_DragBar,
										   TRUE,
										   WA_CloseGadget,
										   TRUE,
										   WA_DepthGadget,
										   TRUE,
										   WA_IDCMP,
										   IDCMP_NEWSIZE,
										   TAG_DONE);
	if (!window)
		return 2;
	printf("initial %d x %d, borders %d %d %d %d\n",
		   window->Width,
		   window->Height,
		   window->BorderLeft,
		   window->BorderTop,
		   window->BorderRight,
		   window->BorderBottom);
	fflush(stdout);
	int okay = resize(window, 1, 1) && resize(window, 300, 160);
	CloseWindow(window);
	printf("result: %s\n", okay ? "PASS" : "FAIL");
	return okay ? 0 : 1;
}
