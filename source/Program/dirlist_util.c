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

// Get an entry
DirEntry *get_entry(struct MinList *list, BOOL selected, short type)
{
	DirEntry *entry;

	// Valid list?
	if (list)
	{
		// Go through list
		for (entry = (DirEntry *)list->mlh_Head; entry->de_Node.dn_Succ; entry = (DirEntry *)entry->de_Node.dn_Succ)
		{
			// See if entry matches selection requirements
			if (!selected || (entry->de_Flags & ENTF_SELECTED))
			{
				// See if entry matches type requirements
				if (type == ENTRY_ANYTHING || (type == 0 && entry->de_Node.dn_Type == 0) ||
					(type < 0 && entry->de_Node.dn_Type < 0) || (type > 0 && entry->de_Node.dn_Type > 0))
				{
					// Return entry
					return entry;
				}
			}
		}
	}

	// Not found
	return 0;
}

// Return first selected file
DirEntry *checktot(DirBuffer *list)
{
	return get_entry(&list->entry_list, 1, ENTRY_FILE);
}

// Return first selected directory
DirEntry *checkdirtot(DirBuffer *list)
{
	return get_entry(&list->entry_list, 1, ENTRY_DIRECTORY);
}

// Return first selected device
DirEntry *checkdevtot(DirBuffer *list)
{
	return get_entry(&list->entry_list, 1, ENTRY_DEVICE);
}

// First selected file/directory
DirEntry *checkalltot(DirBuffer *list)
{
	DirEntry *entry;

	// Valid list?
	if (!list)
		return 0;

	// Go through list
	for (entry = (DirEntry *)list->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		// Selected file/directory?
		if (entry->de_Flags & ENTF_SELECTED && entry->de_Node.dn_Type != ENTRY_DEVICE)
			return entry;
	}

	return 0;
}

// Find an entry in a list
DirEntry *find_entry(struct MinList *list, char *name, long *offset, short case_sens)
{
	DirEntry *entry = 0;

	// Valid list?
	if (list && !(IsListEmpty((struct List *)list)))
	{
		char *icon_name = 0;

		// Look for icon?
		if (case_sens & FINDENTRY_ICON)
		{
			// Don't already have .info?
			if (!isicon(name))
			{
				// Allocate icon name
				if ((icon_name = AllocVec(strlen(name) + 6, 0)))
				{
					// Get name
					strcpy(icon_name, name);

					// Add .info suffix
					strcat(icon_name, ".info");

					// Use as new name pointer
					name = icon_name;
				}
			}
		}

		// Zero offset
		if (offset)
			*offset = 0;

		// Go through list
		for (entry = (DirEntry *)list->mlh_Head; entry->de_Node.dn_Succ; entry = (DirEntry *)entry->de_Node.dn_Succ)
		{
			// See if name matches
			if (case_sens & DWF_CASE)
			{
				if (strcmp(name, entry->de_Node.dn_Name) == 0)
					break;
			}
			else if (stricmp(name, entry->de_Node.dn_Name) == 0)
				break;

			// Increment offset
			if (offset)
				++(*offset);
		}

		// Invalid?
		if (!entry->de_Node.dn_Succ)
			entry = 0;

		// Free icon name
		if (icon_name)
			FreeVec(icon_name);
	}

	// Return entry
	return entry;
}

// Find an entry's offset in a list
long find_entry_offset(struct MinList *list, DirEntry *find)
{
	DirEntry *entry;
	long offset;

	// Valid list?
	if (!list || IsListEmpty((struct List *)list))
		return -1;

	// Go through list
	for (entry = (DirEntry *)list->mlh_Head, offset = 0; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, offset++)
	{
		// Is this the entry?
		if (entry == find)
			return offset;
	}

	// Not found
	return -1;
}

// Rows of an entry in the text view of a lister
short lister_entry_lines(DirEntry *entry)
{
#ifdef DOPUS_AXRT
	if (entry && entry->de_Lines > 1)
		return entry->de_Lines;
#endif
	return 1;
}

// Rows of all entries of a buffer
long lister_total_lines(DirBuffer *buffer)
{
#ifdef DOPUS_AXRT
	return buffer->buf_TotalLines;
#else
	return buffer->buf_TotalEntries[0];
#endif
}

#ifdef DOPUS_AXRT
// Every entry one row: rows are entries (the common case, as fast as before)
static BOOL lister_lines_are_entries(DirBuffer *buffer)
{
	return buffer->buf_TotalLines == buffer->buf_TotalEntries[0];
}
#endif

// The entry at a row of the text view; sub (optional) gets the row within the
// entry, index (optional) the entry's index in the list
DirEntry *lister_entry_at_line(DirBuffer *buffer, long line, short *sub, long *index)
{
	if (sub)
		*sub = 0;
	if (index)
		*index = line;
	if (line < 0)
		return 0;

#ifdef DOPUS_AXRT
	if (!lister_lines_are_entries(buffer))
	{
		DirEntry *entry;
		long first = 0, count = 0;

		for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
			 entry = (DirEntry *)entry->de_Node.dn_Succ, count++)
		{
			short lines = lister_entry_lines(entry);

			if (line < first + lines)
			{
				if (sub)
					*sub = (short)(line - first);
				if (index)
					*index = count;
				return entry;
			}
			first += lines;
		}
		if (index)
			*index = count;
		return 0;
	}
#endif
	return get_entry_ord(&buffer->entry_list, line);
}

// The first row of an entry (-1: not in the list)
long lister_line_of_entry(DirBuffer *buffer, DirEntry *find)
{
#ifdef DOPUS_AXRT
	if (find && !lister_lines_are_entries(buffer))
	{
		DirEntry *entry;
		long line = 0;

		for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
			 entry = (DirEntry *)entry->de_Node.dn_Succ)
		{
			if (entry == find)
				return line;
			line += lister_entry_lines(entry);
		}
		return -1;
	}
#endif
	return find_entry_offset(&buffer->entry_list, find);
}

// The first row of the entry with an index
long lister_line_of_index(DirBuffer *buffer, long index)
{
#ifdef DOPUS_AXRT
	if (index > 0 && !lister_lines_are_entries(buffer))
	{
		DirEntry *entry;
		long line = 0, count = 0;

		for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ && count < index;
			 entry = (DirEntry *)entry->de_Node.dn_Succ, count++)
			line += lister_entry_lines(entry);
		return line;
	}
#endif
	return index;
}

// Get an ordinal number in a list
DirEntry *get_entry_ord(struct MinList *list, long offset)
{
	DirEntry *entry;

	// Valid list or offset?
	if (offset < 0)
		return 0;

	// Get ordinal number in list
	for (entry = (DirEntry *)list->mlh_Head; offset > 0 && entry->de_Node.dn_Succ;
		 offset--, entry = (DirEntry *)entry->de_Node.dn_Succ)
		;

	// Return entry
	if (entry->de_Node.dn_Succ)
		return entry;
	return 0;
}

// See if a list contains "user-custom" entries
BOOL list_is_custom(DirBuffer *buffer)
{
	// Valid buffer?
	if (!buffer || (IsListEmpty((struct List *)&buffer->entry_list)))
		return 0;

	// Device list entry? (The Trash view starts with the row of a section)
	if (((DirEntry *)buffer->entry_list.mlh_Head)->de_Node.dn_Type == ENTRY_DEVICE
#ifdef DOPUS_AXRT
		&& !(buffer->more_flags & DWF_TRASH)
#endif
	)
		return 1;

	// Normal entry
	return 0;
}

// Read parent/root of a window
// Called from the LISTER PROCESS
void do_parent_root(Lister *lister, char *path)
{
	// Read directory
	read_directory(lister, path, GETDIRF_CANMOVEEMPTY | GETDIRF_CANCHECKBUFS);
}
