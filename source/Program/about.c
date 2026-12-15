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

#include "dopus.h"
#include <stdio.h>
#include <proto/module.h>

// version_num is actually revision number & used elsewhere in the program
short version_num = PROG_REVISION;
char *version_string = "Magellan II  " STRI(PLATFORM);

char *_version_str = "\0$VER: DirectoryOpus " PROG_STRING;

// Show about requester
void show_about(struct Screen *screen, IPCData *ipc)
{
	// Copyright is split across three lines here because the full COPYRIGHT
	// macro (used verbatim for library/module $VER strings) no longer
	// fits inside the About window's fixed-width copyright area.
	static const char about_1[] = "(c) 1993-2012 Jonathan Potter & GP Software";
	static const char about_2[] = "(c) 2012-2015 DOpus 5 Open Source Team";
	static const char about_3[] = "(c) 2023-2026 Dimitris Panokostas";
#ifdef DOPUS_AXRT
	// The Linux port is called Linux Opus: the trademark licence of the APL
	// release keeps the name Directory Opus to Amiga-like systems
	static const char about_name[] = "Linux Opus";
	static const char about_url[] = "https://github.com/jaszczurtd/dopus5";
#else
	const char *about_name = dopus_name;
	static const char about_url[] = "https://github.com/BlitterStudio/dopus5";
#endif

	char buf[80], *buffer;
	struct Library *ModuleBase;
#ifdef __amigaos4__
	struct ModuleIFace *IModule;
#endif
	Att_List *list;
	Att_Node *node;

	// Create list of text
	if (!(list = Att_NewList(0)))
		return;

	// Build lines
	snprintf(buf, sizeof(buf), "%s %ld.%ld %s", about_name, (long)PROG_VERSION, (long)PROG_REVISION, version_string);
	Att_NewNode(list, buf, 2, 0);
	Att_NewNode(list, about_1, 2, 0);
	Att_NewNode(list, about_2, 2, 0);
	Att_NewNode(list, about_3, 2, 0);

	// Name of the translator
	Att_NewNode(list, GetString(&locale, MSG_TRANSLATION_BY_YOUR_NAME), 3, 0);

	Att_NewNode(list, "", 1, 0);
#ifdef DOPUS_AXRT
	// Author of the Linux port (ISO-8859-1 text has no n with acute)
	Att_NewNode(list, "Linux port: Marcin 'Jaszczur' Kielesinski", 1, 0);
	Att_NewNode(list, "Based on AxRuntime", 1, 0);
	Att_NewNode(list, "Build date: " DOPUSDATE "  |  Package version: " STRI(LINUX_OPUS_VERSION), 1, 0);
#else
	Att_NewNode(list, "Build date: " DOPUSDATE, 1, 0);
#endif
	Att_NewNode(list, "", 1, 0);

	// Link on site (upstream: https://github.com/BlitterStudio/dopus5)
	Att_NewNode(list, about_url, 1, 0);
	Att_NewNode(list, "", 0, 0);

	// Try for external about library
#ifdef __amigaos4__
	if (OpenLibIFace("DOpus5:Modules/about.module", (APTR)&ModuleBase, (APTR)&IModule, LIB_VERSION))
#else
	if ((ModuleBase = OpenLibrary("DOpus5:Modules/about.module", LIB_VERSION)))
#endif
	{
		short ret;

		// Show about
		ret = Module_Entry((struct List *)list, screen, ipc, &main_ipc, 0, 0);
#ifdef __amigaos4__
		DropInterface((struct Interface *)IModule);
#endif
		CloseLibrary(ModuleBase);

		// If it displayed ok, return
		if (ret)
		{
			Att_RemList(list, 0);
			return;
		}
	}

	// Allocate buffer
	if ((buffer = AllocVec(512, 0)))
	{
		// Clear buffer
		buffer[0] = 0;

		// Build about text
		for (node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
		{
			// Skip?
			if (node->data == 3)
				continue;

			// Add to string
			strcat(buffer, node->node.ln_Name);
			if (node->data > 0)
			{
				strcat(buffer, (node->data == 2) ? "\n\n" : "\n");
			}
		}

		// Display about text
		super_request_args(screen, buffer, SRF_SCREEN_PARENT | SRF_IPC, ipc, GetString(&locale, MSG_OKAY), 0);

		// Free buffer
		FreeVec(buffer);
	}

	// Free list
	Att_RemList(list, 0);
}
