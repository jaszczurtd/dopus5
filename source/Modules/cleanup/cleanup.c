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

#include "cleanup.h"
#include "cleanup_paths.h"
#include <dopus/status_window.h>

#include <Program/position.h>
#include <Program/main_commands.h>

char *version = "$VER: cleanup.module 68.0 (3.10.98)";

// Size of a chunk if it holds a whole record, otherwise 0
static long cleanup_chunk_size(ULONG id, long size)
{
	long min_size;

	if (id == ID_POSI)
		min_size = sizeof(position_rec) - sizeof(struct Node);
	else if (id == ID_LOUT || id == ID_ICON)
		min_size = sizeof(leftout_record) - sizeof(struct Node);
	else
		return 0;

	return (size >= min_size && size < 0x7fff0000L) ? size : 0;
}

// Read a record, with an extra byte to end the name. 0 if it is of no use or if there
// is no memory for it, which clears ok
static struct Node *cleanup_read_record(APTR memory, APTR iff, ULONG id, BOOL *ok)
{
	struct Node *entry;
	long size;

	if (!(size = cleanup_chunk_size(id, IFFChunkSize(iff))))
		return 0;

	if (!(entry = AllocMemH(memory, (ULONG)size + sizeof(struct Node) + 1)))
	{
		*ok = 0;
		return 0;
	}

	if (IFFReadChunkBytes(iff, (APTR)(entry + 1), size) != size)
	{
		FreeMemH(entry);
		return 0;
	}

	((char *)(entry + 1))[size] = 0;
	return entry;
}

int LIBFUNC L_Module_Entry(REG(a0, struct List *files),
						   REG(a1, struct Screen *screen),
						   REG(a2, IPCData *ipc),
						   REG(a3, IPCData *main_ipc),
						   REG(d0, IPTR mod_id),
						   REG(d1, EXT_FUNC(func_callback)))
{
	OpusStatusWindow window;
	APTR memory;
	BOOL change = 0;

	// Open status window
	window = opus_status_open(GetString(locale, MSG_CLEANUP_TITLE),
							  GetString(locale, MSG_PLEASE_WAIT),
							  screen,
							  WINDOW_NO_CLOSE | WINDOW_NO_ACTIVATE);

	// Tell Opus to save positions out
	IPC_Command(main_ipc, MAINCMD_SAVE_POSITIONS, 0, 0, 0, REPLY_NO_PORT);

	// Allocate memory handle
	if ((memory = NewMemHandle(4096, 1024, MEMF_CLEAR)))
	{
		APTR iff;

		// Open position info file
		if ((iff = IFFOpen("DOpus5:System/position-info", IFF_READ, ID_OPUS)))
		{
			ULONG id;
			BOOL ok = 1;
			struct List list;

			// Initialise list
			NewList(&list);

			// Read file
			while (ok && (id = IFFNextChunk(iff, 0)))
			{
				struct Node *entry;

				// Valid chunk?
				if (!(entry = cleanup_read_record(memory, iff, id, &ok)))
					continue;

				// Set type and name pointer
				if (id == ID_POSI)
				{
					entry->ln_Type = PTYPE_POSITION;
					entry->ln_Name = ((position_rec *)entry)->name;
				}
				else if (id == ID_LOUT)
				{
					entry->ln_Type = PTYPE_LEFTOUT;
					entry->ln_Name = ((leftout_record *)entry)->name;
				}
				else if (id == ID_ICON)
				{
					entry->ln_Type = PTYPE_APPICON;
					entry->ln_Name = ((leftout_record *)entry)->name;
				}

				// Only check if a position or leftout
				if ((id == ID_POSI || id == ID_LOUT) &&
					cleanup_stale(entry->ln_Name, (id == ID_POSI) ? LDF_VOLUMES : LDF_DEVICES))
				{
					// Failed to find, free node
					FreeMemH(entry);
					entry = 0;
					change = 1;
				}

				// Add to list
				if (entry)
					AddTail(&list, entry);
			}

			// Close file
			IFFClose(iff);

			// No changes?
			if (!change)
				ok = 0;

			// Re-open file
			if (ok && (iff = IFFOpen("DOpus5:System/position-info", IFF_WRITE | IFF_SAFE, ID_OPUS)))
			{
				struct Node *node;

				// Go through entries
				for (node = list.lh_Head; node->ln_Succ; node = node->ln_Succ)
				{
					// Valid path, or AppIcon?
					if ((node->ln_Name && *node->ln_Name) || node->ln_Type == PTYPE_APPICON)
					{
						ULONG id = 0;
						short size = 0;

						// Position?
						if (node->ln_Type == PTYPE_POSITION)
						{
							// Get id and chunk size
							id = ID_POSI;
							size = sizeof(position_rec) - sizeof(struct Node);
						}

						// Left-out?
						else if (node->ln_Type == PTYPE_LEFTOUT)
						{
							// Get id and chunk size
							id = ID_LOUT;
							size = sizeof(leftout_record) - sizeof(struct Node);
						}

						// AppIcon?
						else if (node->ln_Type == PTYPE_APPICON)
						{
							// Get id and chunk size
							id = ID_ICON;
							size = sizeof(leftout_record) - sizeof(struct Node);
						}

						// Write chunk
						if (!(IFFWriteChunk(
								iff, (APTR)(node + 1), id, size + ((node->ln_Name) ? strlen(node->ln_Name) : 0))))
							break;
					}
				}

				// Close file
				IFFClose(iff);
			}
		}

		// Free memory
		FreeMemHandle(memory);
	}

	// Tell Opus to get new positions out
	if (change)
		IPC_Command(main_ipc, MAINCMD_LOAD_POSITIONS, 0, 0, 0, 0);

	// Close status window
	if (window)
		opus_status_close(window);
	return 1;
}
