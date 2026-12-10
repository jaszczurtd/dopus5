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

#ifdef __amigaos4__
struct CommoditiesIFace *ICommodities = NULL;
#endif
struct Library *CxBase = NULL;

static int libinit_extra_init(void)
{
	if ((CxBase = (APTR)OpenLibrary("commodities.library", 37)) != NULL && GETINTERFACE(ICommodities, CxBase))
		return 0;
	return 1;
}

static void libinit_extra_cleanup(void)
{
	// close commodities.library
	if (CxBase != NULL)
	{
		DROPINTERFACE(ICommodities);
		CloseLibrary((struct Library *)CxBase);
		CxBase = NULL;
	}
}
