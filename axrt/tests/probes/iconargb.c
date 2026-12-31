/* AxRuntime probe: an icon with ARGB images saved in the AOS form and read
   back (PutDiskObject, GetDiskObject) gives the same pixels, for a small
   image and for a 256x256 image whose compressed data is over 64 KiB. An
   icon.library that writes the address of the image instead of its pixels,
   or reads only 16 bits of the compressed size, gives other pixels or none.
   GetDiskObject() of an empty name returns, as for a lister of an FTP server
   that closes at "/".
   META_DIR: a directory to write the icons to. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <workbench/icon.h>
#include <workbench/workbench.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// fill: size x size ARGB pixels; noise does not compress
static ULONG *fill(ULONG size, ULONG seed, BOOL noise)
{
	ULONG *argb = AllocVec(size * size * 4, MEMF_ANY), i;

	for (i = 0; argb && i < size * size; i++)
	{
		seed = seed * 1103515245 + 12345;
		argb[i] = noise ? seed : 0xff000000 | (i % size) << 16 | (i / size) << 8 | seed >> 24;
	}
	return argb;
}

// round_trip: saves an icon with the two images and checks them read back
static int round_trip(const char *dir, ULONG size, BOOL noise)
{
	struct DiskObject *base = GetDefDiskObject(WBDISK), *icon = NULL, *back = NULL;
	ULONG *one = fill(size, 1, noise), *two = fill(size, 2, noise);
	ULONG *got1 = NULL, *got2 = NULL, w = 0, h = 0;
	char path[512];
	int ok = 0, same1, same2;

	snprintf(path, sizeof(path), "%s/argb-%lu%s", dir, (unsigned long)size, noise ? "-noise" : "");
	if (base && one && two && (icon = DupDiskObject(base, TAG_END)))
	{
		IconControl(icon,
					ICONCTRLA_SetImageData1,
					(IPTR)NULL,
					ICONCTRLA_SetImageData2,
					(IPTR)NULL,
					ICONCTRLA_SetWidth,
					size,
					ICONCTRLA_SetHeight,
					size,
					ICONCTRLA_SetARGBImageData1,
					(IPTR)one,
					ICONCTRLA_SetARGBImageData2,
					(IPTR)two,
					TAG_END);
		icon->do_Gadget.Width = size;
		icon->do_Gadget.Height = size;
		if (!PutDiskObject((STRPTR)path, icon))
			printf("%s: PutDiskObject failed (%ld)\n", path, (long)IoErr());
		else if (!(back = GetDiskObject((STRPTR)path)))
			printf("%s: GetDiskObject failed (%ld)\n", path, (long)IoErr());
		else
		{
			IconControl(back,
						ICONCTRLA_GetARGBImageData1,
						(IPTR)&got1,
						ICONCTRLA_GetARGBImageData2,
						(IPTR)&got2,
						ICONCTRLA_GetWidth,
						(IPTR)&w,
						ICONCTRLA_GetHeight,
						(IPTR)&h,
						TAG_END);
			same1 = w == size && h == size && got1 && !memcmp(got1, one, size * size * 4);
			same2 = w == size && h == size && got2 && !memcmp(got2, two, size * size * 4);
			ok = same1 && same2;
			printf("%s: %lux%lu, image 1 %s, image 2 %s\n",
				   path,
				   (unsigned long)w,
				   (unsigned long)h,
				   same1  ? "same"
				   : got1 ? "other"
						  : "missing",
				   same2  ? "same"
				   : got2 ? "other"
						  : "missing");
		}
	}
	if (back)
		FreeDiskObject(back);
	if (icon)
		FreeDiskObject(icon);
	if (base)
		FreeDiskObject(base);
	FreeVec(one);
	FreeVec(two);
	return ok;
}

int main(void)
{
	const char *dir = getenv("META_DIR");
	int ok;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!dir)
		return 20;
	ok = round_trip(dir, 48, FALSE);
	ok = round_trip(dir, 256, TRUE) && ok;
	FreeDiskObject(GetDiskObject(""));
	puts("PASS an empty name");
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 10;
}
