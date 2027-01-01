/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software
Copyright 2012-2013 DOPUS5 Open Source Team
Copyright 2023-2026 Dimitris Panokostas (dopus5 fork)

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
	#include "linux_lister_nav.h"
	#include "linux_xdnd.h"
#endif
#ifdef DOPUS_AXRT
	#include "linux_path_text_host.h"
	#include "linux_trash_view.h"
#endif

#ifdef __AROS__
	// Raw key codes of the Home, End, Page Up and Page Down keys of a PC
	// keyboard on AROS (devices/rawkeycodes.h)
	#ifndef RAWKEY_HOME
		#define RAWKEY_HOME 0x70
	#endif
	#ifndef RAWKEY_END
		#define RAWKEY_END 0x71
	#endif
	#ifndef RAWKEY_PAGEUP
		#define RAWKEY_PAGEUP 0x48
	#endif
	#ifndef RAWKEY_PAGEDOWN
		#define RAWKEY_PAGEDOWN 0x49
	#endif
#endif

// Lines a notch of the mouse wheel scrolls
int lister_configured_wheel_scroll_lines(void)
{
	int scroll_line = environment->env->env_wheel_scroll_lines;

	if (scroll_line < 1)
		scroll_line = 1;

	return scroll_line;
}

static void lister_handle_vertical_scroll_key(Lister *lister, UWORD code, int scroll_line)
{
	DirBuffer *buffer = lister->cur_buffer;

	switch (code)
	{
	case KEY_CURSORUP:

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Move selector up
			if (set_list_selector(lister, lister->selector_pos - scroll_line))
				break;
		}

		// Scroll up
		lister_scroll(lister, 0, -scroll_line);
		break;

	case PAGEUP:

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Move selector to top if necessary
			if (set_list_selector(lister, 0))
				break;
		}

	// Home
	case HOME:

		// If already at the top of the list, break
		if (buffer->buf_VertOffset == 0)
		{
			// Make sure selector is at the top
			if (lister->flags & LISTERF_KEY_SELECTION)
			{
				// Move to top of page
				set_list_selector(lister, 0);
			}
			break;
		}

		// Home?
		if (code == HOME)
			buffer->buf_VertOffset = 0;

		// Otherwise page up
		else
		{
			buffer->buf_VertOffset -= lister->text_height - 1;
			if (buffer->buf_VertOffset < 0)
				buffer->buf_VertOffset = 0;
		}

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Erase old selector
			show_list_selector(lister, lister->selector_pos, 1);
		}

		// Refresh scroller and window
		lister_update_slider(lister, SLIDER_VERT);
		lister_display_dir(lister);

		// Move selector to the top of the page
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			set_list_selector(lister, 0);
			show_list_selector(lister, lister->selector_pos, 0);
		}
		break;

	case KEY_CURSORDOWN:

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Move selector down
			if (set_list_selector(lister, lister->selector_pos + scroll_line))
				break;
		}

		// Scroll down
		lister_scroll(lister, 0, scroll_line);
		break;

	case PAGEDOWN:

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Move selector to bottom if necessary
			if (set_list_selector(lister, 0xffff))
				break;
		}

	// End
	case END:

		// If already at the bottom of the list, break
		if (buffer->buf_VertOffset + lister->text_height >= lister_total_lines(buffer))
		{
			// Make sure selector is at the bottom
			if (lister->flags & LISTERF_KEY_SELECTION)
			{
				// Move to bottom of page
				set_list_selector(lister, 0xffff);
			}
			break;
		}

		// End?
		if (code == END)
			buffer->buf_VertOffset = lister_total_lines(buffer) - lister->text_height;

		// Otherwise page down
		else
		{
			buffer->buf_VertOffset += lister->text_height - 1;
			if (buffer->buf_VertOffset + lister->text_height > lister_total_lines(buffer))
				buffer->buf_VertOffset = lister_total_lines(buffer) - lister->text_height;
			if (buffer->buf_VertOffset < 0)
				buffer->buf_VertOffset = 0;
		}

		// In key selection mode?
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			// Erase old selector
			show_list_selector(lister, lister->selector_pos, 1);
		}

		// Refresh scroller and window
		lister_update_slider(lister, SLIDER_VERT);
		lister_display_dir(lister);

		// Move selector to the bottom of the page
		if (lister->flags & LISTERF_KEY_SELECTION)
		{
			set_list_selector(lister, 0xffff);
			show_list_selector(lister, lister->selector_pos, 0);
		}
		break;
	}
}

// A right double-click edits the format or raises the progress window.
// On Linux, leave the click to the file menu if neither action applies.
static void lister_right_click(Lister *lister, short x, short y)
{
	BOOL configure = !(lister->flags & LISTERF_LOCK) && !(environment->env->lister_options & LISTEROPTF_2XCLICK);

	if (
#ifdef DOPUS_AXRT
		(configure || lister->progress_window) &&
#endif
		DoubleClick(lister->rmb_old_seconds, lister->rmb_old_micros, lister->seconds, lister->micros))
	{
		if (configure)
			lister_configure(lister_dual_active_side(lister));
		else if (lister->progress_window)
			ShowProgressWindow(lister->progress_window, 0, 0);
		return;
	}

	lister->rmb_old_seconds = lister->seconds;
	lister->rmb_old_micros = lister->micros;
	select_rmb_scroll(lister_dual_active_side(lister), x, y);
}

static BOOL lister_accepts_keys(const Lister *lister)
{
	return !(lister->flags & LISTERF_LOCK) &&
		   (!(lister->flags & LISTERF_VIEW_ICONS) || (lister->flags & LISTERF_ICON_ACTION));
}

static void lister_resize_column(Lister *lister)
{
	DirBuffer *buffer = lister->cur_buffer;
	TitleBox *box = &lister->title_boxes[lister->title_click];
	// Empty fields can be skipped. Use the field actually drawn.
	short num = box->tb_Item;
	short left = box->tb_Left;
	short pos;

	if (num < 0 || num >= DISPLAY_LAST || left < 0)
		return;
#ifdef DOPUS_AXRT
	// Measure from its unclipped left edge, even for a stretched title
	if (buffer->buf_HorizOffset > box->tb_Position)
		left -= buffer->buf_HorizOffset - box->tb_Position;
#else
	left = box->tb_Right - buffer->buf_FieldWidth[num];
#endif
	pos = lister->title_drag_x - left + 1;
#ifdef DOPUS_AXRT
	if (lister->title_drag_x < box->tb_Right - 1 || lister->title_drag_x > box->tb_Right + 1)
#else
	if (pos < buffer->buf_FieldWidth[num] - 1 || pos > buffer->buf_FieldWidth[num] + 1)
#endif
	{
		if (!(lister->more_flags & LISTERF_PROP_FONT))
		{
			short cell = lister->text_area.rast.TxWidth;
			pos = ((pos + cell - 1) / cell) * cell;
		}
#ifndef DOPUS_AXRT
		if (pos == buffer->buf_FieldWidth[num])
		{
			lister_title_highlight_sep(lister);
			return;
		}
#endif
		buffer->buf_FieldWidth[num] = pos;
		buffer->buf_CustomWidthFlags |= 1 << num;
		lister_refresh_display(lister, REFRESHF_SLIDERS);
		return;
	}

	lister_title_highlight_sep(lister);
	if (DoubleClick(lister->sep_old_seconds, lister->sep_old_micros, lister->seconds, lister->micros))
	{
		if (buffer->buf_CustomWidthFlags & (1 << num))
		{
			buffer->buf_CustomWidthFlags &= ~(1 << num);
			lister_refresh_display(lister, REFRESHF_SLIDERS);
		}
	}
	else
	{
		lister->sep_old_seconds = lister->seconds;
		lister->sep_old_micros = lister->micros;
	}
}

// Process lister IDCMP messages
// A click on the name of a lister, in its status bar: source, destination
// (Shift), locked (Control) or off (Alt)
void lister_name_click(Lister *lister, UWORD qual)
{
	// Alt turns lister off
	if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
	{
		lister_do_function(lister, MENU_LISTER_OFF);
	}

	// Control does locking
	else if (qual & IEQUALIFIER_CONTROL)
	{
		// Is lister already locked?
		if (lister->flags & LISTERF_SOURCEDEST_LOCK)
			lister_do_function(lister, MENU_LISTER_UNLOCK);

		// Otherwise, lock lister
		else
		{
			// Lock as destination
			if (lister->flags & LISTERF_DEST || (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)))
				lister_do_function(lister, MENU_LISTER_LOCK_DEST);

			// Lock as source
			else
				lister_do_function(lister, MENU_LISTER_LOCK_SOURCE);
		}
	}

	// Otherwise, lister must be unlocked to do anything
	else if (!(lister->flags & LISTERF_SOURCEDEST_LOCK))
	{
		// Normal selection - destination if shift is down
		if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
			lister_do_function(lister, MENU_LISTER_DEST);

		// Otherwise, select as source
		else
			lister_do_function(lister, MENU_LISTER_SOURCE);
	}

	// Update window free space
	lister_refresh_name(lister);
}

// The menu of the command button of a lister (the Lister menu): the
// function chosen runs on the lister
void lister_command_popup(Lister *lister, UWORD code, UWORD qualifier)
{
	PopUpHandle *menu;
	PopUpItem *item;
	UWORD res;

	// The menu points into the button bank, which the main process replaces
	GetSemaphore(&GUI->lister_menu_lock, SEMF_SHARED, 0);

	// Do pop-up menu; the item chosen must not be a sub-item header
	if ((menu = popup_from_bank(GUI->lister_menu, 0)) &&
		(res = lister_popup_menu(lister, lister->window, &menu->ph_Menu, &item, code)) != (UWORD)-1 && item &&
		!(item->flags & POPUPF_SUB))
	{
		Cfg_Function *function = (Cfg_Function *)item->data;

		// Help?
		if (res & POPUP_HELPFLAG)
			help_button_help(0, function, qualifier, 0, 0);

		// Otherwise launch function
		else
			function_launch_quick(FUNCTION_RUN_FUNCTION, function, lister_dual_active_side(lister));
	}
	PopUpFreeHandle(menu);

	// Release menu lock
	FreeSemaphore(&GUI->lister_menu_lock);
}

#ifdef DOPUS_AXRT
// The default bank binds Ctrl+C to an immediate copy to the other
// lister. A file list uses the clipboard instead. Editors have first say.
static char lister_control_key(struct IntuiMessage *msg)
{
	char plain = 0;
	if (QualValid(msg->Qualifier) != IEQUALIFIER_CONTROL || (msg->Code & IECODE_UP_PREFIX) ||
		(msg->Qualifier & IEQUALIFIER_REPEAT) || !ConvertRawKey(msg->Code, 0, &plain))
		return 0;
	return tolower((unsigned char)plain);
}
#endif

// In an icon view, typing selects an icon by name. TRUE if the key was used.
static BOOL lister_type_select(Lister *lister, struct IntuiMessage *msg)
{
	return lister->flags & LISTERF_VIEW_ICONS && backdrop_type_select(lister->backdrop_info, msg, 1);
}

// Code for releasing the held button: that of the toolbar button, or the left one
static UWORD lister_button_up_code(Lister *lister)
{
	if (lister->tool_sel != -1 && lister->tool_button)
		return lister->tool_button | IECODE_UP_PREFIX;
	return SELECTUP;
}

// Characters of a field title that fit in a width, which can be nothing
static short lister_title_fit(struct RastPort *rp, char *text, short width, struct TextExtent *extent)
{
	return (width > 0) ? TextFit(rp, text, strlen(text), extent, 0, 1, width, rp->TxHeight) : 0;
}

void lister_process_msg(Lister *lister, struct IntuiMessage *msg)
{
	struct Gadget *gadget;
	BOOL key_ok;

#ifdef DOPUS_AXRT
	if (lister_preview_input(lister, msg))
		return;
#endif

	// Get pointer to gadget (if applicable)
	gadget = (struct Gadget *)msg->IAddress;

	key_ok = lister_accepts_keys(lister);

	// Look at message class
	switch (msg->Class)
	{
	// Refresh window
	case IDCMP_REFRESHWINDOW:

		// Refresh display
		lister_refresh(lister,
					   (lister->flags & LISTERF_ICON_ACTION) ? LREFRESH_NOICON | LREFRESH_REFRESH : LREFRESH_REFRESH);
		break;

	// Size/position changed
	case IDCMP_CHANGEWINDOW:
		lister_toolbar_tooltip_hide(lister);
		lister_refresh_callback(IDCMP_CHANGEWINDOW, 0, lister);
		break;

	// Window closed
	case IDCMP_CLOSEWINDOW:

		// Send ourselves a quit message, will handle busy state correctly
		IPC_Command(lister->ipc, IPC_QUIT, 0, 0, 0, 0);
		break;

	// Menu pick
	case IDCMP_MENUPICK:
	case IDCMP_MENUHELP: {
		struct MenuItem *item;
		struct Menu *oldstrip = lister->window->MenuStrip;
		UWORD nextselect;

		// End a direct edit
		lister_end_edit(lister, 0);

		// Get item
		nextselect = msg->Code;
		while ((item = ItemAddress(lister->window->MenuStrip, nextselect)))
		{
			int a;

			// Get next selection
			nextselect = item->NextSelect;

			// Help?
			if (msg->Class == IDCMP_MENUHELP)
			{
				help_menu_help((long)GTMENUITEM_USERDATA(item), 0);
				break;
			}

			// See if we can handle it
			if ((a = lister_do_function(lister, (IPTR)GTMENUITEM_USERDATA(item))) == -1)
			{
				MenuEvent *event;
				APTR menuitem;
				BOOL ok = 0;

				// Lock menu item list
				menuitem = LockAppList();

				// Search list
				while ((menuitem = NextAppEntry(menuitem, APP_MENU)))
				{
					// Match?
					if (menuitem == (APTR)(GTMENUITEM_USERDATA(item)))
					{
						DOpusAppMessage *msg;
						struct MsgPort *port;

						// Set flag
						ok = 1;

						// Lock current buffer
						buffer_lock(lister->cur_buffer, FALSE);

						// Build AppMessage
						if ((msg = alloc_appmsg_files(0, lister->cur_buffer, 1)))
						{
							// Set message type
							msg->da_Msg.am_Type = MTYPE_APPMENUITEM;

							// Get port and info
							port = WB_AppWindowData(
								(struct AppWindow *)menuitem, &msg->da_Msg.am_ID, &msg->da_Msg.am_UserData);

							// Send the message
							PutMsg(port, (struct Message *)msg);
						}

						// Unlock buffer
						buffer_unlock(lister->cur_buffer);
						break;
					}
				}

				// Unlock menu list
				UnlockAppList();

				// If not an AppMenuItem, send to main process
				if (!ok)
				{
					// Allocate event
					if ((event = AllocVec(sizeof(MenuEvent), 0)))
					{
						// Fill out event
						event->id = (IPTR)GTMENUITEM_USERDATA(item);
						event->menu = item;
						event->window = lister->window;

						// Send command to main process
						IPC_Command(&main_ipc, MAIN_MENU_EVENT, 0, 0, event, 0);
					}
				}
			}

			// Is window shut now?
			else if (!lister->window)
				break;

			// Check for valid next
			if (!nextselect || lister->window->MenuStrip != oldstrip)
				break;
		}
	}
	break;

#ifdef IDCMP_EXTENDEDMOUSE
	case IDCMP_EXTENDEDMOUSE:
		if (DOPUS_NATIVE_WHEEL_SUPPORTED() && msg->Code == IMSGCODE_INTUIWHEELDATA)
		{
			struct IntuiWheelData *iwd = (struct IntuiWheelData *)msg->IAddress;

			if (iwd->WheelY < 0)
			{
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					lister_handle_vertical_scroll_key(lister, PAGEUP, 1);
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					lister_handle_vertical_scroll_key(lister, HOME, 1);
				else
				{
					int scroll_line = lister_configured_wheel_scroll_lines();

					lister_scroll(lister, 0, scroll_line * iwd->WheelY);
				}
			}

			else if (iwd->WheelY > 0)
			{
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					lister_handle_vertical_scroll_key(lister, PAGEDOWN, 1);
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					lister_handle_vertical_scroll_key(lister, END, 1);
				else
				{
					int scroll_line = lister_configured_wheel_scroll_lines();

					lister_scroll(lister, 0, scroll_line * iwd->WheelY);
				}
			}
		}
		break;
#endif

	// Key press
	case IDCMP_RAWKEY:

		// Dismiss any toolbar tooltip on keyboard activity
		lister_toolbar_tooltip_hide(lister);

		// Keyboard actions belong to the selected dual panel.
		lister = lister_dual_active_side(lister);

		// Send to editor
		if (lister_edit_key(lister, msg))
			break;

		// Ignore keys if playing with a title button
		if (lister->title_click == -1)
		{
			DirBuffer *buffer;
			Cfg_Function *function;
			BOOL ok = 0;
			char key = 0;
			int scroll_line = 1;

#ifdef DOPUS_AXRT
			char control = lister_control_key(msg);
			if (linux_clipboard_key(lister, control))
				break;
#endif

			// Can we match a function key?
			if ((function = match_function_key(msg->Code, msg->Qualifier, 0, lister, WINDOW_LISTER, 0)))
			{
				// Run function
				function_launch_quick(FUNCTION_RUN_FUNCTION, function, lister_dual_active_side(lister));
				break;
			}

			// Get current buffer
			buffer = lister->cur_buffer;

			// Convert from rawkey
			ConvertRawKey(msg->Code, msg->Qualifier, &key);

#ifdef DOPUS_AXRT
			// Ctrl+H toggles hidden entries when the user has not bound it.
			if (control == 'h')
			{
				environment_set_show_hidden(-1);
				break;
			}

			// Alt+Left and Alt+Right: Back and Forward
			if ((msg->Code == CURSORLEFT || msg->Code == CURSORRIGHT) && (QualValid(msg->Qualifier) & IEQUAL_ANYALT) &&
				!(QualValid(msg->Qualifier) & ~IEQUAL_ANYALT) && !(msg->Qualifier & IEQUALIFIER_REPEAT))
			{
				lister_nav_go(lister, (msg->Code == CURSORLEFT) ? -1 : 1);
				break;
			}
#endif

			// Amiga key down?
			if (msg->Qualifier & IEQUAL_ANYAMIGA)
			{
				// Amiga-space means scroll to first selected entry
				if (!(lister->flags & LISTERF_VIEW_ICONS) && msg->Code == 0x40)
				{
					// Left amiga = first file
					if (msg->Qualifier & IEQUALIFIER_LCOMMAND)
						lister_show_selected(lister, ENTRY_FILE);

					// Right amiga = first directory
					else
						lister_show_selected(lister, ENTRY_DIRECTORY);
				}

				// Copy entry to clipboard?
				else if (msg->Qualifier & IEQUALIFIER_RCOMMAND && (key == 'c' || key == 'C'))
				{
					lister_clip_entries(lister, msg->Qualifier);
				}

				break;
			}

			// Do cursor up mapping
			if (msg->Code == CURSORUP)
			{
				// Map shift/control to page up/home
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					msg->Code = PAGEUP;
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					msg->Code = HOME;
				else
					msg->Code = KEY_CURSORUP;
			}

			// Or cursor down mapping
			else if (msg->Code == CURSORDOWN)
			{
				// Map shift/control to page down/end
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					msg->Code = PAGEDOWN;
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					msg->Code = END;
				else
					msg->Code = KEY_CURSORDOWN;
			}

			// Mouse wheel support
			else if (msg->Code == RAWKEY_WHEEL_UP)
			{
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					msg->Code = PAGEUP;
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					msg->Code = HOME;
				else
				{
					msg->Code = KEY_CURSORUP;
					scroll_line = lister_configured_wheel_scroll_lines();
				}
			}
			else if (msg->Code == RAWKEY_WHEEL_DOWN)
			{
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
					msg->Code = PAGEDOWN;
				else if (msg->Qualifier & IEQUALIFIER_CONTROL)
					msg->Code = END;
				else
				{
					msg->Code = KEY_CURSORDOWN;
					scroll_line = lister_configured_wheel_scroll_lines();
				}
			}

#ifdef __AROS__
			// Home, End, Page Up and Page Down of a PC keyboard (raw key
			// codes of AROS) work as those keys of the Amiga keypad
			else if (msg->Code == RAWKEY_HOME)
				msg->Code = HOME;
			else if (msg->Code == RAWKEY_END)
				msg->Code = END;
			else if (msg->Code == RAWKEY_PAGEUP)
				msg->Code = PAGEUP;
			else if (msg->Code == RAWKEY_PAGEDOWN)
				msg->Code = PAGEDOWN;
#endif

			// Look at key
			switch (msg->Code)
			{
			// Help?
			case 0x5f:
				if (!(msg->Qualifier & VALID_QUALIFIERS))
				{
					help_get_help(
						msg->MouseX + lister->window->LeftEdge, msg->MouseY + lister->window->TopEdge, msg->Qualifier);
				}
				else
					ok = 1;
				break;

			// Cursor up
			case KEY_CURSORUP:
			// Page up
			case PAGEUP:
			// Home
			case HOME:
			// Cursor down
			case KEY_CURSORDOWN:
			// Page down
			case PAGEDOWN:
			// End
			case END:
				lister_handle_vertical_scroll_key(lister, msg->Code, scroll_line);
				break;

			// Cursor left = scroll left
			case CURSORLEFT:
			case 0x2d:

				// If already at the left of the list, break
				if (buffer->buf_HorizOffset == 0)
					break;

				// Control or shift?
				if (msg->Qualifier & (IEQUALIFIER_CONTROL | IEQUAL_ANYSHIFT))
				{
					// Control means to extreme left
					if (msg->Qualifier & IEQUALIFIER_CONTROL)
						buffer->buf_HorizOffset = 0;

					// Otherwise shift means a page left
					else
					{
						buffer->buf_HorizOffset -= lister->text_width;
						if (buffer->buf_HorizOffset < 0)
							buffer->buf_HorizOffset = 0;
					}

					// Refresh window
					lister_refresh_display(lister, REFRESHF_SLIDERS);
					break;
				}

				// Scroll left a position
				lister_scroll(lister, -1, 0);
				break;

			// Cursor right = scroll right
			case CURSORRIGHT:
			case 0x2f:

				// If already at the right of the list, break
				if (buffer->buf_HorizOffset >= buffer->buf_HorizLength - lister->text_width)
					break;

				// Control or shift?
				if (msg->Qualifier & (IEQUALIFIER_CONTROL | IEQUAL_ANYSHIFT))
				{
					// Control means full right
					if (msg->Qualifier & IEQUALIFIER_CONTROL)
						buffer->buf_HorizOffset = 0xffff;

					// Otherwise shift means a page right
					else
						buffer->buf_HorizOffset += lister->text_width;

					// Refresh window
					lister_refresh_display(lister, REFRESHF_SLIDERS);
					break;
				}

				// Scroll right a position
				lister_scroll(lister, 1, 0);
				break;

			// Space toggles keyboard selection
			case 0x40:
				if (!(lister->flags & LISTERF_LOCK))
				{
					// Toggle flag
					DOPUS_ATOMIC_XOR(lister->flags, LISTERF_KEY_SELECTION);

					// Initialise area with new size
					lister_init_filelist(lister);
					lister_init_lister_area(lister);

					// Refresh display
					lister->selector_pos = 0;
					lister_refresh_display(lister, REFRESHF_SLIDERS);
				}
				break;

			// Tab activates the next panel/window
			case 0x42: {
				IPCData *next;
				Lister *nextlister;

				if (lister_dual_one_window(lister))
				{
					lister_dual_activate_other(lister);
					break;
				}

				// Get the next window
				lock_listlock(&GUI->lister_list, FALSE);
				next = lister->ipc;
				do
				{
					next = (IPCData *)next_node(&GUI->lister_list.list,
												(struct Node *)&next->node,
												(msg->Qualifier & IEQUAL_ANYSHIFT) ? -1 : 1);
					nextlister = IPCDATA(next);
				} while ((nextlister != lister && (nextlister->flags & LISTERF_SOURCEDEST_LOCK)) ||
						 !nextlister->window);
				unlock_listlock(&GUI->lister_list);

				// Make that window active
				if (nextlister && nextlister != lister)
					IPC_Command(nextlister->ipc, LISTER_MAKE_SOURCE, 0, 0, 0, 0);
			}
			break;

			// Enter
			case 0x43:

				// Enter does double-click in key selection mode
				if (!(lister->flags & LISTERF_LOCK) && lister->flags & LISTERF_KEY_SELECTION)
				{
					// Select this item
					select_key_select(lister, 1);
				}
				break;

			// Return
			case 0x44:

				// In key selection mode?
				if (!(lister->flags & LISTERF_LOCK) && lister->flags & LISTERF_KEY_SELECTION)
				{
					// Toggle this item
					if (select_key_select(lister, 0))
					{
						// Move selector down one
						if (!(set_list_selector(lister,
												lister->selector_pos + ((msg->Qualifier & IEQUAL_ANYSHIFT) ? -1 : 1))))
						{
							// Move up a line?
							if (msg->Qualifier & IEQUAL_ANYSHIFT)
								lister_scroll(lister, 0, -1);

							// Move down a line
							else
								lister_scroll(lister, 0, 1);
						}
					}
					break;
				}

				// Activate path field
				if (key_ok && !lister_dual_activate_pathfield(lister))
					ActivateStrGad(lister->path_field, lister->window);
				break;

			// Escape
			case 0x45:

				// With shift, closes window
				if (msg->Qualifier & IEQUAL_ANYSHIFT)
				{
					// Send ourselves a quit message, will handle busy state correctly
					IPC_Command(lister->ipc, IPC_QUIT, 0, 0, 0, 0);
					break;
				}

				// Busy/locked?
				if (lister->flags & (LISTERF_BUSY | LISTERF_LOCK))
				{
					// Aborts
					lister_send_abort(lister);
				}

				// Otherwise, in key selection mode?
				else if (lister->flags & LISTERF_KEY_SELECTION &&
						 environment->env->lister_options & LISTEROPTF_EDIT_BOTH)
				{
					// Start edit
					lister_start_edit(lister, -1, lister->selector_pos, -2);
				}
				break;

			// Backspace does parent
			case 0x41:
				if (key_ok)
					lister_do_function(lister, MENU_LISTER_PARENT);
				break;

			// delete does edit
			case 0x46:
				if (key_ok)
					lister_configure(lister_dual_active_side(lister));
				break;

			// F10 means window to front
			case 0x59:
				WindowToFront(lister->window);
				break;

			// Default
			default:
				ok = !lister_type_select(lister, msg);
				break;
			}

			// Nothing so far?
			if (ok && key_ok)
			{
				// Look at vanilla key
				switch (key)
				{
				// / does parent
				case '/':
					lister_do_function(lister, MENU_LISTER_PARENT);
					break;

				// ? does parent in new window
				case '?':
					lister_do_function(lister, MENU_LISTER_PARENT_NEW);
					break;

				// : does root in new window
				case ':':
					lister_do_function(lister, MENU_LISTER_ROOT_NEW);
					break;

				// ; does root
				case ';':
					lister_do_function(lister, MENU_LISTER_ROOT);
					break;

				// * does select
				case '*':
					function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_select, lister_dual_active_side(lister));
					break;

				// ( does all
				case '(':
					select_global_state(lister_dual_active_side(lister), 1);
					lister_refresh_display(lister, (lister->flags & LISTERF_ICON_ACTION) ? REFRESHF_ICONS : 0);
					break;

				// ) does none
				case ')':
					select_global_state(lister_dual_active_side(lister), 0);
					lister_refresh_display(lister, (lister->flags & LISTERF_ICON_ACTION) ? REFRESHF_ICONS : 0);
					break;

				// - does toggle
				case '-':
					select_global_toggle(lister_dual_active_side(lister));
					lister_refresh_display(lister, (lister->flags & LISTERF_ICON_ACTION) ? REFRESHF_ICONS : 0);
					break;

				// + does device list
				case '+':
					function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_devicelist, lister_dual_active_side(lister));
					break;

				// . does buffer list
				case '.':
					function_launch_quick(FUNCTION_RUN_FUNCTION, def_function_cachelist, lister_dual_active_side(lister));
					break;

				// = returns from special buffer
				case '=':
					if (check_special_buffer(lister, 1))
						lister_show_buffer(lister, lister->cur_buffer, 1, 1);
					break;

				// \ does reselect
				case '\\':
					// Do reselection
					lister = lister_dual_active_side(lister);
					buffer_lock(lister->cur_buffer, FALSE);
					DoReselect(&lister->reselect, lister, 1);
					buffer_unlock(lister->cur_buffer);

					// Refresh
					lister_refresh_display(lister, (lister->flags & LISTERF_ICON_ACTION) ? REFRESHF_ICONS : 0);
					select_show_info(lister, 1);
					break;

				// No match
				default:

					// Don't do anything for device lists, etc
					if (lister->cur_buffer == lister->special_buffer)
						break;

					// Valid key (and not control)?
					if (msg->Code < 0x40 && !(msg->Qualifier & IEQUALIFIER_CONTROL))
					{
						// Is key printable?
						if (isprint(key))
						{
							// Extended key selection, and not alt?
							if (environment->env->settings.general_flags & GENERALF_EXTENDED_KEY &&
								!(msg->Qualifier & IEQUAL_ANYALT))
							{
								// Show hot name requester
								lister_add_hotname(lister, key);
							}

							// Do immediate scroll
							else
							{
								// Build hot buffer
								lister->hot_name[0] = key;
								lister->hot_name[1] = 0;

								// Do scroll
								lister_handle_hotname(lister);
							}
						}
					}
					break;
				}
			}
		}
		break;

	// Window activated
	case IDCMP_ACTIVEWINDOW:

		// Set pointer to current lister only if not minimized to titlebar
		if (!(lister->more_flags & LISTERF_TITLEBARRED))
		{
			DOPUS_ATOMIC_STORE(GUI->current_lister, lister);
#ifdef DOPUS_AXRT
			linux_trash_view_lister_active(lister);
#endif
		}

		/*
					// Is lister busy, and do we have a known locker?
					if (lister->flags&LISTERF_BUSY && lister->locker_ipc)
					{
						// Send activate command
						IPC_Command(lister->locker_ipc,IPC_ACTIVATE,0,0,0,0);
						break;
					}
		*/

		// Make sure progress bar is visible
		if (lister->progress_window)
			ShowProgressWindow(lister->progress_window, 0, 0);

		// See if buffer needs to be re-read
		if (!(lister->flags & LISTERF_LOCK))
		{
			lister_check_old_buffer(lister, 0);
		}
		break;

	// Mouse move
	case IDCMP_MOUSEMOVE:

		// Playing with a toolbar button?
		if (lister->flags & LISTERF_TOOLBAR && lister->tool_sel != -1)
		{
			lister_toolbar_click(lister, msg->MouseX, msg->MouseY, 0, 0);
			break;
		}

		// Playing with a title button?
		if (lister->title_click != -1)
		{
			// Dragging separator?
			if (lister->title_sel == 2)
			{
				// Check it's not been dragged too far left
				if (lister->window->MouseX > lister->title_boxes[lister->title_click].tb_Left + 7)
				{
					// Remove old separator
					lister_title_highlight_sep(lister);

					// Show new separator
					lister->title_drag_x = lister->window->MouseX;
					lister_title_highlight_sep(lister);
				}
			}

			// Dragging already?
			else if (lister->drag_info)
			{
				// Show Image
				ShowDragImage(lister->drag_info,
							  lister->window->MouseX - lister->title_click_x,
							  lister->window->MouseY - lister->title_click_y);
			}

			// Moved far enough from click spot?
			else if (msg->MouseX < lister->title_click_x - 1 || msg->MouseX > lister->title_click_x + 1 ||
					 msg->MouseY < lister->title_click_y - 1 || msg->MouseY > lister->title_click_y + 1)
			{
				short item;

				// Cache item
				item = lister->title_click;

				// Fix box highlighting
				lister_title_highlight(lister, item, 0);

				// Allocate DragInfo
				if ((lister->drag_info =
						 GetDragInfo(lister->window,
									 lister->window->RPort,
									 lister->title_boxes[item].tb_Right - lister->title_boxes[item].tb_Left + 1,
									 lister->title_area.box.Height,
									 DRAGF_NEED_GELS | DRAGF_CUSTOM)))
				{
					struct RastPort *rp;
					struct Rectangle rect;
					struct TextExtent extent;
					char *text;
					short tlen;

					// Want opaque image, and no layer locking
					lister->drag_info->flags |= DRAGF_OPAQUE | DRAGF_NO_LOCK;

					// Cache rastport
					rp = &lister->drag_info->drag_rp;

					// Draw border
					rect.MinX = 0;
					rect.MinY = 0;
					rect.MaxX = lister->drag_info->width - 1;
					rect.MaxY = lister->drag_info->height - 1;
					do3dbox(rp, &rect, FALSE);

					// Set drag font
					SetFont(rp, lister->window->WScreen->RastPort.Font);

					// Get text and length to display
					text = lister_title_string(lister->cur_buffer, lister->title_boxes[item].tb_ItemNum);
					tlen = lister_title_fit(rp, text, RECTWIDTH(&rect) - 8, &extent);

					// Show text
					SetAPen(rp, LISTER_DRAW_INFO->dri_Pens[TEXTPEN]);
					Move(rp, 4, rp->TxBaseline + 1);
					Text(rp, text, tlen);

					/*
											// Get drag image
											GetDragImage(
												lister->drag_info,
												lister->title_boxes[item].tb_Left,
												lister->title_area.box.Top);
					*/

					// Get mask
					GetDragMask(lister->drag_info);

					// Get offset
					lister->title_click_x = msg->MouseX - lister->title_boxes[item].tb_Left;
					lister->title_click_y = msg->MouseY - lister->title_area.box.Top;

					// Show Image
					ShowDragImage(
						lister->drag_info, msg->MouseX - lister->title_click_x, msg->MouseY - lister->title_click_y);
				}

				// Failed, so stop clicking
				else
					lister->title_click = -1;
			}
		}

		// No gadget down?
		if (!lister->down_gadget)
			break;

	// Intuiticks
	case IDCMP_INTUITICKS:

		if (msg->Class == IDCMP_INTUITICKS)
		{
			// Tick toolbar tooltip hover tracking (fires on every active-window tick)
			lister_toolbar_tooltip_tick(lister);

			// No gadget down?
			if (!lister->down_gadget || lister->down_gadget->GadgetID == GAD_VERT_SCROLLER ||
				lister->down_gadget->GadgetID == GAD_HORIZ_SCROLLER)
				break;
		}

		// Fake gadget down
		msg->IAddress = lister->down_gadget;

	// Gadget down
	case IDCMP_GADGETDOWN:

		// End a direct edit
		lister_end_edit(lister, EDITF_KEEP);

		// The path field is a text field: it needs no repeat while held, and
		// while a gadget is down the lister takes no commands (IPC_QUIT
		// included), however long the field stays active
		if (((struct Gadget *)msg->IAddress)->GadgetID == GAD_PATH)
			break;

		// Store gadget
		if (lister->down_gadget != msg->IAddress)
		{
			lister->down_gadget = msg->IAddress;
			ModifyIDCMP(lister->window, lister->window->IDCMPFlags | IDCMP_INTUITICKS);
			DOPUS_ATOMIC_OR(lister->window->Flags, WFLG_REPORTMOUSE);
		}

		// Is gadget selected?
		if (!(DOPUS_ATOMIC_LOAD(lister->down_gadget->Flags) & GFLG_SELECTED))
			break;

		// Look at gadget ID
		switch (lister->down_gadget->GadgetID)
		{
		// Up arrow
		case GAD_VERT_ARROW_UP:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, 0))
				break;
			lister_scroll(lister, 0, -1);
			break;

		// Down arrow
		case GAD_VERT_ARROW_DOWN:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, 0))
				break;
			lister_scroll(lister, 0, 1);
			break;

		// Left arrow
		case GAD_HORIZ_ARROW_LEFT:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, 0))
				break;
			lister_scroll(lister, -1, 0);
			break;

		// Right arrow
		case GAD_HORIZ_ARROW_RIGHT:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, 0))
				break;
			lister_scroll(lister, 1, 0);
			break;

		// Vertical slider
		case GAD_VERT_SCROLLER:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, SLIDER_VERT))
				break;
			lister_pos_slider(lister, SLIDER_VERT);
			break;

		// Horizontal slider
		case GAD_HORIZ_SCROLLER:
			if (lister_dual_handle_scroll_gadget(lister, lister->down_gadget, SLIDER_HORZ))
				break;
			lister_pos_slider(lister, SLIDER_HORZ);
			break;
		}
		break;

	// Gadget released
	case IDCMP_GADGETUP:

		// End a direct edit
		lister_end_edit(lister, 0);

		// Clear down gadget (IDCMP_INTUITICKS stays on for hover tracking)
		lister->down_gadget = 0;
		DOPUS_ATOMIC_AND(lister->window->Flags, ~WFLG_REPORTMOUSE);

		// Look at GadgetID
		switch (gadget->GadgetID)
		{
		// Vertical slider
		case GAD_VERT_SCROLLER:
			if (lister_dual_handle_scroll_gadget(lister, gadget, SLIDER_VERT))
				break;
			lister_pos_slider(lister, SLIDER_VERT);
			break;

		// Horizontal slider
		case GAD_HORIZ_SCROLLER:
			if (lister_dual_handle_scroll_gadget(lister, gadget, SLIDER_HORZ))
				break;
			lister_pos_slider(lister, SLIDER_HORZ);
			break;

		// Path
		case GAD_PATH:
			if (lister_dual_handle_path_gadget(lister, gadget))
				break;

			// Hot name requester shown?
			if (lister->hot_name_req)
			{
				// Remove it
				lister_rem_hotname(lister);
			}

			// Live filter requester shown?
			else if (lister->filter_name_req)
			{
				// Remove it
				lister_rem_filter(lister);
			}

			// Check not locked
			else if (!(lister->flags & LISTERF_LOCK))
			{
				// Custom handler?
				if (lister->cur_buffer->buf_CustomHandler[0])
				{
					// Send message
					rexx_handler_msg(0,
									 lister->cur_buffer,
									 RXMF_WARN,
									 HA_String,
									 0,
									 "path",
									 HA_Value,
									 1,
									 lister,
									 HA_String,
									 2,
									 lister->path_buffer,
									 TAG_END);
					break;
				}

				// Make this window active
				if (!(lister->flags & LISTERF_SOURCEDEST_LOCK))
				{
					// Make us the source
					lister_do_function(lister, MENU_LISTER_SOURCE);

					// If we're not the source now set stored source bit
					if (!(lister->flags & LISTERF_SOURCE))
						DOPUS_ATOMIC_OR(lister->flags, LISTERF_STORED_SOURCE);
				}

				// Check path for FTP
				{
					char *path = lister->path_buffer;
#ifdef DOPUS_AXRT
					// A Linux path typed in reads as a path on ROOT:
					char typed[sizeof(lister->path_buffer)];

					path = (char *)pathtext_read(path, typed, sizeof(typed));
#endif
					if (!(lister_check_ftp(lister, path)))
					{
						// See if path has changed
						if (stricmp(path, lister->cur_buffer->buf_ExpandedPath))
						{
							// Read directory
							read_directory(lister, path, GETDIRF_CANMOVEEMPTY | GETDIRF_CANCHECKBUFS);
						}

						// Same path; force reread
						else
						{
							read_directory(lister, path, 0);
						}
					}
				}
			}
			break;

		// Parent
		case GAD_PARENT:
			lister_do_function(lister,
							   (msg->Qualifier & IEQUAL_ANYSHIFT) ? MENU_LISTER_PARENT_NEW : MENU_LISTER_PARENT);
			break;

		// Iconify
		case GAD_ICONIFY:
			lister_do_function(lister, MENU_LISTER_ICONIFY);
			break;

		// Lock format
		case GAD_LOCK:
			if (DOPUS_ATOMIC_LOAD(gadget->Flags) & GFLG_SELECTED)
				DOPUS_ATOMIC_OR(lister->more_flags, LISTERF_LOCK_FORMAT);
			else
				DOPUS_ATOMIC_AND(lister->more_flags, ~LISTERF_LOCK_FORMAT);
			break;

		// Zoom
		case GAD_ZOOM:
			lister_zoom_window(lister);
			break;
		}
		break;

	// Window made inactive
	case IDCMP_INACTIVEWINDOW:

		// Clear pointer to current lister
		Forbid();
		DOPUS_ATOMIC_CLEAR_IF(GUI->current_lister, lister);
		Permit();

		// Release held button (toolbar RMB/MMB or left button)
		msg->Class = IDCMP_MOUSEBUTTONS;
		msg->Code = lister_button_up_code(lister);
		msg->Qualifier = 0xffff;

		// End a direct edit
		lister_end_edit(lister, 0);

	// Mouse button
	case IDCMP_MOUSEBUTTONS:

#ifdef DOPUS_AXRT
		// A selection between right clicks breaks the double-click sequence.
		if (msg->Code == SELECTDOWN)
			lister->rmb_old_seconds = lister->rmb_old_micros = 0;
#endif
		if (msg->Code == SELECTDOWN && lister_dual_handle_close_button(lister, msg->MouseX, msg->MouseY))
			break;

		// Activate the panel clicked in (not for the button-up faked when the
		// window goes inactive: the mouse is then over another window)
		if (msg->Qualifier != 0xffff)
			lister_dual_activate_at(lister, msg->MouseX, msg->MouseY);

		// Dismiss any toolbar tooltip immediately
		lister_toolbar_tooltip_hide(lister);

		// Pass to editor
		if (lister_edit_key(lister, msg))
			break;

		// Clear down gadget (IDCMP_INTUITICKS stays on for hover tracking)
		lister->down_gadget = 0;

		// Hot name requester open?
		if (lister->hot_name_req)
		{
			// Remove it
			lister_rem_hotname(lister);
		}

		// Live filter requester open?
		if (lister->filter_name_req)
		{
			// Remove it
			lister_rem_filter(lister);
		}

		// Title button selected?
		if (lister->title_click != -1)
		{
			// Button released?
			if (msg->Code == SELECTUP)
			{
				// Turn off mouse movements
				DOPUS_ATOMIC_AND(lister->window->Flags, ~WFLG_REPORTMOUSE);

				// Dragging separator?
				if (lister->title_sel == 2)
				{
					lister_resize_column(lister);
				}

				// Was dragging?
				else if (lister->drag_info)
				{
					// Free drag stuff
					FreeDragInfo(lister->drag_info);
					lister->drag_info = 0;

					// Do drop?
					if (msg->Qualifier != 0xffff)
					{
						// Handle drop
						lister_title_drop(lister, lister->title_click, msg->MouseX, msg->MouseY);
					}
				}

				// Change sort
				else
				{
					// Highlight box back to normal
					lister_title_highlight(lister, lister->title_click, (lister->title_sel == 2) ? -1 : 0);

					// Do sort?
					if (msg->Qualifier != 0xffff)
					{
						// Change sort
						lister_set_sort(lister, lister->title_boxes[lister->title_click].tb_Item, msg->Qualifier);
					}
				}

				// Clear value
				lister->title_click = -1;
			}

			// Cancel title size
			else if (msg->Code == MENUDOWN && lister->title_sel == 2)
			{
				// Remove separator
				lister_title_highlight_sep(lister);
				lister->title_click = -1;
			}

			// Cancel drag
			else if (msg->Code == MENUDOWN && lister->drag_info)
			{
				// Free drag stuff
				FreeDragInfo(lister->drag_info);
				lister->drag_info = 0;

				// Clear value
				lister->title_click = -1;
			}
			break;
		}

#ifdef DOPUS_AXRT
		// A button of the Trash view: pressed, then its command when let go
		// over it (not for the button-up faked when the window goes inactive)
		if (linux_trash_view_bar_click(lister,
									   (msg->Code == SELECTDOWN && (lister->flags & LISTERF_LOCK)) ? 0 : msg->Code,
									   msg->MouseX,
									   msg->MouseY,
									   msg->Qualifier != 0xffff))
			break;
#endif

		// Unless we're playing with a toolbar, turn off mouse movements
		if (!(lister->flags & LISTERF_TOOLBAR) || lister->tool_sel == -1)
			DOPUS_ATOMIC_AND(lister->window->Flags, ~WFLG_REPORTMOUSE);

		// Right button?
		if (msg->Code == MENUDOWN)
		{
			// Click in lister?
			if (point_in_element(&lister->list_area, msg->MouseX, msg->MouseY))
			{
				lister_right_click(lister, msg->MouseX, msg->MouseY);
				break;
			}
		}

		// Click on title?
		else if (lister->more_flags & LISTERF_TITLE && msg->Code == SELECTDOWN &&
				 point_in_element(&lister->title_area, msg->MouseX, msg->MouseY))
		{
			short item, ok = 0;

			// Find which item
			for (item = 0; item < 16; item++)
			{
				// Last item?
				if (lister->title_boxes[item].tb_Left == -1 || lister->title_boxes[item].tb_Item == -1)
				{
					if (ok)
					{
						item = 16;
						break;
					}
					continue;
				}

				// Skip an item?
				if (lister->title_boxes[item].tb_Left == -2)
					continue;

				// Set flag
				ok = 1;

				// Within item?
				if (msg->MouseX >= lister->title_boxes[item].tb_Left &&
					msg->MouseX <= lister->title_boxes[item].tb_Right + 2)
					break;
			}

			// Got one?
			if (item < 16 && lister->title_boxes[item].tb_Item > -1)
			{
				// Remember it
				lister->title_click = item;
				lister->title_click_x = msg->MouseX;
				lister->title_click_y = msg->MouseY;

				// Click is on title separators?
				if (item < 15 && msg->MouseX >= lister->title_boxes[item].tb_Right - 2 &&
					msg->MouseX <= lister->title_boxes[item].tb_Right + 2)
				{
					// Flag indicates separator is selected
					lister->title_sel = 2;
					lister->title_drag_x = lister->title_boxes[item].tb_Right;
				}

				// Normal header item selected
				else
					lister->title_sel = 1;

				// Highlight box
				lister_title_highlight(lister, item, lister->title_sel);

				// Turn on mouse movements
				DOPUS_ATOMIC_OR(lister->window->Flags, WFLG_REPORTMOUSE);
				break;
			}
		}

		// Not locked?
		if (!(lister->flags & LISTERF_LOCK))
		{
#ifdef DOPUS_AXRT
			// Right button over a path field: its own menu
			if (msg->Code == MENUDOWN && lister_path_popup(lister, msg))
				break;
#endif

			// Right button over borders?
			if (msg->Code == MENUDOWN && cx_mouse_outside(lister->window, msg->MouseX, msg->MouseY))
			{
				// Do popup menu
				backdrop_popup(lister->backdrop_info, msg->MouseX, msg->MouseY, msg->Qualifier, 0, 0, 0);
			}

			// Click on toolbar?
			else if (lister->flags & LISTERF_TOOLBAR &&
					 (lister->tool_sel != -1 || point_in_element(&lister->toolbar_area, msg->MouseX, msg->MouseY)))
			{
				// Handle the click
				lister_toolbar_click(lister, msg->MouseX, msg->MouseY, msg->Code, msg->Qualifier);
			}

			// Click on title bar?
			else if (msg->Code == SELECTDOWN && point_in_element(&lister->name_area, msg->MouseX, msg->MouseY))
			{
				lister_name_click(lister, msg->Qualifier);
			}

			// Or click on status display?
			else if (msg->Code == SELECTDOWN && !lister_dual_one_window(lister) &&
					 point_in_element(&lister->status_area, msg->MouseX, msg->MouseY))
			{
				UWORD res;

				// Do pop-up menu
				res = lister_listerpopup(lister, msg->Code);

				// Do function
				if (res != (UWORD)-1)
				{
					// Help?
					if (res & POPUP_HELPFLAG)
						help_menu_help(res & ~POPUP_HELPFLAG, 0);

					// Otherwise call function
					else
						lister_do_function(lister, res);
				}
			}

			// Or on parent button?
			else if (msg->Code == SELECTDOWN && !lister_dual_one_window(lister) &&
					 point_in_element(&lister->parent_area, msg->MouseX, msg->MouseY))
			{
				// Show parent menu
				lister_parent_popup(lister, msg->Code);
			}

			// Command button? (Lister menu)
			else if (msg->Code == SELECTDOWN && point_in_element(&lister->command_area, msg->MouseX, msg->MouseY))
			{
				lister_command_popup(lister, msg->Code, msg->Qualifier);
			}

			// Or click in lister?
			else if (point_in_element(&lister->list_area, msg->MouseX, msg->MouseY))
			{
				// Left button does select
				if (msg->Code == SELECTDOWN)
				{
					select_select_files(lister_dual_active_side(lister), msg->Qualifier, msg->MouseX, msg->MouseY);
				}

				// Middle button does edit, if allowed
				else if (msg->Code == MIDDLEDOWN && environment->env->lister_options & LISTEROPTF_EDIT_MID)
				{
					BPTR lock;
					D_S(struct InfoData, info)

					// Clear flag
					info->id_DiskState = ID_VALIDATED;

					// Lock current path
					if ((lock = Lock("", ACCESS_READ)))
					{
						// Get information
						Info(lock, info);
						UnLock(lock);
					}

					// Disk writeable?
					if (info->id_DiskState == ID_VALIDATED)
					{
						// Activate window if not active
						if (!(DOPUS_ATOMIC_LOAD(lister->window->Flags) & WFLG_WINDOWACTIVE))
							ActivateWindow(lister->window);

						// Start edit
						lister_start_edit(lister, msg->MouseX, msg->MouseY, -1);
					}
				}
			}
		}
		break;
	}
}
