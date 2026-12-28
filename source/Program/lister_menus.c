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

#ifdef DOPUS_AXRT
// The screen menu can take focus from the lister, including an icon lister
// which has no source or destination role.
Lister *last_view_lister;

// Caller holds the lister list lock through use of the target.
Lister *lister_view_target(void)
{
	Lister *recent = DOPUS_ATOMIC_LOAD(last_view_lister), *target = 0;
	IPCData *ipc;

	for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc->node.mln_Succ; ipc = (IPCData *)ipc->node.mln_Succ)
	{
		Lister *lister = IPCDATA(ipc);

		if (!lister || !(lister->flags2 & LISTERF2_WINDOW_OPEN) || lister->more_flags & LISTERF_TITLEBARRED ||
			lister->flags & (LISTERF_CLOSING | LISTERF_ICONIFIED))
			continue;
		if (lister == recent)
			return lister;
		if (!target || lister->flags & LISTERF_SOURCE)
			target = lister;
	}
	return target;
}

BOOL lister_is_view_command(IPTR id)
{
	return id == MENU_LISTER_VIEW_ICON || id == MENU_LISTER_VIEW_NAME || id == MENU_LISTER_ICON_ACTION ||
		   id == MENU_LISTER_SHOW_ALL;
}
#endif

#define set_item(item, true)     \
	if (true)                    \
	{                            \
		item->Flags |= CHECKED;  \
	}                            \
	else                         \
	{                            \
		item->Flags &= ~CHECKED; \
	}
#define off_item(item, true)         \
	if (true)                        \
	{                                \
		item->Flags &= ~ITEMENABLED; \
	}                                \
	else                             \
	{                                \
		item->Flags |= ITEMENABLED;  \
	}

// Check the selected mode in the View As submenu.
void lister_check_view_menu(struct Menu *menu, BOOL icon, BOOL action, BOOL show_all)
{
	struct MenuItem *item;

	if ((item = find_menu_item(menu, MENU_LISTER_VIEW_NAME)))
	{
		set_item(item, !icon);
	}
	if ((item = find_menu_item(menu, MENU_LISTER_VIEW_ICON)))
	{
		set_item(item, icon && !action);
	}
	if ((item = find_menu_item(menu, MENU_LISTER_ICON_ACTION)))
	{
		set_item(item, action);
	}
	if ((item = find_menu_item(menu, MENU_LISTER_SHOW_ALL)))
	{
		set_item(item, icon && show_all);
	}
}

// Fix menu ghosting for a lister
void lister_fix_menus(Lister *lister, BOOL sel_only)
{
	struct MenuItem *item;
	struct Menu *menu;
	BOOL busy = 0, icon = 0, action = 0, sel = 0, special = 0;
	short a;

	// Get menu pointer
	if (!lister_valid_window(lister) || !(menu = lister->window->MenuStrip))
		return;

	// Clear menu strip
	ClearMenuStrip(lister->window);

	// Get flags
	if (lister->flags & LISTERF_LOCK)
		busy = 1;
	if (lister->flags & LISTERF_VIEW_ICONS)
		icon = 1;
	if (lister->flags & LISTERF_ICON_ACTION)
		action = 1;
	if (lister->cur_buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST))
		special = 1;

	// In icon mode?
	if (icon)
	{
		BackdropObject *icon;

		// Lock icon list
		lock_listlock(&lister->backdrop_info->objects, FALSE);

		// Go through list
		for (icon = (BackdropObject *)lister->backdrop_info->objects.list.lh_Head; icon->node.ln_Succ;
			 icon = (BackdropObject *)icon->node.ln_Succ)
		{
			// Something selected?
			if (icon->state)
			{
				// Set flag and break
				sel = 1;
				break;
			}
		}

		// Unlock icon list
		unlock_listlock(&lister->backdrop_info->objects);
	}

	/*
		// Text mode
		else
		{
			// Anything selected?
			if (lister->cur_buffer->buf_SelectedFiles[0]>0 ||
				lister->cur_buffer->buf_SelectedDirs[0]>0) sel=1;
		}
	*/

	// Not just doing things dependant on selected icon?
	if (!sel_only)
	{
		lister_check_view_menu(menu, icon, action, (lister->flags & LISTERF_SHOW_ALL) != 0);

		// Dual lister
		if ((item = find_menu_item(menu, MENU_LISTER_DUAL)))
		{
			set_item(item, lister->flags2 & LISTERF2_DUAL);
			off_item(item, busy || icon);
		}

		// Close (disabled when busy)
		if ((item = find_menu_item(menu, MENU_LISTER_CLOSE)))
		{
			off_item(item, busy);
		}

		// Lister states (disabled when busy, or in icon - not action - mode)
		for (a = MENU_LISTER_SOURCE; a <= MENU_LISTER_OFF; a++)
		{
			// Find item
			if ((item = find_menu_item(menu, a)))
			{
				off_item(item, busy || (icon && !action));
			}
		}

		// Edit (disabled when busy, in icon action mode, or showing device/cache list)
		if ((item = find_menu_item(menu, MENU_EDIT_LISTER)))
		{
			off_item(item, busy || (icon && action) || special);
		}

		// New drawer (disabled when busy)
		if ((item = find_menu_item(menu, MENU_ICON_MAKEDIR)))
		{
			off_item(item, busy);
		}

		// New file (disabled when busy)
		if ((item = find_menu_item(menu, MENU_ICON_MAKEFILE)))
		{
			off_item(item, busy);
		}

		// Snapshot (disabled when busy)
		if ((item = find_menu_item(menu, MENU_ICON_SNAPSHOT)))
		{
			off_item(item, busy);
		}

		// Select all (disabled when busy)
		if ((item = find_menu_item(menu, MENU_ICON_SELECT_ALL)))
		{
			off_item(item, busy);
		}

		// Arrange icons (disabled when busy or not in icon mode)
		if ((item = find_menu_item(menu, MENU_ICON_ARRANGE)))
		{
			off_item(item, busy || !icon);
		}

		for (a = MENU_LISTER_ARRANGE_NAME; a <= MENU_LISTER_ARRANGE_DATE; a++)
		{
			if ((item = find_menu_item(menu, a)))
			{
				off_item(item, busy || !icon);
			}
		}

		// Clean up (disabled when busy or not in icon mode)
		if ((item = find_menu_item(menu, MENU_ICON_CLEANUP)))
		{
			off_item(item, busy || !icon);
		}

		// Resize to fit (disabled when busy or not in icon mode -
		// matches CleanUp since it only makes sense for icon listers)
		if ((item = find_menu_item(menu, MENU_LISTER_RESIZE_FIT)))
		{
			off_item(item, busy || !icon);
		}

		// Open parent (disabled when there's no parent)
		if ((item = find_menu_item(menu, MENU_OPEN_PARENT)))
		{
			BOOL dis = 0;

			// Does path end in a colon?
			if (lister->cur_buffer->buf_Path[strlen(lister->cur_buffer->buf_Path) - 1] == ':')
				dis = 1;

			// Do disable
			off_item(item, dis);
		}
	}

	// Open icon (disabled when busy or nothing selected)
	if ((item = find_menu_item(menu, MENU_ICON_OPEN)))
	{
		off_item(item, busy || !sel);
	}

	// Information (disabled when busy or nothing selected)
	if ((item = find_menu_item(menu, MENU_ICON_INFO)))
	{
		off_item(item, busy || !sel);
	}

	// Snapshot icon (disabled when nothing selected)
	if ((item = find_menu_item(menu, MENU_ICON_SNAPSHOT_ICON)))
	{
		off_item(item, !sel);
	}

	// Unsnapshot (disabled when busy or nothing selected)
	if ((item = find_menu_item(menu, MENU_ICON_UNSNAPSHOT)))
	{
		off_item(item, busy || !sel);
	}

	// Leave out (disabled when busy or nothing selected in icon mode)
	if ((item = find_menu_item(menu, MENU_ICON_LEAVE_OUT)))
	{
		off_item(item, busy || (!sel && icon));
	}

	// Rename (disabled when busy or nothing selected in icon mode)
	if ((item = find_menu_item(menu, MENU_ICON_RENAME)))
	{
		off_item(item, busy || (!sel && icon));
	}

	// Delete (disabled when busy or nothing selected in icon mode)
	if ((item = find_menu_item(menu, MENU_ICON_DELETE)))
	{
		off_item(item, busy || (!sel && icon));
	}

	// Reset menu strip
	ResetMenuStrip(lister->window, menu);
}

UWORD lister_listerpopup(Lister *lister, UWORD code)
{
	short a, num = 0;
	UWORD res;
	PopUpHandle *menu;
	PopUpItem *item;
	PopUpExt *ext;

	// Allocate menu handle
	if (!(menu = PopUpNewHandle((IPTR)lister, lister->backdrop_info->callback, &locale)))
		return (UWORD)-1;

	// Build default lister popup
	for (a = 0; lister_popup_data[a]; a += 2)
	{
		if (lister_popup_data[a] == (UWORD)-1)
			PopUpSeparator(menu);
		else if ((item = PopUpNewItem(menu, lister_popup_data[a], lister_popup_data[a + 1], 0)))
		{
			// Kludge for 'lock position'
			if (item->id == MENU_LISTER_LOCK_POS)
				item->flags |= POPUPF_CHECKIT | ((lister->flags & LISTERF_LOCK_POS) ? POPUPF_CHECKED : 0);
		}
	}

#ifdef DOPUS_AXRT
	// In the frame of the window manager the padlock of the title bar is here
	if (lister_host_frame(lister) &&
		(item = PopUpNewItem(menu, (IPTR) "Lock Format", MENU_LISTER_LOCK_FORMAT, POPUPF_STRING)))
		item->flags |= POPUPF_CHECKIT | ((lister->more_flags & LISTERF_LOCK_FORMAT) ? POPUPF_CHECKED : 0);
#endif

	// View modes, so they don't need the menu strip (pointer outside the window)
	PopUpSeparator(menu);
	popup_lister_view_menu(lister, menu);

	// Clear 'separator' flag
	menu->ph_Flags &= ~POPHF_SEP;

	// Lock extension list
	lock_listlock(&GUI->popupext_list, FALSE);

	// Go through list
	for (ext = (PopUpExt *)GUI->popupext_list.list.lh_Head; ext->pe_Node.ln_Succ;
		 ext = (PopUpExt *)ext->pe_Node.ln_Succ)
	{
		// Lister?
		if (ext->pe_Type == POPUP_LISTER2)
		{
			// Check custom handler
			if (!(ext->pe_Flags & POPUPEXTF_HANDLER) ||
				strcmp(ext->pe_Command, lister->cur_buffer->buf_CustomHandler) == 0)
			{
				// Add a separator if needed
				if (!(menu->ph_Flags & POPHF_SEP))
					PopUpSeparator(menu);

				// Allocate item
				if ((item = PopUpNewItem(menu, (IPTR)ext->pe_Menu, MENU_EXTENSION + num, POPUPF_STRING)))
				{
					// Set data pointer
					item->data = ext;
					++num;
				}
			}
		}
	}

	// Do popup menu
	item = 0;
	if ((res = lister_popup_menu(lister, lister->window, &menu->ph_Menu, &item, code)) != (UWORD)-1 &&
		res >= MENU_EXTENSION)
	{
		// Got valid pointer?
		if (item && item->data)
		{
			PopUpExt *ext = (PopUpExt *)item->data;

			// Custom handler in lister?
			if (strcmp(lister->cur_buffer->buf_CustomHandler, ext->pe_Command) == 0)
			{
				// Send message
				rexx_handler_msg(
					0, lister->cur_buffer, RXMF_WARN, HA_String, 0, ext->pe_Menu, HA_Value, 1, lister, TAG_END);
			}

			// Normal extension
			else
			{
				// Call popup function
				popup_run_func(item->data, 0, 0, lister);
			}

			// Clear result code
			res = (UWORD)-1;
		}
	}

	// Unlock extension list
	unlock_listlock(&GUI->popupext_list);

	// Free menu data
	PopUpFreeHandle(menu);
	return res;
}

#ifdef DOPUS_AXRT
enum { PATH_MENU_SELECT_ALL = 1, PATH_MENU_COPY, PATH_MENU_COPY_PATH };

// Is the window coordinate over the gadget? (placed by its GFLG_REL* flags)
static BOOL lister_over_gadget(struct Window *window, struct Gadget *gadget, short x, short y)
{
	UWORD flags = DOPUS_ATOMIC_LOAD(gadget->Flags);
	short left = gadget->LeftEdge + ((flags & GFLG_RELRIGHT) ? window->Width - 1 : 0);
	short top = gadget->TopEdge + ((flags & GFLG_RELBOTTOM) ? window->Height - 1 : 0);
	short width = gadget->Width + ((flags & GFLG_RELWIDTH) ? window->Width : 0);
	short height = gadget->Height + ((flags & GFLG_RELHEIGHT) ? window->Height : 0);

	return x >= left && y >= top && x < left + width && y < top + height;
}

// Text to the clipboard (the Linux clipboard)
void lister_clip_text(char *text, long length)
{
	struct ClipHandle *clip;

	if ((clip = OpenClipBoard(0)))
	{
		WriteClipString(clip, text, length);
		CloseClipBoard(clip);
	}
}

// The menu looks like the other pop-up menus of the lister. Select All and
// Copy work on the text of the field, Copy Path gives the Linux path of the
// directory it shows. A right click in a field being edited ends the editing
// (strgclass); the field keeps its selection for the menu and takes the
// editing up again after it.
BOOL lister_path_popup(Lister *lister, struct IntuiMessage *msg)
{
	struct Gadget *fields[LISTER_DUAL_SIDES] = {0}, *field = 0;
	DirBuffer *buffers[LISTER_DUAL_SIDES] = {0}, *buffer = 0;
	struct StringInfo *info;
	PopUpHandle *menu;
	PopUpItem *item;
	IPTR saved = 0;
	char *host;
	short side, anchor, cursor, start, end, length;
	BOOL editing, disabled, have_path = FALSE;
	UWORD res;

	if (!lister->window || !(lister->flags & LISTERF_PATH_FIELD) || lister->hot_name_req || lister->filter_name_req)
		return FALSE;

	// The field under the pointer and the buffer it shows
	if (!lister_dual_path_fields(lister, fields, buffers))
	{
		fields[0] = lister->path_field;
		buffers[0] = lister->cur_buffer;
	}
	for (side = 0; side < LISTER_DUAL_SIDES && !field; side++)
	{
		if (fields[side] && lister_over_gadget(lister->window, fields[side], msg->MouseX, msg->MouseY))
		{
			field = fields[side];
			buffer = buffers[side];
		}
	}
	if (!field)
		return FALSE;

	info = (struct StringInfo *)field->SpecialInfo;
	length = strlen((char *)info->Buffer);
	disabled = (DOPUS_ATOMIC_LOAD(field->Flags) & GFLG_DISABLED) != 0;

	// Was it this click that ended the editing?
	GetAttr(GTCustom_MenuSelection, (Object *)field, &saved);
	editing = !disabled && GTSEL_TIME(saved) == GTSEL_STAMP(msg->Seconds, msg->Micros);
	anchor = editing ? GTSEL_ANCHOR(saved) : length;
	cursor = editing ? GTSEL_CURSOR(saved) : length;
	if (anchor < 0 || anchor > length || cursor < 0 || cursor > length)
		anchor = cursor = length;
	start = (anchor < cursor) ? anchor : cursor;
	end = (anchor < cursor) ? cursor : anchor;

	// No Linux path for a device or buffer list, or a custom handler's
	// (FTP) path, which is no volume of the runtime
	if ((host = AllocVec(DOPUS_PATH_SIZE, MEMF_CLEAR)) && buffer && buffer->buf_ExpandedPath[0] &&
		!buffer->buf_CustomHandler[0] && !(buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST)))
		have_path = linux_host_path(buffer->buf_ExpandedPath, host, DOPUS_PATH_SIZE);

	if (!(menu = PopUpNewHandle((IPTR)lister, lister->backdrop_info->callback, &locale)))
	{
		FreeVec(host);
		return TRUE;
	}
	if ((item = PopUpNewItem(menu, MSG_ICON_SELECT_ALL_MENU, PATH_MENU_SELECT_ALL, POPUPF_LOCALE)) &&
		(disabled || !length))
		item->flags |= POPUPF_DISABLED;
	if ((item = PopUpNewItem(menu, MSG_COPY, PATH_MENU_COPY, POPUPF_LOCALE)) && end <= start)
		item->flags |= POPUPF_DISABLED;
	PopUpSeparator(menu);
	if ((item = PopUpNewItem(menu, MSG_LISTER_COPY_PATH, PATH_MENU_COPY_PATH, POPUPF_LOCALE)) && !have_path)
		item->flags |= POPUPF_DISABLED;

	// A right click on an inactive lister arrives through commodities; the
	// pop-up needs the window to receive motion and keys after release
	if (!(DOPUS_ATOMIC_LOAD(lister->window->Flags) & WFLG_WINDOWACTIVE))
		ActivateWindow(lister->window);
	item = 0;
	res = lister_popup_menu(lister, lister->window, &menu->ph_Menu, &item, MENUDOWN);
	PopUpFreeHandle(menu);

	if (res == PATH_MENU_SELECT_ALL)
	{
		anchor = 0;
		cursor = length;
		editing = TRUE;
	}
	else if (res == PATH_MENU_COPY)
		lister_clip_text((char *)info->Buffer + start, end - start);
	else if (res == PATH_MENU_COPY_PATH)
		lister_clip_text(host, -1);
	FreeVec(host);

	if (editing)
	{
		SetGadgetAttrs(field, lister->window, 0, GTCustom_Selection, GTSEL_PACK(anchor, cursor), TAG_END);
		ActivateGadget(field, lister->window, 0);
	}
	return TRUE;
}
#endif
