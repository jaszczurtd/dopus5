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
// configopus.library: its own function vector and catalog, no module_info
#define libvector                                                                                    \
	LFUNC_FAS(L_Config_Settings)                                                                     \
	LFUNC_FA_(L_Config_Environment)                                                                  \
	, LibNull LFUNC_FA_(L_Config_Buttons) LFUNC_FA_(L_ConvertConfig) LFUNC_FA_(L_Config_Filetypes)   \
		  LFUNC_FA_(L_Config_ListerButtons) LFUNC_FA_(L_Config_Menu) LFUNC_FA_(L_Config_Menus)       \
			  LFUNC_FA_(L_EditFiletype) LFUNC_FA_(L_Config_EditFunction) LFUNC_FA_(L_ShowPaletteBox) \
				  LFUNC_FA_(L_FunctionExportASCII)
#define LIBINIT_CATALOG "configopus.catalog"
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
	// locale data of string_data.c; UserLibCleanup() frees locale next
	if (locale)
		free_locale_data(locale);

	// close commodities.library
	if (CxBase != NULL)
	{
		DROPINTERFACE(ICommodities);
		CloseLibrary((struct Library *)CxBase);
		CxBase = NULL;
	}
}
