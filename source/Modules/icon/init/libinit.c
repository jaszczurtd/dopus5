/***************************************************************************

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

Directory Opus 5 project: https://github.com/BlitterStudio/dopus5

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

***************************************************************************/

// The library frame of the modules, with the hooks it offers: ../../module_libinit.c
#define LIBINIT_EXTRA
#include "../../module_libinit.c"

#ifdef __amigaos4__
struct CyberGfxIFace *ICyberGfx = NULL;
struct NewIconIFace *INewIcon = NULL;
#endif

// Icon module keeps its own CyberGfxBase (not P96) because the MorphOS-only
// BltBitMapRastPortAlpha path in icon.c lives in cybergraphics.library;
// Picasso96 has no equivalent call.
struct Library *CyberGfxBase = NULL;
struct Library *NewIconBase = NULL;
struct WBStartup *_WBenchMsg = NULL;

static int libinit_extra_init(void)
{
#if defined(__MORPHOS__)
	// Needed for BltBitMapRastPortAlpha in icon.c; P96 has no equivalent.
	if ((CyberGfxBase = OpenLibrary("cybergraphics.library", 51)) == NULL)
		return 10;
#endif

	if (IconBase->lib_Version < 44)
	{
		NewIconBase = (struct Library *)OpenLibrary("newicon.library", 0);
#ifdef __amigaos4__
		if (NewIconBase)
			GETINTERFACE(INewIcon, NewIconBase);
#endif
	}
	return 0;
}

static void libinit_extra_cleanup(void)
{
	// close cybergraphics.library (MorphOS alpha-blit path in icon.c)
	if (CyberGfxBase != NULL)
	{
		DROPINTERFACE(ICyberGfx);
		CloseLibrary((struct Library *)CyberGfxBase);
		CyberGfxBase = NULL;
	}

	// close newicon.library
	if (NewIconBase != NULL)
	{
		DROPINTERFACE(INewIcon);
		CloseLibrary((struct Library *)NewIconBase);
		NewIconBase = NULL;
	}
}
