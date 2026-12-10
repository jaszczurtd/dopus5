/*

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

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

// The library frame of the modules, with the hooks it offers: ../../module_libinit.c
#define LIBINIT_EXTRA
#include "../../module_libinit.c"

#ifdef __MORPHOS__
struct Library *TimerBase = NULL;
#else
struct Device *TimerBase = NULL;
#endif

struct xadMasterBase *xadMasterBase = NULL;

#ifdef __amigaos4__
struct XadMasterIFace *IXadMaster = NULL;
#endif

static int libinit_extra_init(void)
{
	if (!(xadMasterBase = (struct xadMasterBase *)OpenLibrary(XADNAME, 7)))
	{
		D(bug("can't open xadmaster.library\n"));
		return 1;
	}

#ifdef __amigaos4__
	// Leave xadMasterBase set; libinit_extra_cleanup() closes it.
	if (!(IXadMaster = (struct XadMasterIFace *)GetInterface((struct Library *)xadMasterBase, "main", 1, NULL)))
		return (10);
#endif
	return 0;
}

static void libinit_extra_cleanup(void)
{
#ifdef __amigaos4__
	DropInterface((struct Interface *)IXadMaster);
	IXadMaster = NULL;
#endif
	CloseLibrary((struct Library *)xadMasterBase);
	xadMasterBase = NULL;
}
