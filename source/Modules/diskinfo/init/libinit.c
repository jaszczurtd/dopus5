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

#if defined(__amigaos3__) && defined(__libnix__)
// libnix will automatically open the math libs; use libnix' library base pointers instead
extern struct Library *MathIeeeSingBasBase;
extern struct Library *MathIeeeSingTransBase;
extern struct Library *MathIeeeDoubBasBase;
extern struct Library *MathIeeeDoubTransBase;
#endif

#if defined(__amigaos4__) || defined(__MORPHOS__) || defined(__AROS__)
struct Library *MathIeeeSingBasBase = NULL;
struct Library *MathIeeeSingTransBase = NULL;
struct Library *MathIeeeDoubBasBase = NULL;
struct Library *MathIeeeDoubTransBase = NULL;
#endif

static int libinit_extra_init(void)
{
	// libnix presets its library bases to -1, and the cleanup closes what is not NULL
	MathIeeeSingBasBase = MathIeeeSingTransBase = MathIeeeDoubBasBase = MathIeeeDoubTransBase = NULL;

	if ((MathIeeeSingBasBase = OpenLibrary("mathieeesingbas.library", 37)) &&
		(MathIeeeSingTransBase = OpenLibrary("mathieeesingtrans.library", 37)) &&
		(MathIeeeDoubBasBase = OpenLibrary("mathieeedoubbas.library", 37)) &&
		(MathIeeeDoubTransBase = OpenLibrary("mathieeedoubtrans.library", 37)))
		return 0;
	return 1;
}

static void libinit_extra_cleanup(void)
{
	if (MathIeeeSingBasBase != NULL)
	{
		CloseLibrary(MathIeeeSingBasBase);
		MathIeeeSingBasBase = NULL;
	}

	if (MathIeeeSingTransBase != NULL)
	{
		CloseLibrary(MathIeeeSingTransBase);
		MathIeeeSingTransBase = NULL;
	}

	if (MathIeeeDoubBasBase != NULL)
	{
		CloseLibrary(MathIeeeDoubBasBase);
		MathIeeeDoubBasBase = NULL;
	}

	if (MathIeeeDoubTransBase != NULL)
	{
		CloseLibrary(MathIeeeDoubTransBase);
		MathIeeeDoubTransBase = NULL;
	}
}
