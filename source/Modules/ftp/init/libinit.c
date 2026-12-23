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
struct CodesetsIFace *ICodesets = NULL;
#endif
#ifdef __amigaos3__
struct DosLibrary *__DOSBase = NULL;
struct WBStartup *_WBenchMsg = NULL;
#endif
struct Library *CodesetsBase = NULL;

static int libinit_extra_init(void)
{
#ifndef DOPUS_AXRT
	// codesets.library is optional; UTF-8 conversion degrades gracefully without it.
	// The library is re-entrant (uses internal semaphores for its conversion tables),
	// so opening it once here and using it from main/IPC/transfer tasks is safe.
	// On Linux the names are UTF-8 like those of the server, so none is converted.
	CodesetsBase = OpenLibrary("codesets.library", 6);
#endif
#ifdef __amigaos4__
	if (CodesetsBase)
		ICodesets = (struct CodesetsIFace *)GetInterface(CodesetsBase, "main", 1, NULL);
#endif

#ifdef __amigaos3__
	__DOSBase = DOSBase;
#endif
	return 0;
}

static void libinit_extra_cleanup(void)
{
	// close codesets.library
	if (CodesetsBase != NULL)
	{
#ifdef __amigaos4__
		if (ICodesets)
		{
			DropInterface((struct Interface *)ICodesets);
			ICodesets = NULL;
		}
#endif
		CloseLibrary((struct Library *)CodesetsBase);
		CodesetsBase = NULL;
	}
}
