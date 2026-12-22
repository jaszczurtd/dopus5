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
#endif

// Find a list of file changes for a path
FileChangeList *function_find_filechanges(FunctionHandle *handle,
										  FileChangeList *start,
										  char *path,
										  Lister *lister,
										  short *substr)
{
	FileChangeList *list;

	// Clear substring flag
	if (substr)
		*substr = 0;

	// Start at beginning?
	if (!start)
		start = (FileChangeList *)handle->filechange.lh_Head;
	else
		start = (FileChangeList *)start->node.ln_Succ;

	// Search list
	for (list = start; list->node.ln_Succ; list = (FileChangeList *)list->node.ln_Succ)
	{
		// Path to match?
		if (path && *path && *list->path)
		{
			// Match on path
			if (stricmp(path, list->path) == 0)
				return list;

			// Accept a sub-string?
			if (substr)
			{
				// Match on sub-string
				if (strnicmp(path, list->path, strlen(list->path)) == 0)
				{
					*substr = 1;
					return list;
				}
			}
		}

		// Match lister pointer
		else if (list->lister == lister)
			return list;
	}

	return NULL;
}

// Add a path to the file change list
FileChangeList *function_add_filechanges(FunctionHandle *handle, char *path, Lister *lister)
{
	FileChangeList *list;

	// Allocate new list
	if (!(list = AllocMemH(handle->memory, sizeof(FileChangeList) + strlen(path))))
		return NULL;

	// Initialise
	list->node.ln_Name = list->path;
	NewList((struct List *)&list->files);

	// Path supplied?
	if (path)
		strcpy(list->path, path);

	// Store lister pointer
	list->lister = lister;

	// Add to list
	AddTail(&handle->filechange, &list->node);

	return list;
}

// Allocate a FileChange structure
static FileChange *alloc_filechange(void *memhandle, BOOL network)
{
	FileChange *change;

#ifdef DOPUS_AXRT
	if (!(change = AllocMemH(memhandle, sizeof(FileChange) + 2 * FC_NAME_LEN)) ||
		!(change->fib = AllocDosObject(DOS_FIB, 0)))
#else
	if (!(change = AllocMemH(memhandle, sizeof(FileChange))) || !(change->fib = AllocDosObject(DOS_FIB, 0)))
#endif
	{
		if (change)
			FreeMemH(change);
		return NULL;
	}
#ifdef DOPUS_AXRT
	change->name = (char *)(change + 1);
	change->new_name = change->name + FC_NAME_LEN;
#endif

	if (network)
		change->network = AllocMemH(memhandle, sizeof(NetworkInfo));

	return change;
}

// Free a FileChange structure
static void free_filechange(FileChange *change)
{
	if (change)
	{
		if (change->node.ln_Type == FCTYPE_RENAME)
			FreeMemH(change->node.ln_Name);
		FreeDosObject(DOS_FIB, change->fib);
		FreeMemH(change->network);
		FreeMemH(change);
	}
}

// Add a file to lists
FileChange *function_filechange_addfile(FunctionHandle *handle,
										char *path,
										struct FileInfoBlock *info,
										NetworkInfo *network,
										Lister *lister,
										const char *name)
{
	FileChangeList *list;
	FileChange *change;

	// Find list for this path, add if not found
	if (!(list = function_find_filechanges(handle, 0, path, lister, 0)) &&
		!(list = function_add_filechanges(handle, path, lister)))
		return NULL;

	// Get new change entry
	if (!(change = alloc_filechange(handle->memory, network != NULL)))
		return NULL;

	// Network information?
	if (network && change->network)
	{
		// Copy it
		CopyMem((char *)network, (char *)change->network, sizeof(NetworkInfo));
	}

	// Set type
	change->node.ln_Type = FCTYPE_ADD;

	// Fill out entry
	CopyMem(info, change->fib, sizeof(struct FileInfoBlock));

	// Copy name
#ifdef DOPUS_AXRT
	if (name)
		stccpy(FC_NAME(change), (char *)name, FC_NAME_LEN);
	else
	{
		int match = linux_full_name(0, path, info->fib_FileName, 0, FC_NAME(change), FC_NAME_LEN);

		if (match < 0)
		{
			free_filechange(change);
			return NULL;
		}
		if (match == 0)
			stccpy(FC_NAME(change), info->fib_FileName, FC_NAME_LEN);
	}
#else
	(void)name;
#endif
	change->node.ln_Name = FC_NAME(change);

	// Add to end of list
	AddTail((struct List *)&list->files, &change->node);
	return change;
}

// Add a file to lists (from filename)
FileChange *function_filechange_loadfile(FunctionHandle *handle, char *path, char *name, short flags)
{
	char *buffer;
	BPTR lock;
	D_S(struct FileInfoBlock, fib)
	FileChange *change = NULL;
	short len;

	// Allocate buffer
	len = strlen(path) + strlen(name) + ((flags & FFLF_ICON) ? 7 : 2);
	if (!(buffer = AllocVec(len + 1, 0)))
		return NULL;

	// Build path name
	strcpy(buffer, path);
	AddPart(buffer, name, len);
	if (flags & FFLF_ICON && !isicon(name))
		strcat(buffer, ".info");

	// Deferred?
	if (flags & FFLF_DEFERRED)
	{
		// Initialise dummy fib
		stccpy(fib->fib_FileName, name, sizeof(fib->fib_FileName));
		fib->fib_Comment[0] = 0;

		// Add change
		if ((change = function_filechange_addfile(handle, path, fib, 0, 0, FilePart(buffer))))
		{
			// Set type
			change->node.ln_Type = FCTYPE_LOAD;
		}
	}

	// Lock file
	else if ((lock = Lock(buffer, ACCESS_READ)))
	{
		// Examine file
#ifdef USE_64BIT
		ExamineLock64(lock, (FileInfoBlock64 *)fib);
#else
		Examine(lock, fib);
#endif
		UnLock(lock);

		// Add to lister
		change = function_filechange_addfile(handle, path, fib, 0, 0, FilePart(buffer));
	}

	// Allowed to fail?
	else if (flags & FFLF_RELOAD)
	{
		// Add a delete command
		change = function_filechange_delfile(handle, path, FilePart(buffer), 0, 0);
	}

	// Free buffer
	FreeVec(buffer);

	return change;
}

// Add a file for reloading
void function_filechange_reloadfile(FunctionHandle *handle, char *path, char *name, short flags)
{
	FileChange *change;

	// Add change to load the file
	if (!(change = function_filechange_loadfile(handle, path, name, FFLF_RELOAD | flags)))
		return;

	// Change type
	if (change->node.ln_Type == FCTYPE_ADD)
		change->node.ln_Type = FCTYPE_RELOAD;
}

// Delete a file to lists
FileChange *function_filechange_delfile(FunctionHandle *handle, char *path, char *name, Lister *lister, BOOL tail)
{
	FileChangeList *list;
	FileChange *change;

	// Find list for this path, add if not found
	if (!(list = function_find_filechanges(handle, 0, path, lister, 0)) &&
		!(list = function_add_filechanges(handle, path, lister)))
		return NULL;

	// Get new change entry
	if (!(change = alloc_filechange(handle->memory, FALSE)))
		return NULL;

	// Set type
	change->node.ln_Type = FCTYPE_DEL;

	// Copy name
	stccpy(FC_NAME(change), name, FC_NAME_LEN);
	change->node.ln_Name = FC_NAME(change);

	// Add to start or end of list
	if (tail)
		AddTail((struct List *)&list->files, &change->node);
	else
		AddHead((struct List *)&list->files, &change->node);

	return change;
}

// Add a size update
FileChange *function_filechange_modify(FunctionHandle *handle, char *path, char *name, ...)
{
	FileChangeList *list;
	FileChange *change;
	va_list va;

	// Find list for this path, add if not found
	if (!(list = function_find_filechanges(handle, 0, path, 0, 0)) &&
		!(list = function_add_filechanges(handle, path, 0)))
		return NULL;

	// Get new change entry
	if (!(change = alloc_filechange(handle->memory, FALSE)))
		return NULL;

	// Copy name
	stccpy(FC_NAME(change), name, FC_NAME_LEN);
	change->node.ln_Name = FC_NAME(change);

	// Set type
	change->node.ln_Type = FCTYPE_MODIFY;

	// Go through tags
	va_start(va, name);

	for (;;)
	{
		size_t tagdata, tag = va_arg(va, size_t);

		if (tag == TAG_END)
			break;

		tagdata = va_arg(va, size_t);

		// Ignore?
		if (tag == TAG_IGNORE)
		{
			continue;
		}

		// Look at change
		switch (tag)
		{
		// 32 Bit Size
		case FM_Size:
			change->flags |= FMF_SIZE;
			//#warning What about the high 32-bits? Using FM_Size64 for 64 bit sizes
			SETFIBSIZE(change->fib, tagdata);
			break;

		// 64 Bit Size
		case FM_Size64:
			change->flags |= FMF_SIZE;
			SETFIBSIZE(change->fib, *(UQUAD *)tagdata);
			break;

		// Date
		case FM_Date:
			change->flags |= FMF_DATE;
			change->fib->fib_Date = *((struct DateStamp *)tagdata);
			break;

		// Protect
		case FM_Protect:
			change->flags |= FMF_PROTECT;
			change->fib->fib_Protection = tagdata;
			break;

		// Comment
		case FM_Comment:
			change->flags &= ~FMF_NAME;
			change->flags |= FMF_COMMENT;
			stccpy(change->fib->fib_Comment, (char *)tagdata, sizeof(change->fib->fib_Comment));
			break;

		// Name
		case FM_Name:
			change->flags &= ~FMF_COMMENT;
			change->flags |= FMF_NAME;
			stccpy(FC_NEWNAME(change), (char *)tagdata, FC_NEWNAME_LEN);
			break;
		}
	}

	va_end(va);

	// Add to list
	AddTail((struct List *)&list->files, &change->node);
	return change;
}

// Change a directory name
FileChange *function_filechange_rename(FunctionHandle *handle, char *path, char *name)
{
	FileChangeList *list;
	FileChange *change;

	// Keep the spelling of the source path, even if another change used
	// a path that differs only in case.
	if (!(list = function_add_filechanges(handle, path, 0)))
		return NULL;

	// Get new change entry
	if (!(change = alloc_filechange(handle->memory, FALSE)))
		return NULL;

	// A path can be longer than the name in a FileInfoBlock.
	change->node.ln_Type = FCTYPE_RENAME;
	if (!(change->node.ln_Name = AllocMemH(handle->memory, strlen(name) + 1)))
	{
		free_filechange(change);
		return NULL;
	}
	strcpy(change->node.ln_Name, name);

	// Add to list
	AddTail((struct List *)&list->files, &change->node);
	return change;
}

// Do file list changes
void function_filechange_do(FunctionHandle *handle, BOOL strip)
{
	IPCData *ipc;
	Lister *lister;

	// Commands without changes need no access to other tasks' buffers.
	if (IsListEmpty(&handle->filechange))
		return;

	// Lock lister list
	lock_listlock(&GUI->lister_list, FALSE);

	// Go through listers
	for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc->node.mln_Succ; ipc = (IPCData *)ipc->node.mln_Succ)
	{
		BackdropInfo *info;
		short side, side_count = 1, substr;
		BOOL dual;
		FileChangeList *list;

		// Get lister
		lister = IPCDATA(ipc);

		// Both panels of a dual lister take changes; this reads the panel
		// buffers and leaves the panel the lister shows alone
		if ((dual = lister_dual_one_window(lister)))
			side_count = LISTER_DUAL_SIDES;

		for (side = 0; side < side_count; side++)
		{
			BOOL show;
			ULONG ref_flags;
			DirEntry *show_file;
			DirBuffer *side_buffer;
			Lister *owner;

			show = FALSE;
			ref_flags = REFRESHF_SLIDERS | REFRESHF_ICONS | REFRESHF_STATUS;
			show_file = NULL;
			list = NULL;

			side_buffer = lister_dual_side_buffer(lister, side);
			owner = lister;
			if (dual)
			{
				DirBuffer *other_buffer = lister_dual_side_buffer(lister, side ^ 1);

				// A buffer shown in both panels takes its changes once
				if (side > 0 && side_buffer == other_buffer)
					continue;

				// Changes addressed to the lister itself belong to its active panel
				if (side != lister_dual_active_index(lister) && side_buffer != other_buffer)
					owner = 0;
			}

			// If lister has a custom buffer, skip it; a panel that has no path
			// (device list) only takes changes addressed to the lister
			if (side_buffer->buf_CustomHandler[0] || (!owner && !side_buffer->buf_Path[0]))
				continue;

			// Get backdrop pointer
			info = lister->backdrop_info;

			// Any changes for this path?
			while ((list = function_find_filechanges(handle, list, side_buffer->buf_Path, owner, &substr)))
			{
				FileChange *change;
				DirBuffer *buffer;
				long flags = SEMF_EXCLUSIVE;

			// Increment count in list if not a sub-string
			if (!substr)
				++list->count;

			// Get buffer pointer
			buffer = side_buffer;

			// If we don't actually own this lister, only attempt to lock the buffer
			if (lister->locker_ipc != handle->ipc)
				flags |= SEMF_ATTEMPT;

			// Lock this lister's buffer (if we can)
			if (GetSemaphore(&buffer->semaphore, flags, 0))
			{
				LISTER_PREVIEW_CHANGED(buffer);
				// Go through changes
				for (change = (FileChange *)list->files.mlh_Head; change->node.ln_Succ;
					 change = (FileChange *)change->node.ln_Succ)
				{
					BOOL del_ok = FALSE;

					// If this is a sub-string, all we can accept is a rename
					if (substr && change->node.ln_Type != FCTYPE_RENAME)
						continue;

					// Increment count in change
					++change->count;

					// Rename a directory
					if (change->node.ln_Type == FCTYPE_RENAME)
					{
						char *new_path = change->node.ln_Name;
						int renamed =
							strreplace(buffer->buf_Path, sizeof(buffer->buf_Path), list->path, new_path, TRUE);
						char *old_colon = strchr(list->path, ':');
						char *new_colon = strchr(new_path, ':');
						char *expanded_colon = strchr(buffer->buf_ExpandedPath, ':');

						if (renamed > 0 && old_colon && new_colon && expanded_colon)
						{
							char *expanded = expanded_colon + 1;

							if (strreplace(expanded,
										   sizeof(buffer->buf_ExpandedPath) - (expanded - buffer->buf_ExpandedPath),
										   old_colon + 1,
										   new_colon + 1,
										   TRUE) < 0)
								renamed = -1;
						}

						if (renamed < 0)
						{
							// This directory can no longer be addressed by the buffer.
							buffer->buf_Path[0] = 0;
							buffer->buf_ExpandedPath[0] = 0;
							buffer->buf_ObjectName[0] = 0;
							buffer->flags &= ~DWF_VALID;
							ref_flags |=
								REFRESHF_PATH | REFRESHF_UPDATE_NAME | REFRESHF_CLEAR_ICONS | REFRESHF_INVALID_PATH;
							show_file = NULL;
							show = TRUE;
							break;
						}
						else if (renamed > 0)
						{
							// Is buffer actually showing the path that changed?
							size_t len = strlen(new_path);

							if (stricmp(buffer->buf_Path, new_path) == 0 ||
								(strnicmp(buffer->buf_Path, new_path, len) == 0 &&
								 strcmp(buffer->buf_Path + len, "/") == 0))
							{
								stccpy(buffer->buf_ObjectName, FilePart(new_path), GUI->def_filename_length);
								ref_flags |= REFRESHF_UPDATE_NAME;
							}

							// Refresh path field
							ref_flags |= REFRESHF_NAME | REFRESHF_PATH;

							// Set show flag
							show = TRUE;
						}

						// Can only be this for a sub-string
						continue;
					}

					// Load a new file?
					if (change->node.ln_Type == FCTYPE_LOAD)
					{
						char buf[512];
						BPTR lock;

						// Build path
						strncpy(buf, buffer->buf_Path, 512);
						// Try to lock file
						if (AddPart(buf, FC_NAME(change), sizeof(buf)) && (lock = Lock(buf, ACCESS_READ)))
						{
							// Get info
#ifdef USE_64BIT
							ExamineLock64(lock, (FileInfoBlock64 *)change->fib);
#else
							Examine(lock, change->fib);
#endif
							UnLock(lock);

							// Change type to reload
							change->node.ln_Type = FCTYPE_RELOAD;
						}
					}

					// Modify something
					if (change->node.ln_Type == FCTYPE_MODIFY)
					{
						DirEntry *entry;

						// Find entry in buffer
						if ((entry =
								 find_entry(&buffer->entry_list, FC_NAME(change), 0, buffer->more_flags & DWF_CASE)) ||
							(entry =
								 find_entry(&buffer->reject_list, FC_NAME(change), 0, buffer->more_flags & DWF_CASE)))
						{
							// Modify size?
							if (change->flags & FMF_SIZE)
							{
								// Has size changed?
								if (entry->de_Size != GETFIBSIZE(change->fib) || entry->de_Flags & ENTF_NO_SIZE)
								{
									// Clear size out
									buffer->buf_TotalBytes[0] -= entry->de_Size;

									// Set new size
									entry->de_Size = GETFIBSIZE(change->fib);
									buffer->buf_TotalBytes[0] += entry->de_Size;

									// Clear 'no size' flag
									entry->de_Flags &= ~ENTF_NO_SIZE;
									show = TRUE;
								}
							}

							// Modify date?
							if (change->flags & FMF_DATE)
							{
								// Has date changed?
								if (CompareDates(&entry->de_Date, &change->fib->fib_Date) != 0)
								{
									// Store new date
									entry->de_Date = change->fib->fib_Date;

									// Get new date string
									date_build_string(&entry->de_Date, entry->de_DateBuf, 1);
									show = TRUE;
								}
							}

							// Protection
							if (change->flags & FMF_PROTECT)
							{
								// Has protection changed?
								if (entry->de_Protection != change->fib->fib_Protection)
								{
									// Store new protection
									entry->de_Protection = change->fib->fib_Protection;

									// Get new protection string
									protect_get_string(entry->de_Protection, entry->de_ProtBuf);
									show = TRUE;
								}
							}

							// Comment?
							if (change->flags & FMF_COMMENT)
							{
								// Store new comment
								direntry_add_string(buffer, entry, DE_Comment, change->fib->fib_Comment);
								show = TRUE;
							}

							// Name
							else if (change->flags & FMF_NAME)
							{
								// Has name changed?
								if (strcmp(entry->de_Node.dn_Name, FC_NEWNAME(change)) != 0)
								{
									// Store new name
									stccpy(entry->de_Node.dn_Name, FC_NEWNAME(change), entry->de_NameLen);
									show = TRUE;
								}
							}
						}
					}

					// Delete a file
					else if (change->node.ln_Type & FCTYPE_DEL)
					{
						DirEntry *entry;

						// Find entry in buffer
						if ((entry =
								 find_entry(&buffer->entry_list, FC_NAME(change), 0, buffer->more_flags & DWF_CASE)) ||
							(entry =
								 find_entry(&buffer->reject_list, FC_NAME(change), 0, buffer->more_flags & DWF_CASE)))
						{
							BackdropObject *object;
							char *ptr;

							// Icon filename?
							if ((ptr = isicon(FC_NAME(change))))
								*ptr = 0;

							// Lock icon list
							if (GetSemaphore(&info->objects.lock, flags, 0))
							{
								// Is there an icon for this file?
								if ((object = (BackdropObject *)FindNameI(&info->objects.list, FC_NAME(change))))
								{
									// Delete if a fake icon, or if not, because we removed the .info
									if (object->flags & BDOF_FAKE_ICON || ptr)
									{
										// Erase object (if in icon mode)
										if (lister->flags & LISTERF_VIEW_ICONS)
											backdrop_render_object(info, object, BRENDERF_CLEAR | BRENDERF_CLIP);

										// Remove object
										backdrop_remove_object(info, object);
									}
								}

								// Unlock the icon list
								FreeSemaphore(&info->objects.lock);
							}

							// Restore filename
							if (ptr)
								*ptr = '.';

							// Remove file from buffer
							removefile(buffer, entry);

							// Flag to refresh
							show = TRUE;
							del_ok = TRUE;
						}
					}

					// Add a file?
					if (change->node.ln_Type & FCTYPE_ADD)
					{
						DirEntry *entry;

						// If this is a reload, only add if we deleted the existing one
						if (change->node.ln_Type == FCTYPE_RELOAD && !del_ok)
							continue;

						// Create an entry
#ifdef DOPUS_AXRT
						// (with the whole name of the change)
						if ((entry = create_file_entry_fib_named(
								 buffer, 0, change->fib, FC_NAME(change), 0, 0, 0, change->network)))
#else
						if ((entry = create_file_entry_fib(buffer, 0, change->fib, 0, 0, 0, change->network)))
#endif
						{
							// Want to select it?
							if (change->node.ln_Pri & FCF_SELECT)
							{
								// Only do this if lister is locked by us
								if (lister->locker_ipc == handle->ipc)
								{
									// Mark as selected
									entry->de_Flags |= ENTF_SELECTED;
								}
							}

							// Add entry to buffer
							if (add_file_entry(buffer, entry, 0))
							{
								// Flag to refresh
								show = TRUE;

								// Want to show it?
								if (change->node.ln_Pri & FCF_SHOW)
								{
									// Save pointer to entry
									show_file = entry;
								}
							}
						}
					}
				}

				// Unlock the buffer
				FreeSemaphore(&buffer->semaphore);
			}

			if (ref_flags & REFRESHF_INVALID_PATH)
				break;
		}

			// Need to refresh?
			if (show)
			{
				// Need icons?
				if ((lister->flags & LISTERF_VIEW_ICONS) && !(ref_flags & REFRESHF_INVALID_PATH))
				{
					// Get icons
					IPC_Command(lister->ipc, LISTER_GET_ICON, 0, 0, 0, 0);
				}

				// Refresh the panel now if this function does not own the lister;
				// it owns only the panels in its paths, so dual panels refresh here
				if (dual || lister->locker_ipc != handle->ipc || !handle->ipc || (ref_flags & REFRESHF_INVALID_PATH))
				{
					// Refresh lister
					IPC_Command(lister->ipc,
								LISTER_REFRESH_WINDOW,
								ref_flags | REFRESHF_DATESTAMP,
								(APTR)(IPTR)((dual) ? side + 1 : 0),
								0,
								0);
				}

				// File to show? Its entry is only safe while this function owns the lister
				if (show_file && lister->locker_ipc == handle->ipc && handle->ipc)
				{
					// Tell lister to show this entry
					IPC_Command(lister->ipc, LISTER_FIND_ENTRY, (dual) ? side + 1 : 0, show_file, 0, 0);
				}

				// Fix icon selection count (for icon action mode)
				if (lister->flags & LISTERF_ICON_ACTION)
					backdrop_fix_count(lister->backdrop_info, 0);
			}
		}
	}

	// Unlock lister list
	unlock_listlock(&GUI->lister_list);

	// Strip used changes?
	if (strip)
	{
		FileChangeList *list, *nextlist;

		// Go through lists
		for (list = (FileChangeList *)handle->filechange.lh_Head; list->node.ln_Succ; list = nextlist)
		{
			FileChange *change, *next;

			// Cache next list
			nextlist = (FileChangeList *)list->node.ln_Succ;

			// Go through changes
			for (change = (FileChange *)list->files.mlh_Head; change->node.ln_Succ; change = next)
			{
				// Cache next
				next = (FileChange *)change->node.ln_Succ;

				// Does change count match list count?
				if (list->count == 0 || change->count >= list->count)
				{
					// Remove and free this change
					Remove((struct Node *)change);
					free_filechange(change);
				}

				// Reset change count to 0
				else
					change->count = 0;
			}

			// Is list empty now?
			if (list->count == 0 || (IsListEmpty((struct List *)&list->files)))
			{
				// Remove and free this list
				Remove((struct Node *)list);
				FreeMemH(list);
			}

			// Reset list count to 0
			else
				list->count = 0;
		}
	}
}

// Free all file changes of a handle (before its memory goes)
void function_filechange_free(FunctionHandle *handle)
{
	FileChangeList *list;
	FileChange *change;

	while ((list = (FileChangeList *)RemHead(&handle->filechange)))
	{
		while ((change = (FileChange *)RemHead((struct List *)&list->files)))
			free_filechange(change);
		FreeMemH(list);
	}
}
