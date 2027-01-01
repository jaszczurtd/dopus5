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
#include <proto/module.h>
#ifdef DOPUS_AXRT
	#include "linux_lister_nav.h"
	#include "linux_trash_view.h"
#endif
#ifdef DOPUS_AXRT
	#include "linux_path_text_host.h"
#endif

// Configure a lister
void lister_configure(Lister *lister)
{
	// Format locked?
	if (lister->cur_buffer->more_flags & DWF_LOCK_FORMAT)
		return;

	// Already configuring?
	if (lister->more_flags & LISTERF_CONFIGURE)
		return;

	// Not available when showing a device/cache list or in icon action mode
	if (lister->cur_buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST))
		return;
	if ((lister->flags & LISTERF_VIEW_ICONS) && (lister->flags & LISTERF_ICON_ACTION))
		return;

	// Run configure function
	function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_configure, lister);
}

// Change a lister's format
void lister_change_format(Lister *lister, ListFormat *format)
{
	ListFormat oldformat;
	short flags = SNIFFF_NO_FILETYPES;

	// Get current format
	oldformat = lister->cur_buffer->buf_ListFormat;

	// Clear special sort flag in buffer
	lister->cur_buffer->flags &= ~DWF_SPECIAL_SORT;

	// Need to show filetypes now?
	if (buffer_show_filetypes(format) && !(buffer_show_filetypes(&oldformat)))
		flags &= ~SNIFFF_NO_FILETYPES;

	// Need to show version now?
	if (buffer_show_versions(format) && !(buffer_show_versions(&oldformat)))
		flags |= SNIFFF_VERSION;

	// Store format in lister
	lister->format = *format;
	lister->user_format = *format;

	// Resort and refresh the display
	lister_refresh_display(lister, REFRESHF_RESORT | REFRESHF_SLIDERS);

	// Show selection information
	select_show_info(lister, 1);

	// Update filetypes or versions?
	if (flags != SNIFFF_NO_FILETYPES)
	{
		// Lock buffer
		buffer_lock(lister->cur_buffer, FALSE);

		// Get filetypes
		filetype_find_typelist(lister, lister->cur_buffer, flags);

		// Unlock buffer
		buffer_unlock(lister->cur_buffer);
	}

	// Fuel gauge
	if ((format->flags & LFORMATF_GAUGE) != (oldformat.flags & LFORMATF_GAUGE))
	{
		// Update fuel gauge
		lister_set_gauge(lister, TRUE);
	}
}

// Change a lister's sort method
void lister_set_sort(Lister *lister, short item, UWORD qual)
{
	ListFormat format;
	BOOL busy = 0;

	// Is lister already busy?
	if (lister->flags & LISTERF_BUSY)
		busy = 1;

	// Lock this lister
	else
		lister_busy(lister, 1);

	// Get existing format
	format = lister->cur_buffer->buf_ListFormat;

	// If method is already selected, we change order
	if (format.sort.sort == item)
		format.sort.sort_flags ^= SORT_REVERSE;

	// Set sort type, clear reverse flag
	else
	{
		format.sort.sort = item;
		format.sort.sort_flags &= ~SORT_REVERSE;
	}

	// Clear special sort flag
	lister->cur_buffer->flags &= ~DWF_SPECIAL_SORT;

	// Store format in lister
	lister->format = format;
	lister->user_format = format;

	// Resort and refresh the display
	lister_refresh_display(lister, REFRESHF_RESORT | ((qual & IEQUALIFIER_CONTROL) ? REFRESHF_SORTSEL : 0));

	// Unlock lister
	if (!busy)
		lister_unbusy(lister, 1);
}

#ifdef DOPUS_AXRT
// Does the place of the hidden entries call for a new sort of a buffer? Not
// of a list of devices or of buffers, which has no files and is not sorted
// as a directory
static BOOL buffer_hidden_resort(DirBuffer *buffer, short type)
{
	unsigned int place = environment_hidden_sort();

	if (buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST))
		return FALSE;
	if (buffer->buf_HiddenSort != place + 1)
		return TRUE;
	return (BOOL)((type & RESORT_REVERSE) && place != LISTER_HIDDEN_MIXED && environment_show_hidden());
}
#endif

// Resort a lister
BOOL lister_resort(Lister *lister, short type)
{
	// Valid lister and buffer?
	if (!lister || !lister->cur_buffer)
		return 0;

	return buffer_resort(lister->cur_buffer, &lister->format, type);
}

// Resort a buffer to a format, for processes that are not the lister's own
BOOL buffer_resort(DirBuffer *buffer, ListFormat *format, short type)
{
	// Does buffer have a special sort format?
	if (buffer->flags & DWF_SPECIAL_SORT)
		return 0;

	// See if we need to resort
	if (!type)
		type = resort_test(&buffer->buf_ListFormat, format);
#ifdef DOPUS_AXRT
	// Hidden files and folders shown or hidden since the last rejects
	if (buffer->buf_ShowHidden != environment_show_hidden())
		type |= RESORT_REJECTS;
	// or given another place in the list since it was sorted. Kept apart
	// from the others, they stay on their side when the list turns round
	if (buffer_hidden_resort(buffer, type))
		type |= RESORT_SORT;
#endif
	if (!type)
	{
		buffer->buf_ListFormat = *format;
		return 0;
	}

	// Store new sort method in buffer
	buffer->buf_ListFormat = *format;

	// Lock buffer
	buffer_lock(buffer, TRUE);
	BUFFER_HIDDEN_SORT_SET(buffer);

#ifdef DOPUS_AXRT
	// The Trash view sorts within each section
	if (buffer->more_flags & DWF_TRASH)
	{
		linux_trash_view_sort(buffer);
		buffer_unlock(buffer);
		return 1;
	}
#endif

	// Has sort method changed?
	if (type & RESORT_SORT)
	{
		struct MinList temp;
		long file_count, dir_count;

		// Replace rejects if necessary
		if (type & RESORT_REJECTS)
			buffer_replace_rejects(buffer, 0);

		// Copy list pointers
		temp = buffer->entry_list;
		temp.mlh_TailPred->mln_Succ = (struct MinNode *)&temp.mlh_Tail;
		temp.mlh_Head->mln_Pred = (struct MinNode *)&temp.mlh_Head;

		// Store file and directory counts
		file_count = buffer->buf_TotalFiles[0];
		dir_count = buffer->buf_TotalDirs[0];

		// Clear buffer entry pointers
		NewList((struct List *)&buffer->entry_list);
		buffer->first_file = 0;
		buffer->first_dir = 0;

		// Clear counts
		buffer->buf_TotalEntries[0] = 0;
		LISTER_LINES_CLEAR(buffer);
		buffer->buf_TotalFiles[0] = 0;
		buffer->buf_TotalDirs[0] = 0;
		buffer->buf_TotalBytes[0] = 0;
		buffer->buf_SelectedFiles[0] = 0;
		buffer->buf_SelectedDirs[0] = 0;
		buffer->buf_SelectedBytes[0] = 0;

		// Sort the list
		buffer_sort_list(buffer, &temp, file_count, dir_count);
		type = 0;
	}

	// Change reverse sort
	else if (type & RESORT_REVERSE)
	{
		buffer_sort_reversesep(buffer, 1);
	}

	// Separation state changed
	else if (type & RESORT_SEPARATE)
	{
		buffer_sort_reversesep(buffer, 0);
	}

	// Do rejects for this lister
	if (type & RESORT_REJECTS)
	{
		buffer_replace_rejects(buffer, 1);
		buffer_do_rejects(buffer);
	}
#ifdef DOPUS_AXRT
	// Also when no entry was tested
	buffer->buf_ShowHidden = environment_show_hidden();
#endif

	// Unlock buffer
	buffer_unlock(buffer);
	return 1;
}

int resort_test(ListFormat *old, ListFormat *new)
{
	int type = 0;

	// See if sort method has changed
	if (old->sort.sort != new->sort.sort)
		type |= RESORT_SORT;

	// Separation state changed?
	else if (old->sort.separation != new->sort.separation)
	{
		// If we've gone from separated to mixed, we have to resort
		if (new->sort.separation == SEPARATE_MIX)
			type |= RESORT_SORT;

		// Otherwise, we can just rearrange
		else
			type |= RESORT_SEPARATE;
	}

	// Reverse state changed?
#ifdef DOPUS_AXRT
	if ((old->sort.sort_flags ^ new->sort.sort_flags) & SORT_REVERSE)
#else
	if (old->sort.sort_flags != new->sort.sort_flags)
#endif
		type |= RESORT_REVERSE;
#ifdef DOPUS_AXRT
	// Directories in name order from the order of the files or back (also
	// when they go apart from the files): sort again
	if (buffer_dirs_by_name(old) != buffer_dirs_by_name(new))
		type |= RESORT_SORT;
#endif

	// See if rejects have changed
	if ((old->flags & (LFORMATF_REJECT_ICONS | LFORMATF_HIDDEN_BIT)) !=
		(new->flags &(LFORMATF_REJECT_ICONS | LFORMATF_HIDDEN_BIT)))
		type |= RESORT_REJECTS;

	// See if patterns have changed
	if (stricmp(old->show_pattern, new->show_pattern) != 0 || stricmp(old->hide_pattern, new->hide_pattern) != 0)
		type |= RESORT_REJECTS;

	return type;
}

// Default lister parent popup
static PopUpItem parent_popup[] = {{{0}, (IPTR)MSG_PARENT, PP_PARENT, POPUPF_LOCALE, 0},
								   {{0}, (IPTR)MSG_ROOT, PP_ROOT, POPUPF_LOCALE, 0},
								   {{0}, POPUP_BARLABEL, 0, 0, 0},
								   {{0}, (IPTR)MSG_DEVICE_LIST, PP_DEVICE_LIST, POPUPF_LOCALE, 0},
								   {{0}, (IPTR)MSG_BUFFER_LIST, PP_BUFFER_LIST, POPUPF_LOCALE, 0},
								   {{0}, POPUP_BARLABEL, 0, 0, 0},
								   {{0}, (IPTR)MSG_REREAD_DIR, PP_REREAD_DIR, POPUPF_LOCALE, 0}};

// Do lister parent popup
void lister_parent_popup(Lister *lister, unsigned short code)
{
	PopUpMenu *parent_menu;
	PopUpItem *item;
	APTR memory;
	struct Node *node;
	short a;
	unsigned short res;
	BOOL help = 0;
	char *current = lister->cur_buffer->buf_Path, *path;
#ifdef DOPUS_AXRT
	// The history has paths on ROOT: as Linux paths (lister_add_history())
	char shown[sizeof(lister->cur_buffer->buf_Path)], typed[sizeof(lister->cur_buffer->buf_Path)];

	current = (char *)pathtext_show(current, shown, sizeof(shown));
#endif

	// Create a memory handle
	if (!(memory = NewMemHandle(1024, 768, MEMF_CLEAR)))
		return;

	// Initialise parent menu
	if (!(parent_menu = AllocMemH(memory, sizeof(PopUpMenu))))
	{
		FreeMemHandle(memory);
		return;
	}
	NewList((struct List *)parent_menu);
	parent_menu->locale = &locale;
	parent_menu->flags = POPUPMF_HELP;

	// Create default items
	for (a = 0; a < 7; a++)
	{
		// Allocate item
		if ((item = AllocMemH(memory, sizeof(PopUpItem))))
		{
			// Copy template item
			*item = parent_popup[a];

			// Add to list
			AddTail((struct List *)parent_menu, (struct Node *)item);
		}
	}

#ifdef DOPUS_AXRT
	// Back and Forward (Alt+Left, Alt+Right) above Parent
	for (a = 2; a >= 0; a--)
	{
		if ((item = AllocMemH(memory, sizeof(PopUpItem))))
		{
			if (a == 2)
				item->item_name = POPUP_BARLABEL;
			else
			{
				item->item_name = (IPTR)((a == 0) ? MSG_LISTER_BACK : MSG_LISTER_FORWARD);
				item->id = (a == 0) ? PP_BACK : PP_FORWARD;
				item->flags = POPUPF_LOCALE;
				if (!lister_nav_can(lister, (a == 0) ? -1 : 1))
					item->flags |= POPUPF_DISABLED;
			}
			AddHead((struct List *)parent_menu, (struct Node *)item);
		}
	}

#endif
	// Zero count
	a = 0;

	// Valid history?
	if (lister->path_history)
	{
		// Lock lister history
		LockAttList(lister->path_history, FALSE);

		// Go through lister history
		for (node = lister->path_history->list.lh_Head; node->ln_Succ; node = node->ln_Succ)
		{
			// Should not display current directory
			if (stricmp(node->ln_Name, current) == 0)
				continue;

			// First item?
			if (a == 0)
			{
				// Allocate item to be a bar
				if ((item = AllocMemH(memory, sizeof(PopUpItem))))
				{
					// Initialise item
					item->item_name = POPUP_BARLABEL;

					// Add to list
					AddTail((struct List *)parent_menu, (struct Node *)item);
				}
			}

			// Create item
			if ((item = AllocMemH(memory, sizeof(PopUpItem))))
			{
				// Initialise item
				item->item_name = (IPTR)node->ln_Name;
				item->id = PP_BASE + a;
				item->data = (APTR)item->item_name;

				// Add to list
				AddTail((struct List *)parent_menu, (struct Node *)item);
			}

			// Increment count
			++a;
		}

		// Unlock list
		UnlockAttList(lister->path_history);
	}

	// Do pop-up menu
	if ((res = lister_popup_menu(lister, lister->window, parent_menu, &item, code)) != (UWORD)-1)
	{
		// Help?
		if (res & POPUP_HELPFLAG)
		{
			help = 1;
			res &= ~POPUP_HELPFLAG;
		}

		// Get result
		switch (res)
		{
		// Parent
		case PP_PARENT:
			if (help)
				help_show_help("Parent", 0);
			else
				lister_do_function(lister, MENU_LISTER_PARENT);
			break;

#ifdef DOPUS_AXRT
		// Back, Forward
		case PP_BACK:
		case PP_FORWARD:
			if (!help)
				lister_nav_go(lister, (res == PP_BACK) ? -1 : 1);
			break;
#endif

		// Root
		case PP_ROOT:
			if (help)
				help_show_help("Root", 0);
			else
				lister_do_function(lister, MENU_LISTER_ROOT);
			break;

		// Device list
		case PP_DEVICE_LIST:
			if (help)
				help_show_help("DeviceList", 0);
			else
				function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_devicelist, lister);
			break;

		// Buffer list
		case PP_BUFFER_LIST:
			if (help)
				help_show_help("CacheList", 0);
			else
				function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_cachelist, lister);
			break;

		// Re-read
		case PP_REREAD_DIR:

			// Help?
			if (help)
				help_show_help("ReReadDir", 0);

			// Custom handler?
			else if (lister->cur_buffer->buf_CustomHandler[0])
			{
				// Send message
				rexx_handler_msg(0,
								 lister->cur_buffer,
								 RXMF_WARN,
								 HA_String,
								 0,
								 "reread",
								 HA_Value,
								 1,
								 lister,
								 HA_String,
								 2,
								 lister->cur_buffer->buf_Path,
								 TAG_END);
			}

			// Otherwise, check for special buffer first
			else if (!(check_special_buffer(lister, 1)))
			{
				// Re-read current dir
				read_directory(lister, lister->cur_buffer->buf_Path, GETDIRF_RESELECT);
			}

			// Switched from special buffer, need to refresh
			else
				lister_show_buffer(lister, lister->cur_buffer, 1, 1);
			break;

		// Other dir
		default:

			// Help?
			if (help)
				help_show_help("PathHistory", 0);
			else if (item)
			{
				path = (char *)item->data;
#ifdef DOPUS_AXRT
				path = (char *)pathtext_read(path, typed, sizeof(typed));
#endif

				// Read directory
				read_directory(lister, path, GETDIRF_CANCHECKBUFS | GETDIRF_CANMOVEEMPTY);
			}
			break;
		}
	}

	// Free data
	FreeMemHandle(memory);
}

// Add the path of a buffer the lister shows to the history list
void lister_add_history(Lister *lister, DirBuffer *buffer)
{
	Att_Node *node;
	char *path;
#ifdef DOPUS_AXRT
	char shown[sizeof(buffer->buf_Path)];
#endif

	// Is buffer valid?
	if (!lister->path_history || !buffer || !(buffer->flags & DWF_VALID) || !buffer->buf_Path[0])
		return;
	path = buffer->buf_Path;
#ifdef DOPUS_AXRT
	// The history fills the path field: a path on ROOT: as a Linux path
	path = (char *)pathtext_show(path, shown, sizeof(shown));
#endif

	// Lock list
	LockAttList(lister->path_history, TRUE);

	// See if buffer is already in history list
	if (!(node = (Att_Node *)FindNameI(&lister->path_history->list, path)))
	{
		// Allocate a history node
		if ((node = Att_NewNode(lister->path_history, path, 0, 0)))
		{
			// If count is over 20, remove first entry
			if (lister->history_count == 20)
			{
				// Get first entry
				node = (Att_Node *)lister->path_history->list.lh_Head;

				// Remove and free it
				Att_RemNode(node);
			}

			// Otherwise, increment count
			else
				++lister->history_count;
		}
	}

	// Buffer was already in list
	else
	{
		Remove((struct Node *)node);
#ifdef DOPUS_AXRT
		// Att_NewNode appends new paths. Keep the latest visit last
		// too, so the first entry is always the oldest.
		AddTail(&lister->path_history->list, (struct Node *)node);
#else
		AddHead(&lister->path_history->list, (struct Node *)node);
#endif
	}

	// Unlock list
	UnlockAttList(lister->path_history);
#ifdef DOPUS_AXRT
	// Back and Forward
	lister_nav_visit(lister, buffer->buf_Path);
#endif
}
