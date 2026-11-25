/* AxRuntime probe: the picture datatypes read the pictures DOpus shows in
   button banks and with Show. For the pictures of pictures.py (in
   PICTURES_DIR: a PNG with an alpha channel, a PNG without one and a JPEG)
   DTM_FRAMEBOX fills in the FrameInfo of a caller that passes only that, as
   Show does, PDTA_BitMapHeader gives the size and PDTM_READPIXELARRAY the
   ARGB pixels, alpha included. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/datatypes.h>
#include <datatypes/pictureclass.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *DataTypesBase;
static int failed;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed++;
}

/* expected pixel: x, y, alpha, red, green, blue */
struct pixel
{
	int x, y, a, r, g, b;
};

static void picture(const char *dir, const char *file, int depth, int tolerance, const struct pixel *expect, int count)
{
	char name[512], what[600];
	struct dtFrameBox fb;
	struct FrameInfo fi;
	struct BitMapHeader *bmh = NULL;
	ULONG argb[24 * 24];
	Object *o;
	int i;

	snprintf(name, sizeof(name), "%s/%s", dir, file);
	o = NewDTObject(name, DTA_GroupID, GID_PICTURE, PDTA_DestMode, PMODE_V43, PDTA_Remap, FALSE, TAG_END);
	snprintf(what, sizeof(what), "%s: picture datatype object (IoErr %ld)", file, (long)IoErr());
	check(what, o != NULL);
	if (!o)
		return;

	memset(&fi, 0, sizeof(fi));
	fb.MethodID = DTM_FRAMEBOX;
	fb.dtf_GInfo = NULL;
	fb.dtf_ContentsInfo = NULL;
	fb.dtf_FrameInfo = &fi;
	fb.dtf_SizeFrameInfo = sizeof(fi);
	fb.dtf_FrameFlags = 0;
	i = DoMethodA(o, (Msg)&fb);
	snprintf(what,
			 sizeof(what),
			 "%s: DTM_FRAMEBOX fills in FrameInfo alone (%d: %dx%dx%d)",
			 file,
			 i,
			 (int)fi.fri_Dimensions.Width,
			 (int)fi.fri_Dimensions.Height,
			 (int)fi.fri_Dimensions.Depth);
	check(what,
		  i && fi.fri_Dimensions.Width == 24 && fi.fri_Dimensions.Height == 24 && fi.fri_Dimensions.Depth == depth);

	GetDTAttrs(o, PDTA_BitMapHeader, (IPTR *)&bmh, TAG_END);
	snprintf(what, sizeof(what), "%s: bitmap header 24x24", file);
	check(what, bmh && bmh->bmh_Width == 24 && bmh->bmh_Height == 24);

	memset(argb, 0, sizeof(argb));
	i = DoMethod(o, PDTM_READPIXELARRAY, (IPTR)argb, PBPAFMT_ARGB, 24 * 4, 0, 0, 24, 24);
	snprintf(what, sizeof(what), "%s: PDTM_READPIXELARRAY in ARGB", file);
	check(what, i != 0);
	for (i = 0; i < count; i++)
	{
		const UBYTE *p = (const UBYTE *)&argb[expect[i].y * 24 + expect[i].x];
		int ok = abs(p[0] - expect[i].a) <= tolerance && abs(p[1] - expect[i].r) <= tolerance &&
				 abs(p[2] - expect[i].g) <= tolerance && abs(p[3] - expect[i].b) <= tolerance;

		snprintf(what,
				 sizeof(what),
				 "%s: pixel %d,%d is %02x%02x%02x%02x (expected %02x%02x%02x%02x)",
				 file,
				 expect[i].x,
				 expect[i].y,
				 p[0],
				 p[1],
				 p[2],
				 p[3],
				 expect[i].a,
				 expect[i].r,
				 expect[i].g,
				 expect[i].b);
		check(what, ok);
	}
	DisposeDTObject(o);
}

int main(void)
{
	/* the colours of pictures.py */
	static const struct pixel alpha[] = {
		{11, 11, 255, 220, 95, 30},	 /* opaque middle */
		{0, 0, 0, 220, 40, 30},		 /* transparent corner */
		{20, 11, 128, 220, 140, 30}, /* half transparent edge */
	};
	static const struct pixel gradient[] = {
		{0, 0, 255, 20, 60, 40},
		{23, 0, 255, 204, 60, 40},
		{12, 12, 255, 116, 60, 136},
		{23, 23, 255, 204, 60, 224},
	};
	const char *dir = getenv("PICTURES_DIR");

	if (!dir || !(DataTypesBase = OpenLibrary("datatypes.library", 0)))
	{
		printf("FAIL no PICTURES_DIR or datatypes.library\nresult: FAIL\n");
		return 20;
	}
	picture(dir, "alpha.png", 32, 0, alpha, 3);
	picture(dir, "rgb.png", 24, 0, gradient, 4);
	picture(dir, "photo.jpg", 24, 4, gradient, 4);
	CloseLibrary(DataTypesBase);
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed ? 10 : 0;
}
