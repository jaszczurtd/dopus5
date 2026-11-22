/* AxRuntime probe: re-laying out an icon after its ARGB image changed
   (LayoutIconA to the screen, to no screen, new ARGB image, to the screen
   again). An icon.library that leaves the freed ARGB map in the icon after
   the layout to no screen frees it a second time and crashes.
   ICON_A, ICON_B: PNG icons (names without .info). */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/intuition.h>
#include <workbench/icon.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
	struct DiskObject *a, *b;
	struct Screen *scr;
	ULONG *argb = 0, w = 0, h = 0;
	int round;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!getenv("ICON_A") || !getenv("ICON_B"))
		return 20;
	a = GetDiskObject((STRPTR)getenv("ICON_A"));
	b = GetDiskObject((STRPTR)getenv("ICON_B"));
	scr = LockPubScreen(NULL);
	printf("icons %p %p, screen %p\n", (void *)a, (void *)b, (void *)scr);
	if (!a || !b || !scr)
		return 20;
	IconControl(b, ICONCTRLA_GetARGBImageData1, (IPTR)&argb, ICONCTRLA_GetWidth, (IPTR)&w, ICONCTRLA_GetHeight,
				(IPTR)&h, TAG_END);
	for (round = 0; round < 3; round++)
	{
		LayoutIconA(a, scr, NULL);
		LayoutIconA(a, NULL, NULL);
		IconControl(a, ICONCTRLA_SetWidth, w, ICONCTRLA_SetHeight, h, ICONCTRLA_SetARGBImageData1, (IPTR)argb,
					TAG_END);
		LayoutIconA(a, scr, NULL);
		printf("round %d done\n", round + 1);
	}
	UnlockPubScreen(NULL, scr);
	FreeDiskObject(a);
	FreeDiskObject(b);
	printf("result: PASS\n");
	return 0;
}
