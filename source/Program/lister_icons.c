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

#include <ctype.h>

#include "dopus.h"
#ifdef DOPUS_AXRT
	#include "linux_trash_view.h"
#endif

void lister_get_device_icons(Lister *, BOOL);

#ifdef DOPUS_AXRT
	#define LISTER_NAME_FILTER_BYTES 8192

// FindNameI also accepts a match followed by tab or bell in the stored name.
// Hash only the prefix before those delimiters so such a match is never skipped.
static unsigned int lister_icon_name_hash(const char *name, const char *end)
{
	unsigned int hash = 2166136261u;
	for (const char *p = name; p != end && *p && *p != '\t' && *p != '\a'; ++p)
		hash = (hash ^ tolower((unsigned char)*p)) * 16777619u;
	return hash % (LISTER_NAME_FILTER_BYTES * 8);
}

void lister_note_icon_name(BackdropInfo *info, const char *name)
{
	if (info->lister && info->lister_icon_names)
	{
		unsigned int hash = lister_icon_name_hash(name, NULL);
		info->lister_icon_names[hash / 8] |= 1u << (hash % 8);
	}
}

// Avoid a walk of the icon list for names we have never seen in this scan.
// Removals can leave set bits, so retain FindNameI for possible matches.
static BackdropObject *lister_find_icon(BackdropInfo *info, char *name)
{
	if (info->lister_icon_names)
	{
		unsigned int hash = lister_icon_name_hash(name, NULL);
		if (!(info->lister_icon_names[hash / 8] & (1u << (hash % 8))))
			return NULL;
	}
	return (BackdropObject *)FindNameI(&info->objects.list, name);
}

static void lister_note_sidecars(UBYTE *names, struct MinList *entries)
{
	for (DirEntry *entry = (DirEntry *)entries->mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		const char *name = entry->de_Node.dn_Name;
		char *suffix = isicon(entry->de_Node.dn_Name);
		if (suffix)
		{
			unsigned int hash = lister_icon_name_hash(name, suffix);
			names[hash / 8] |= 1u << (hash % 8);
		}
	}
}

// Reinsert new icons in the directory's displayed order. Keep saved or dragged
// icons in place and preserve their stacking order if several overlap.
BOOL lister_arrange_icons(BackdropInfo *info)
{
	struct List pinned;
	struct Node *node;
	BackdropObject *object, *next;
	BOOL arrange;

	if (!info->window)
		return FALSE;
	NewList(&pinned);
	lock_listlock(&info->objects, 1);
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ; object = next)
	{
		next = (BackdropObject *)object->node.ln_Succ;
		if (object->flags & (BDOF_LISTER_PINNED | BDOF_LOCKED))
		{
			Remove(&object->node);
			AddTail(&pinned, &object->node);
		}
		else
			object->flags |= BDOF_NO_POSITION;
	}

	arrange = !IsListEmpty(&info->objects.list);
	if (arrange)
		backdrop_sort_objects(info, info->lister_sort, FALSE);
	while ((node = RemTail(&pinned)))
		AddHead(&info->objects.list, node);
	if (arrange)
		backdrop_cleanup_objects(info, NULL, CLEANUPF_CHECK_POS);
	unlock_listlock(&info->objects);
	return arrange;
}
#endif

// Get icons for display in a lister
void lister_get_icons(FunctionHandle *handle, Lister *lister, char *add_name, short flags)
{
	BackdropObject *object;
	DirBuffer *buffer;
	DirEntry *entry = 0;
	char name[256];
	BPTR dir, lock;
	short iter = 0;
	long count = 0;
	Att_List *icon_list;
	Att_Node *icon_node = 0;
	BackdropInfo *info = lister->backdrop_info;
	BOOL shown = 0;
	long shown_icons = 0;
	char *path;
	struct MsgPort *icon_reply_port = 0;
	long icons_pending = 0;
#ifdef DOPUS_AXRT
	BOOL place_visible = FALSE, in_root = FALSE;
	UBYTE *name_filter = NULL;
	UBYTE *sidecar_names = NULL;
	BPTR parent;
#endif

	// Initialise positions
	info->last_x_pos = 0;
	info->last_y_pos = 6;
	info->flags |= BDIF_LAST_POS_OK;

	// Device or cache list? (The Trash view too: its items lie in the
	// trashes, not in a directory of its own)
	if (lister->cur_buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST
#ifdef DOPUS_AXRT
										  | DWF_TRASH
#endif
										  ))
	{
		// Get icons for device/cache list
		lister_get_device_icons(lister, (flags & GETICONSF_CLEAN));
		return;
	}

	// use some dummy path for ftp.module
	path = (lister->cur_buffer->buf_Path[0] == '/') ? "t:" : lister->cur_buffer->buf_Path;

	// CD to directory
	if (!(lock = Lock(path, ACCESS_READ)))
		return;
	dir = CurrentDir(lock);

	// Lock lister buffer
	buffer = lister->cur_buffer;
	if (!add_name)
		buffer_lock(buffer, 0);

	// Create a list for icons
	icon_list = Att_NewList(0);

	// If running on the handle (function) task, use an async reply port so
	// IPC_Command(LISTER_SHOW_ICON) does not block until the lister finishes
	// drawing. That lets us keep loading icons from disk while the lister
	// renders the previous one. If the port can't be created we fall back
	// to the synchronous REPLY_NO_PORT path below.
	if (handle && (icon_reply_port = CreateMsgPort()))
		icon_reply_port->mp_Node.ln_Pri = PORT_ASYNC_MAGIC;

#ifdef DOPUS_AXRT
	// Give the first screen of a new directory positions as icons arrive.
	// A reread keeps the current layout until the replacement is ready.
	lock_listlock(&info->objects, 1);
	place_visible = !add_name && IsListEmpty(&info->objects.list);
	if (!add_name && !info->lister_icon_names && (name_filter = AllocVec(LISTER_NAME_FILTER_BYTES * 2, MEMF_CLEAR)))
	{
		info->lister_icon_names = name_filter;
		for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
			 object = (BackdropObject *)object->node.ln_Succ)
			lister_note_icon_name(info, object->name);
	}
	unlock_listlock(&info->objects);

	// A complete read already includes the .info files, even those hidden
	// by the list format. Avoid the DOS case-insensitive search for each
	// missing sidecar in that directory.
	if (name_filter && (flags & GETICONSF_SHOW) && buffer->buf_HostSigned && buffer->buf_Path[0] != '/' &&
		!buffer->buf_CustomHandler[0])
	{
		sidecar_names = name_filter + LISTER_NAME_FILTER_BYTES;
		lister_note_sidecars(sidecar_names, &buffer->entry_list);
		lister_note_sidecars(sidecar_names, &buffer->reject_list);

		// A root, as the read of the directory found it (DWF_ROOT, in the
		// flags of the buffer, which the lister changes meanwhile)
		if ((parent = ParentDir(lock)))
			UnLock(parent);
		else
			in_root = TRUE;
	}
#endif

	// If not adding a specific file, get first entry
	if (!add_name && !((entry = (DirEntry *)buffer->entry_list.mlh_Head)->de_Node.dn_Succ))
	{
		// Nothing in main list, look in reject list (if showing all)
		if (lister->flags & LISTERF_SHOW_ALL)
		{
			entry = (DirEntry *)buffer->reject_list.mlh_Head;
			iter = 1;
		}
	}

	// Go through entries
	if (add_name || (entry && entry->de_Node.dn_Succ))
		do
		{
			char *ptr;
			BOOL ok = 1;

			// Check for abort
			if (function_check_abort(handle))
				break;

			// Name pointer
			ptr = (add_name) ? add_name : entry->de_Node.dn_Name;

			// Skip .info
			if (stricmp(ptr, ".info") == 0)
				ok = 0;

#ifdef DOPUS_AXRT
			// Hidden files stay out of Show All while the environment hides them
			else if (!add_name && (entry->de_Protection & FIBF_HIDDEN) && !environment_show_hidden())
				ok = 0;
#endif

			// Name supplied?
			else if (add_name)
			{
				// Copy name
				strcpy(name, ptr);
			}

			// If showing all, only get if NOT an icon
			else if ((lister->flags & LISTERF_SHOW_ALL) && !icon_node)
			{
				// If it's an icon, skip this
				if (isicon(ptr))
				{
					// Add to icon list for later
					Att_NewNode(icon_list, 0, (IPTR)entry, 0);
					ok = 0;
				}

				// Copy name
				else
					strcpy(name, ptr);
			}

			// Otherwise, only get if it IS an icon
			else
			{
				char *iptr;

				// Copy name
				strcpy(name, ptr);

#ifdef __AROS__
				if (stricmp(name, "Disk.info") == 0)
					ok = 0;
				else
#endif
					// Not an icon?
					if (!(iptr = isicon(name)))
					ok = 0;

				// Strip .info
				else
					*iptr = 0;
			}

			// Ok to add?
			if (ok)
			{
				// Lock icon list
				lock_listlock(&info->objects, 0);

				// Look for object
#ifdef DOPUS_AXRT
				object = lister_find_icon(info, name);
#else
				object = (BackdropObject *)FindNameI(&info->objects.list, name);
#endif
				if (object)
				{
					// If found, mark as ok
					object->flags |= BDOF_OK;
				}

				// Unlock icons
				unlock_listlock(&info->objects);

				// Don't already have it?
				if (!object)
				{
					BOOL show_icon = 0;
#ifdef DOPUS_AXRT
					BOOL provisional = FALSE;
#endif

					// Lock icon list for writing
					lock_listlock(&info->objects, 1);

					// Create icon
					if ((object = backdrop_leftout_new(info, name, lister->cur_buffer->buf_Path, 0)))
					{
						BPTR file;
						D_S(struct FileInfoBlock, fib)
						DirEntry *fent = 0;

						// Try and find entry in buffer
#ifdef DOPUS_AXRT
						if (!add_name && !strcmp(name, ptr))
							fent = entry;
#endif
						if (!add_name && (fent || (fent = find_entry(&buffer->entry_list, name, 0, 0)) ||
										  (fent = find_entry(&buffer->reject_list, name, 0, 0))))
						{
							// Fill out date and size
							object->date = fent->de_Date;
							object->size = fent->de_Size;
#ifdef DOPUS_AXRT
							if (fent->de_Protection & FIBF_HIDDEN)
								object->flags |= BDOF_HIDDEN_FILE;
#endif

							// Link?
							if (fent->de_Flags & ENTF_LINK)
								object->flags |= BDOF_LINK_ICON;

							// Unix-style path, probably comes from ftp.module
							if (object->path[0] == '/' && fent->de_Node.dn_Type >= ENTRY_DIRECTORY)
								object->device_name = "DIR";
						}

						// Try to lock file
						else if ((file = Lock(name, ACCESS_READ)))
						{
							// Get info
#ifdef USE_64BIT
							ExamineLock64(file, (FileInfoBlock64 *)fib);
#else
							Examine(file, fib);
#endif
							UnLock(file);

							// Fill out date and size
							object->date = fib->fib_Date;
							object->size = GETFIBSIZE(fib);
#ifdef DOPUS_AXRT
							if (fib->fib_Protection & FIBF_HIDDEN)
								object->flags |= BDOF_HIDDEN_FILE;
#endif

							// Link?
							if (fib->fib_DirEntryType == ST_SOFTLINK || fib->fib_DirEntryType == ST_LINKDIR ||
								fib->fib_DirEntryType == ST_LINKFILE)
								object->flags |= BDOF_LINK_ICON;
						}

						// Set appropriate flag
						object->flags |= BDOF_ICON_VIEW | BDOF_OK;

						short icon_flags = 0;
#ifdef DOPUS_AXRT
						if (sidecar_names)
						{
							unsigned int hash = lister_icon_name_hash(name, NULL);
							const unsigned char *p = (const unsigned char *)name;
							// The DOS case-insensitive lookup also folds letters beyond ASCII.
							while (*p && *p < 128)
								++p;
							if (!*p && !(sidecar_names[hash / 8] & (1u << (hash % 8))))
							{
								icon_flags |= GETICON_SKIP_SIDECAR;
								if (fent && fent->de_Node.dn_Type == ST_USERDIR && !(fent->de_Flags & ENTF_LINK) &&
									!in_root)
									icon_flags |= GETICON_KNOWN_DRAWER;
							}
						}
#endif
						backdrop_get_icon(info, object, icon_flags);

						// If no icon, or it's a disk, remove it again (also a hidden
						// file added while the environment hides them)
						if (!object->icon || object->icon->do_Type == WBDISK
#ifdef DOPUS_AXRT
							|| ((object->flags & BDOF_HIDDEN_FILE) && !environment_show_hidden())
#endif
						)
						{
							backdrop_remove_object(info, object);
							object = 0;
						}

						// Otherwise, increment count
						else
						{
							++count;

#ifdef DOPUS_AXRT
							if (!(object->flags & BDOF_NO_POSITION))
								object->flags |= BDOF_LISTER_PINNED;
							else if (place_visible)
							{
								GetSemaphore(&info->window_lock, SEMF_EXCLUSIVE, 0);
								place_visible = info->window != NULL;
								if (place_visible)
								{
									backdrop_place_object(info, object);
									place_visible = object->show_rect.MinY <= info->size.MaxY;
									provisional = place_visible;
								}
								if (!place_visible)
									object->flags |= BDOF_NO_POSITION;
								FreeSemaphore(&info->window_lock);
							}
#endif

							// Shown now if it has a position. Until the lister has drawn it,
							// other redraws leave it out, or it would be drawn twice
							if (!(object->flags & BDOF_NO_POSITION))
							{
								// Newest on top: it is drawn over the others, and the head
								// of the list is drawn last and hit first. Icons without a
								// position stay in directory order for the cleanup
								Remove(&object->node);
								AddHead(&info->objects.list, &object->node);

								object->flags |= BDOF_SHOW_PENDING;
								show_icon = 1;
								++shown_icons;
							}
						}
					}

					// Unlock list
					unlock_listlock(&info->objects);

					// Tell lister to show icon
					if (show_icon)
					{
						BOOL queued = 0;

						if (handle)
						{
							// Draw the provisional icons before loading the next file.
							// Its I/O may hold the object list for a long time.
							if (icon_reply_port
#ifdef DOPUS_AXRT
								&& !provisional
#endif
							)
							{
								if ((queued = (IPC_Command(lister->ipc, LISTER_SHOW_ICON, 0, object, 0, icon_reply_port) != 0)))
									++icons_pending;
							}
							else
								IPC_Command(lister->ipc, LISTER_SHOW_ICON, 0, object, 0, REPLY_NO_PORT);
						}
						else
							lister_show_icon(lister, object);

						// Not queued: the lister has handled it, or it never got there. Then
						// it was not drawn, and the window is drawn again at the end
						if (!queued)
						{
							lock_listlock(&info->objects, 1);
							if (object->flags & BDOF_SHOW_PENDING)
							{
								object->flags &= ~BDOF_SHOW_PENDING;
								--shown_icons;
							}
							unlock_listlock(&info->objects);
						}
					}
				}
			}

			// If adding a specific name, break out
			if (add_name)
				break;

			// Get next entry
			if (icon_node)
			{
				icon_node = (Att_Node *)icon_node->node.ln_Succ;
				if (!icon_node->node.ln_Succ)
					entry = (DirEntry *)icon_node;
				else
				{
					entry = (DirEntry *)icon_node->data;
				}
			}
			else
				entry = (DirEntry *)entry->de_Node.dn_Succ;

			// Is this the last in the list?
			if (!entry->de_Node.dn_Succ)
			{
				// Increment iteration count
				++iter;

				// First iteration; jump to reject list
				if (iter == 1)
				{
					// Reject list empty (or not in show all mode)?
					if (IsListEmpty((struct List *)&buffer->reject_list) || !(lister->flags & LISTERF_SHOW_ALL))
						iter = 2;

					// Get first reject
					else
						entry = (DirEntry *)buffer->reject_list.mlh_Head;
				}

				// Second iteration; jump to icon list
				if (iter == 2)
				{
					if (!(IsListEmpty((struct List *)icon_list)))
					{
						icon_node = (Att_Node *)icon_list->list.lh_Head;
						entry = (DirEntry *)icon_node->data;
					}
				}
			}
		} while (entry->de_Node.dn_Succ);

	// Drain any outstanding async LISTER_SHOW_ICON replies from this loop.
	// Matches the pattern in L_IPC_ListCommand: wake, pull one reply, clear
	// its reply port, free it via IPC_Reply. We wait for every reply before
	// returning so the lister has finished drawing before any subsequent
	// repaint/recalc steps run.
	if (icon_reply_port)
	{
		while (icons_pending > 0)
		{
			IPCMessage *msg;
			WaitPort(icon_reply_port);
			if ((msg = (IPCMessage *)GetMsg(icon_reply_port)))
			{
				msg->msg.mn_ReplyPort = 0;
				IPC_Reply(msg);
			}
			--icons_pending;
		}
		DeleteMsgPort(icon_reply_port);
		icon_reply_port = 0;
	}

#ifdef DOPUS_AXRT
	if (name_filter)
	{
		lock_listlock(&info->objects, 1);
		info->lister_icon_names = NULL;
		unlock_listlock(&info->objects);
		FreeVec(name_filter);
	}
#endif

	// Free temporary icon list
	Att_RemList(icon_list, 0);

	// Check for redundant icons?
	if (!add_name)
	{
		short rem;

		// Check icons for OK flag
		rem = backdrop_check_icons_ok(info);

		// Use value if nothing added to trigger recalc
		if (!count)
			count = -rem;
	}

	// Unlock buffer
	if (!add_name)
		buffer_unlock(buffer);

	// Fix selection count
	else
		backdrop_fix_count(info, 0);

	// Clear position flag (the lister reads the flags meanwhile)
	DOPUS_ATOMIC_AND(info->flags, ~BDIF_LAST_POS_OK);

#ifdef DOPUS_AXRT
	// A file added to an open directory can belong between two old icons.
	// Erase their old positions as well as drawing the new layout.
	if (count && lister_arrange_icons(info))
	{
		backdrop_show_objects(info, BDSF_CLEAR | BDSF_RECALC);
		shown = TRUE;
	}
	else
#endif
		// Any new objects?
		if (count > 0)
		{
			BOOL only_new = 0;

			// Arrange unpositioned icons (this sorts the list)
			if (shown_icons < count)
				backdrop_cleanup(info, BSORT_NORM, CLEANUPF_CHECK_POS);

			// Nothing in the list but new icons?
			else
			{
				long objects = 0;

				lock_listlock(&info->objects, 0);
				for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
					 object = (BackdropObject *)object->node.ln_Succ)
					++objects;
				unlock_listlock(&info->objects);
				only_new = (objects == count);
			}

			// All of them were shown as they were read, newest on top as the list stacks
			// them; drawing them again would double the soft edges of alpha icons
			if (only_new)
				backdrop_calc_virtual(info);

			// Otherwise draw everything in the list's order. Icons are cleared before they
			// are drawn, so the ones shown already are not doubled
			else
				backdrop_show_objects(info, BDSF_RECALC);
			shown = 1;
		}

		// Recalculate after a remove?
		else if (count < 0)
		{
			// Recalculate virtual size
			backdrop_calc_virtual(info);
		}

	// Need to show?
	if (flags & GETICONSF_SHOW && !shown)
	{
		// Show icons
		backdrop_show_objects(info, 0);
	}

#ifdef DOPUS_AXRT
	// Register previews after the icons have their positions. The lister task
	// owns the window and applies completed images in batches.
	IPC_Command(lister->ipc, LISTER_THUMBNAILS, 1, 0, 0, 0);
#endif

	// Restore current dir
	UnLock(CurrentDir(dir));
}

// Get icons for device/cache list
void lister_get_device_icons(Lister *lister, BOOL clean)
{
	DirBuffer *buffer;
	DirEntry *entry;
	struct List *search;
	BackdropObject *object;
	BackdropInfo *info = lister->backdrop_info;
	BOOL new = 1;

	// Lock lister buffer
	buffer_lock((buffer = lister->cur_buffer), 0);

	// Go through buffer
	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
#ifdef DOPUS_AXRT
		// An item of the Trash view: its icon where it lies
		if (buffer->more_flags & DWF_TRASH)
		{
			if (linux_trash_view_icon(info, entry))
				new = 0;
		}
		else
#endif
			// Cache list?
			if (buffer->more_flags & DWF_CACHE_LIST)
			{
				char *name = 0, *ptr;

				// Get filename pointer
				if ((ptr = (char *)GetTagData(DE_DisplayString, 0, entry->de_Tags)))
					name = FilePart(ptr);

				// If no filename, use device name
				if (!name || !*name)
					name = ptr;

				// Lock icon list
				lock_listlock(&lister->backdrop_info->objects, 0);

				// See if directory is in list
				search = &info->objects.list;
				while ((object = (BackdropObject *)FindName(search, name)))
				{
					// Match cache name
					if (object->device_name && strcmp(object->device_name, ptr) == 0)
					{
						object->flags |= BDOF_OK;
						new = 0;
						break;
					}

					// Keep searching
					search = (struct List *)object;
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);

				// Found?
				if (object)
					continue;

				// Lock icon list for writing
				lock_listlock(&lister->backdrop_info->objects, 1);

				// Allocate a new object
				if ((object = backdrop_new_object(info, name, ptr, BDO_DISK)))
				{
					// Mark object as ok
					object->flags = BDOF_OK | BDOF_CACHE | BDOF_NO_POSITION;

					// Add to backdrop list
					AddTail(&info->objects.list, &object->node);

					// Get icon
					backdrop_get_icon(info, object, GETICON_CD | GETICON_SAVE_POS | GETICON_DEFDIR);
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);
			}

			// Disk?
			else if (entry->de_Size == DLT_DEVICE)
			{
				char *ptr;

				// Lock icon list
				lock_listlock(&lister->backdrop_info->objects, 0);

				// Get device name
				ptr = (char *)GetTagData(DE_Comment, 0, entry->de_Tags);

				// See if disk is in list
				search = &info->objects.list;
				while ((object = (BackdropObject *)FindName(search, ptr)))
				{
					// Compare dates
					if (CompareDates(&object->date, &entry->de_Date) == 0)
					{
						// Mark as ok
						object->flags |= BDOF_OK;
						new = 0;
						break;
					}

					// Keep searching
					search = (struct List *)object;
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);

				// If object was in the list, continue
				if (object)
					continue;

				// Lock icon list for writing
				lock_listlock(&lister->backdrop_info->objects, 1);

				// Allocate a new object
				if ((object = backdrop_new_object(info, ptr, entry->de_Node.dn_Name, BDO_DISK)))
				{
					// Get object date
					object->date = entry->de_Date;

					// Mark object as ok
					object->flags = BDOF_OK | BDOF_NO_POSITION;

					// Add to backdrop list
					AddTail(&info->objects.list, &object->node);

					// Get icon
					backdrop_get_icon(info, object, GETICON_CD | GETICON_SAVE_POS);
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);
			}

			// Assign
			else if (entry->de_SubType != SUBENTRY_BUFFER)
			{
				// Lock icon list
				lock_listlock(&lister->backdrop_info->objects, 0);

				// See if assign is in list
				if ((object = (BackdropObject *)FindName(&info->objects.list, entry->de_Node.dn_Name)))
				{
					object->flags |= BDOF_OK;
					new = 0;
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);

				// Already in list?
				if (object)
					continue;

				// Lock icon list for writing
				lock_listlock(&lister->backdrop_info->objects, 1);

				// Allocate a new object
				if ((object = backdrop_new_object(info, entry->de_Node.dn_Name, entry->de_Node.dn_Name, BDO_DISK)))
				{
					// Get object date
					object->date = entry->de_Date;

					// Mark object as ok
					object->flags = BDOF_OK | BDOF_ASSIGN | BDOF_NO_POSITION;

					// Add to backdrop list
					AddTail(&info->objects.list, &object->node);

					// Get icon
					backdrop_get_icon(info, object, GETICON_CD | GETICON_SAVE_POS | GETICON_DEFDIR);
				}

				// Unlock icon list
				unlock_listlock(&lister->backdrop_info->objects);
			}
	}

	// Unlock buffer
	buffer_unlock(buffer);

	// Check icons for OK flag
	backdrop_check_icons_ok(info);

	// Arrange backdrop objects
	if (new || clean)
		backdrop_cleanup(lister->backdrop_info, BSORT_NORM, 0);
	else
		backdrop_arrange_objects(info);

	// Show backdrop objects (including newly arranged icons)
	backdrop_show_objects(lister->backdrop_info, BDSF_CLEAR | BDSF_RECALC);
}

// Check icons, remove any not marked OK
short backdrop_check_icons_ok(BackdropInfo *info)
{
	BackdropObject *object;
	short count = 0;

	// Lock list
	lock_listlock(&info->objects, 1);

	// Go through icon list
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;)
	{
		BackdropObject *next = (BackdropObject *)object->node.ln_Succ;

		// Anything not marked as ok gets removed
		if (!(object->flags & BDOF_OK))
		{
			// Erase object
			backdrop_erase_icon(info, object, 0);

			// Free object
			backdrop_remove_object(info, object);

			// Increment count
			++count;
		}

		// Otherwise clear ok flag
		else
			object->flags &= ~BDOF_OK;

		// Get next object
		object = next;
	}

	// Unlock list
	unlock_listlock(&info->objects);

	return count;
}

// Show a specific icon
void lister_show_icon(Lister *lister, BackdropObject *object)
{
	BackdropObject *test;
	BOOL show;

	// Is the window open, and in icon mode?
	show = (lister_valid_window(lister) && lister->flags & LISTERF_VIEW_ICONS);

	// Lock icon list
	lock_listlock(&lister->backdrop_info->objects, 0);

	// Walk the list from the head: lister_get_icons() puts each new icon there, so
	// the one we're looking for is almost always near it. That makes the common
	// populate path O(1) per incoming icon instead of O(N), where calling this N
	// times during a drawer-open cost O(N^2).
	for (test = (BackdropObject *)lister->backdrop_info->objects.list.lh_Head; test->node.ln_Succ;
		 test = (BackdropObject *)test->node.ln_Succ)
	{
		// Found?
		if (test == object)
		{
			// Show the icon; it is not on display yet, and goes on top. That also lets
			// other redraws draw it from now on
			if (show)
				backdrop_render_object(lister->backdrop_info, object, BRENDERF_CLIP | BRENDERF_NEW);

			// Not drawing it: let the other redraws have it
			else
			{
				GetSemaphore(&lister->backdrop_info->window_lock, SEMF_EXCLUSIVE, 0);
				object->flags &= ~BDOF_SHOW_PENDING;
				FreeSemaphore(&lister->backdrop_info->window_lock);
			}
			break;
		}
	}

	// Unlock list
	unlock_listlock(&lister->backdrop_info->objects);
}
