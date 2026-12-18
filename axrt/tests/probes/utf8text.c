/* AxRT graphics UTF-8 uses byte offsets and paints complete glyphs; U+F03A
   (a ':' of a Linux name) is drawn as ':'. */
#include <graphics/utf8text.h>
#include <intuition/intuition.h>
#include <proto/diskfont.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cell_has_ink(struct RastPort *rp, int x, int y, int width)
{
	for (int row = 0; row < rp->TxHeight; ++row)
		for (int col = 0; col < width; ++col)
			if (ReadPixel(rp, x + col, y + row) > 0)
				return 1;
	return 0;
}

static int same_glyphs(struct RastPort *rp, const char *native, const char *utf8, ULONG prefix_bytes, int x, int y)
{
	UWORD flags = rp->Flags;
	int baseline = y + rp->TxBaseline;
	int gap = rp->TxHeight + 4;
	struct TextExtent extent;

	rp->Flags &= ~RPF_UTF8;
	int width = TextLength(rp, native, strlen(native));
	Move(rp, x, baseline);
	Text(rp, native, strlen(native));
	rp->Flags |= RPF_UTF8;
	int measured = TextLength(rp, utf8, strlen(utf8));
	Move(rp, x, baseline + gap);
	Text(rp, utf8, strlen(utf8));
	int advance = rp->cp_x - x;
	ULONG fitted = TextFit(rp, utf8, strlen(utf8), &extent, NULL, 1, width, rp->TxHeight);
	rp->Flags = flags;

	for (int row = 0; row < rp->TxHeight; ++row)
		for (int col = 0; col < width; ++col)
			if (ReadPixel(rp, x + col, y + row) != ReadPixel(rp, x + col, y + row + gap))
			{
				printf("glyph mismatch for %s at (%d,%d)\n", utf8, col, row);
				return 0;
			}
	if (advance != measured || measured < width || extent.te_Width != width || fitted != prefix_bytes)
	{
		printf("metrics for %s: native=%d utf8=%d advance=%d fit=%lu/%lu width=%d\n",
			   utf8,
			   width,
			   measured,
			   advance,
			   (unsigned long)fitted,
			   (unsigned long)prefix_bytes,
			   extent.te_Width);
		return 0;
	}
	return 1;
}

int main(void)
{
	struct TextAttr font_attr = {(STRPTR) "topaz.font", 8, FS_NORMAL, FPF_ROMFONT};
	struct Window *window = OpenWindowTags(NULL, WA_Width, 640, WA_Height, 200, TAG_END);
	struct TextFont *font = OpenFont(&font_attr);
	struct TextExtent extent;
	const UBYTE sample[] = "aąc";
	int status = 1;

	if (window && font)
	{
		struct RastPort *rp = window->RPort;
		int x = window->BorderLeft + 6, y = window->BorderTop + 6;

		SetFont(rp, font);
		SetABPenDrMd(rp, 1, 0, JAM2);
		rp->Flags |= RPF_UTF8;
		Move(rp, x, y + rp->TxBaseline);
		Text(rp, (CONST_STRPTR) "ąę", 4);

		int width = rp->cp_x - x;
		int first = cell_has_ink(rp, x, y, rp->TxWidth);
		int second = cell_has_ink(rp, x + rp->TxWidth, y, rp->TxWidth);
		ULONG forward = TextFit(rp, sample, 4, &extent, NULL, 1, 2 * rp->TxWidth, rp->TxHeight);
		ULONG backward = TextFit(rp, sample + 3, 4, &extent, NULL, -1, 2 * rp->TxWidth, rp->TxHeight);

		printf("advance=%d ink=%d,%d fit=%lu,%lu\n",
			   width,
			   first,
			   second,
			   (unsigned long)forward,
			   (unsigned long)backward);
		status = !(width == 2 * rp->TxWidth && first && second && forward == 3 && backward == 3);

		// AxRT 092: going backwards the valid tail of the region counts, for a
		// region that starts inside a character and for an invalid byte in it
		const UBYTE inside[] = "a\xc5\xbc\xc5\xbc";
		const UBYTE invalid[] =
			"abc\xff"
			"d";
		ULONG tail = TextFit(rp, inside + 4, 3, &extent, NULL, -1, 20 * rp->TxWidth, rp->TxHeight);
		ULONG after = TextFit(rp, invalid + 4, 5, &extent, NULL, -1, 20 * rp->TxWidth, rp->TxHeight);
		printf("backward: tail of a region from inside a character=%lu, after an invalid byte=%lu\n",
			   (unsigned long)tail,
			   (unsigned long)after);
		status |= !(tail == 2 && after == 1);
		status |= !same_glyphs(rp, "Szkolenie techniczne", "Szkolenie techniczne - część", 20, x, y + 20);
		// U+F03A, a ':' of a Linux name (<dos/hostnames.h>), is drawn as ':'
		status |= !same_glyphs(rp,
							   "a:b",
							   "a\xef\x80\xba"
							   "b",
							   5,
							   x + 300,
							   y + 20);

		const char *desktop_size = getenv("UTF8_DESKTOP_SIZE");
		if (desktop_size)
		{
			struct Library *DiskfontBase = OpenLibrary("diskfont.library", 0);
			struct TextAttr desktop = {(STRPTR) "Linux Desktop.font", atoi(desktop_size), FS_NORMAL, 0};
			struct TextFont *desktop_font = DiskfontBase ? OpenDiskFont(&desktop) : NULL;
			if (desktop_font)
			{
				SetFont(rp, desktop_font);
				rp->Flags &= ~RPF_UTF8;
				Move(rp, x, y + 145 + rp->TxBaseline);
				Text(rp, (CONST_STRPTR) "_unused", 7);
				int underscore = cell_has_ink(rp, x, y + 145, TextLength(rp, (CONST_STRPTR) "_", 1));
				printf("desktop font underscore has ink=%d\n", underscore);
				status |= !underscore;
				status |= !same_glyphs(rp, "Szkolenie techniczne", "Szkolenie techniczne - część", 20, x, y + 55);
				status |= !same_glyphs(rp, "cz\352\266\346", "część", 8, x, y + 110);
				status |= !same_glyphs(rp,
									   "a:b",
									   "a\xef\x80\xba"
									   "b",
									   5,
									   x + 300,
									   y + 55);
				SetFont(rp, font);
				CloseFont(desktop_font);
			}
			else
				status = 1;
			if (DiskfontBase)
				CloseLibrary(DiskfontBase);
		}
	}
	if (window)
		CloseWindow(window);
	if (font)
		CloseFont(font);
	printf("result: %s\n", status ? "FAIL" : "PASS");
	return status;
}
