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
#ifdef DOPUS_AXRT
	#include "linux_launch.h"
	#include <dopus/linux_permissions.h>
#endif
#include <proto/module.h>

static LONG printdir_write(APTR file, const char *data, LONG size)
{
	LONG error;

	if (size < 0)
		size = strlen(data);
	if (WriteBuf(file, data, size) == size)
		return 0;
	error = IoErr();
	return error ? error : ERROR_DISK_FULL;
}

// PRINTDIR internal function
DOPUS_FUNC(function_printdir)
{
	PathNode *path;
	Lister *lister;
	BPTR lock;
	APTR outfile;
	LONG listing_error;
#ifndef DOPUS_AXRT
	struct Library *ModuleBase;
	#ifdef __amigaos4__
	struct ModuleIFace *IModule;
	#endif
#endif

	// Get source path
	if (!(path = function_path_current(&handle->source_paths)))
		return 0;

	// Open temporary output file
	lsprintf(handle->work_buffer + 800, "t:dopus-tmp.%lx", handle);
	if (!(outfile = OpenBuf(handle->work_buffer + 800, MODE_NEWFILE, 1024)))
		return 0;

	// Output path
	listing_error = printdir_write(outfile, path->path, -1);
	if (!listing_error)
		listing_error = printdir_write(outfile, "\n\n", 2);

	// Valid lister?
	if (!listing_error && (lister = path->lister))
	{
		DirBuffer *buffer;
		DirEntry *entry;
		char *line = handle->work_buffer;
		size_t capacity = MAXDISPLAYLENGTH;

		// Lock lister buffer
		buffer_lock((buffer = function_path_buffer(path)), FALSE);

#ifdef DOPUS_AXRT
		// Leave room for the configured columns and a full filename even
		// when the Name column is drawn narrow or follows wider columns.
		for (int i = 0; i < DISPLAY_LAST; i++)
		{
			int column = buffer->buf_ListFormat.display_pos[i];

			if (column < 0 || column >= DISPLAY_LAST)
				break;
			if (buffer->buf_FieldWidth[column] > 0)
				capacity += buffer->buf_FieldWidth[column];
		}
		line = AllocVec(capacity, MEMF_ANY);
		if (!line)
			listing_error = ERROR_NO_FREE_STORE;
#endif

		// Go through buffer
		for (entry = (DirEntry *)buffer->entry_list.mlh_Head; !listing_error && entry->de_Node.dn_Succ;
			 entry = (DirEntry *)entry->de_Node.dn_Succ)
		{
			size_t len;

			// Build display string for this entry, in the captured panel's layout
			builddisplaystring(entry, line, capacity, lister, buffer, -1);

			// Strip column padding from the end of a printed line
			for (len = strlen(line); len && line[len - 1] == ' '; len--)
				;

			// Output to temporary file
			listing_error = printdir_write(outfile, line, len);
			if (!listing_error)
				listing_error = printdir_write(outfile, "\n", 1);
		}
#ifdef DOPUS_AXRT
		FreeVec(line);
#endif

		// Unlock buffer
		buffer_unlock(buffer);
	}

	// Otherwise, lock directory
	else if (!listing_error && (lock = Lock(path->path, ACCESS_READ)))
	{
		// Examine directory
		if (!Examine(lock, handle->s_info))
			listing_error = IoErr();

		// Go through directory
		while (!listing_error && ExNext(lock, handle->s_info))
		{
			const char *name = handle->s_info->fib_FileName;
#ifdef DOPUS_AXRT
			char full[MAX_FILENAME_LEN];
			int match = linux_full_name(lock, path->path, name, handle->s_info->fib_DiskKey, full, sizeof(full));

			if (match < 0)
			{
				listing_error = ERROR_OBJECT_NOT_FOUND;
				break;
			}
			if (match > 0)
				name = full;
#endif

			// Get size
			if (handle->s_info->fib_DirEntryType < 0)
			{
				if (handle->s_info->fib_Size > 0)
					lsprintf(handle->temp_buffer, "%ld", handle->s_info->fib_Size);
				else
					strcpy(handle->temp_buffer, GetString(&locale, MSG_EMPTY));
			}
			else
				strcpy(handle->temp_buffer, "<dir>");

			// Get protection and date strings
#ifdef DOPUS_AXRT
			linux_permissions(handle->temp_buffer + 20, linux_mode(handle->s_info->fib_Protection, handle->s_info));
#else
			protect_get_string(handle->s_info->fib_Protection, handle->temp_buffer + 20);
#endif
			date_build_string(&handle->s_info->fib_Date, handle->temp_buffer + 40, 1);

			// Build output string for this file
			lsprintf(handle->work_buffer,
					 "%-24s%8s %8s %s\n",
#ifdef __AROS__
					 name,
#else
					 (IPTR)name,
#endif
					 handle->temp_buffer,
					 handle->temp_buffer + 20,
					 handle->temp_buffer + 40);

			// Write output
			listing_error = printdir_write(outfile, handle->work_buffer, -1);

			// Comment?
			if (!listing_error && handle->s_info->fib_Comment[0])
			{
				listing_error = printdir_write(outfile, ": ", 2);
				if (!listing_error)
					listing_error = printdir_write(outfile, handle->s_info->fib_Comment, -1);
				if (!listing_error)
					listing_error = printdir_write(outfile, "\n", 1);
			}
		}
		if (!listing_error && IoErr() != ERROR_NO_MORE_ENTRIES)
			listing_error = IoErr();

		// Unlock directory
		UnLock(lock);
	}
	else if (!listing_error)
		listing_error = IoErr();

	// Close output file
	if (CloseBuf(outfile) < 0 && !listing_error)
		listing_error = ERROR_DISK_FULL;
	if (listing_error)
	{
		function_error_text(handle, listing_error);
		DeleteFile(handle->work_buffer + 800);
		return 0;
	}

#ifdef DOPUS_AXRT
	// Linux: the printing program of the desktop takes the listing
	BOOL printed = linux_print(handle->work_buffer + 800);
	DeleteFile(handle->work_buffer + 800);
	return printed;
#else

	// Open print module
	if ((ModuleBase = OpenModule("print.module"))
	#ifdef __amigaos4__
		&& (IModule = (struct ModuleIFace *)GetInterface(ModuleBase, "main", 1, NULL))
	#endif
	)
	{
		struct List list;
		struct Node node;

		// Initialise fake list
		NewList(&list);
		node.ln_Name = handle->work_buffer + 800;
		AddTail(&list, &node);

		// Print file
		Module_Entry(&list, GUI->screen_pointer, handle->ipc, &main_ipc, 0, 0);

// Close print module
	#ifdef __amigaos4__
		DropInterface((struct Interface *)IModule);
	#endif
		CloseLibrary(ModuleBase);
	}
	else
		CloseLibrary(ModuleBase);  // In case libray opens and interface doesn't

	// Delete temporary file
	DeleteFile(handle->work_buffer + 800);
	return 1;
#endif
}
