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

// Keys typed closer together than this belong to one name
#define TYPE_SELECT_MS 1500

// Room for the character of a key (a UTF-8 sequence on Linux) and its end
#define TYPE_KEY_SIZE 8

// The name shown under an icon
static char *backdrop_typed_name(BackdropObject *object)
{
	return (object->flags & BDOF_CUSTOM_LABEL) ? object->device_name : object->name;
}

// First icon by name that starts with the typed characters; with "after",
// the one that follows it, icons with the same name in list order
static BackdropObject *backdrop_find_typed(BackdropInfo *info, char *typed, BackdropObject *after)
{
	BackdropObject *object, *found = 0;
	short len = strlen(typed);
	BOOL passed = 0;

	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		if (object == after)
		{
			passed = 1;
			continue;
		}
		if (!object->icon || Strnicmp(backdrop_typed_name(object), typed, len) != 0)
			continue;
		if (after)
		{
			long order = Stricmp(backdrop_typed_name(object), backdrop_typed_name(after));

			if (order < 0 || (order == 0 && !passed))
				continue;
		}
		if (!found || Stricmp(backdrop_typed_name(object), backdrop_typed_name(found)) < 0)
			found = object;
	}

	return found;
}

// Is a function assigned to this key in the window the icons are in?
BOOL backdrop_typed_function(BackdropInfo *info, struct IntuiMessage *msg)
{
	// A held key is still that function's key
	UWORD qual = msg->Qualifier & ~IEQUALIFIER_REPEAT;

	if (info->lister)
		return match_function_key(msg->Code, qual, 0, lister_dual_active_side(info->lister), WINDOW_LISTER, 0) != 0;

	if (info->flags & BDIF_MAIN_DESKTOP)
		return match_function_key(msg->Code, qual, 0, 0, WINDOW_BACKDROP, 0) != 0;

	// Program groups run no functions from keys
	return 0;
}

// Change the selection state of one icon, and redraw it if asked to
static void backdrop_type_state(BackdropInfo *info, BackdropObject *object, short state, BOOL redraw)
{
	if ((object->state ? 1 : 0) != state)
	{
		object->state = state;
		object->flags |= BDOF_STATE_CHANGE;
		if (redraw)
			backdrop_render_object(info, object, BRENDERF_CLIP);
	}
}

// Forget the name being typed and the icon that Return would open
void backdrop_type_forget(BackdropInfo *info)
{
	info->type_buffer[0] = 0;
	info->type_object = 0;
}

// The length of the name that this key continues. What was typed too long ago
// is no part of it.
static short backdrop_type_length(BackdropInfo *info, struct IntuiMessage *msg)
{
	if (info->type_buffer[0] && msg->Seconds - info->type_sec < 3 &&
		(long)(msg->Seconds - info->type_sec) * 1000 + ((long)msg->Micros - (long)info->type_mic) / 1000 <
			TYPE_SELECT_MS)
		return strlen(info->type_buffer);

	info->type_buffer[0] = 0;
	return 0;
}

// A letter beyond ASCII within a name. It can need AltGr, which is an Alt to
// the shortcuts of functions: Alt+A, All, is also a letter in Polish.
static BOOL backdrop_type_altgr(BackdropInfo *info, struct IntuiMessage *msg)
{
#ifdef DOPUS_AXRT
	char key[TYPE_KEY_SIZE];

	return backdrop_type_length(info, msg) && key_utf8_sequence(msg, key, sizeof(key));
#else
	return 0;
#endif
}

// May this key be part of a name, or take a character of it back?
static BOOL backdrop_type_wanted(BackdropInfo *info, struct IntuiMessage *msg)
{
	// Not a key of the main keyboard, or a command?
	if (!info || msg->Code > 0x41 || msg->Qualifier & (IEQUAL_ANYAMIGA | IEQUALIFIER_CONTROL))
		return 0;

	// A busy lister takes no names
	if (info->lister && info->lister->flags & (LISTERF_BUSY | LISTERF_LOCK))
		return 0;

	// Icons are being placed on the desktop?
	if (info->flags & BDIF_MAIN_DESKTOP && DOPUS_ATOMIC_LOAD(GUI->flags2) & GUIF2_ICONPOS)
		return 0;

	// A key assigned to a function keeps its function
	if (backdrop_typed_function(info, msg) && !backdrop_type_altgr(info, msg))
	{
		info->type_buffer[0] = 0;
		return 0;
	}
	return 1;
}

// The printable character of a key as a string in key (TYPE_KEY_SIZE bytes);
// returns its length, 0 if there is none
static short backdrop_type_key(struct IntuiMessage *msg, char *key)
{
	UBYTE ch;
#ifdef DOPUS_AXRT
	short len = key_utf8_sequence(msg, key, TYPE_KEY_SIZE - 1);

	key[len] = 0;
	if (len)
		return len;
#endif

	ConvertRawKey(msg->Code, msg->Qualifier, key);
	ch = (UBYTE)key[0];
	return ch >= ' ' && (ch <= '~' || ch > 0xa0);
}

// Can this character begin a name? Others have uses of their own then.
static BOOL backdrop_type_letter(const char *key)
{
	return (UBYTE)key[0] >= 0x80 || isalnum((UBYTE)key[0]);
}

// Take the last character off a name
static void backdrop_type_back(char *typed, short len)
{
#ifdef DOPUS_AXRT
	typed[UTF8Previous(typed, len)] = 0;
#else
	typed[len - 1] = 0;
#endif
}

// The icon for a name that ends in the character just typed (key, empty after
// a backspace). The same first letter once more, straight away or after a
// pause, steps on to the next icon that has it.
static BackdropObject *backdrop_type_match(BackdropInfo *info, char *typed, const char *key)
{
	BackdropObject *match = 0, *current = find_backdrop_object(info, info->type_object);
	short key_len = strlen(key), before = strlen(typed) - key_len;
	BOOL step = 0;

	if (key_len && current && Strnicmp(backdrop_typed_name(current), typed, 1) == 0)
	{
		if (!before)
			step = current->state || info->flags & BDIF_KEY_SELECTION;
		else if (before == key_len && Strnicmp(key, typed, key_len) == 0 && !backdrop_find_typed(info, typed, 0))
		{
			typed[key_len] = 0;
			step = 1;
		}
	}

	// Past the last one, or a name found afresh
	if (step)
		match = backdrop_find_typed(info, typed, current);
	return match ? match : backdrop_find_typed(info, typed, 0);
}

// In keyboard selection mode, move the cursor to an icon
static void backdrop_type_cursor(BackdropInfo *info, BackdropObject *match)
{
	BackdropObject *object = find_backdrop_object(info, info->current_sel_object);

	if (object && object != match)
	{
		object->flags &= ~BDOF_SELECTED;
		backdrop_render_object(info, object, BRENDERF_CLIP);
	}
	backdrop_make_visible(info, match);
	match->flags |= BDOF_SELECTED;
	backdrop_render_object(info, match, BRENDERF_CLIP);
	info->current_sel_object = match;
}

// Make an icon the only selected one
static void backdrop_type_only(BackdropInfo *info, BackdropObject *match)
{
	BackdropObject *object;
	short count = 0;

	// Count the others that are selected
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		if (object != match && object->icon && object->state)
			++count;
	}

	// Deselect them, redrawing each only if they are few
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		if (object != match && object->icon)
			backdrop_type_state(info, object, 0, count < 4);
	}

	// Forget a tool that was selected before, or Return would open that; remember this one if it is a tool
	info->first_sel_tool = (match->type != BDO_APP_ICON && match->icon->do_Type == WBTOOL) ? match : 0;

	backdrop_make_visible(info, match);
	backdrop_type_state(info, match, 1, count < 4);

	// Need to redraw them all?
	if (count >= 4)
		backdrop_show_objects(info, 0);
}

// The selection was changed by typing. Functions act on the source, so make
// this lister the source as a click does.
static void backdrop_type_selected(BackdropInfo *info)
{
	if (info->lister && !(info->flags & BDIF_KEY_SELECTION) &&
		!(info->lister->flags & (LISTERF_SOURCE | LISTERF_SOURCEDEST_LOCK)))
		lister_do_function(info->lister, MENU_LISTER_SOURCE);

	backdrop_fix_count(info, 1);
	if (info->lister)
		lister_fix_menus(info->lister, 1);
}

// Select an icon by typing the start of its name, as Workbench does.  With
// start clear the key may only continue a name that is being typed.
// Returns TRUE if the key was used.
BOOL backdrop_type_select(BackdropInfo *info, struct IntuiMessage *msg, BOOL start)
{
	BackdropObject *match;
	char typed[sizeof(info->type_buffer)], key[TYPE_KEY_SIZE] = "";
	short len;

	if (!backdrop_type_wanted(info, msg))
		return 0;

	len = backdrop_type_length(info, msg);
	stccpy(typed, info->type_buffer, len + 1);

	// Backspace takes the last character back
	if (msg->Code == 0x41)
	{
		if (!len)
			return 0;
		backdrop_type_back(typed, len);
	}

	// Otherwise the key must give a printable character, and a letter or
	// digit to begin with
	else if (!backdrop_type_key(msg, key) || (!len && (!start || !backdrop_type_letter(key))))
		return 0;
	else if (len + strlen(key) < sizeof(typed))
		strcpy(typed + len, key);

	info->type_sec = msg->Seconds;
	info->type_mic = msg->Micros;

	// Backed up to nothing
	if (!typed[0])
	{
		info->type_buffer[0] = 0;
		return 1;
	}

	lock_listlock(&info->objects, 1);
	if ((match = backdrop_type_match(info, typed, key)))
	{
		strcpy(info->type_buffer, typed);
		if (info->flags & BDIF_KEY_SELECTION)
			backdrop_type_cursor(info, match);
		else
			backdrop_type_only(info, match);
		info->type_object = match;
	}
	unlock_listlock(&info->objects);

	if (match)
		backdrop_type_selected(info);

	// Space or punctuation that continues no name is left to do what it does
	// at any other time; a letter that matches nothing is dropped
	else if (key[0] && !backdrop_type_letter(key))
	{
		info->type_buffer[0] = 0;
		return 0;
	}
	return 1;
}

// Select all objects
void backdrop_select_all(BackdropInfo *info, short state)
{
	BackdropObject *object;
	BOOL draw = 0;

	// Lock backdrop list
	lock_listlock(&info->objects, 0);

	// Go through backdrop list
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		// Is object not selected?
		if (((state && !object->state) || (!state && object->state)) && object->icon)
		{
			// Select object
			object->state = state;
			object->flags |= BDOF_STATE_CHANGE;

			/*
						// Add to selection list
						backdrop_selection_list(info,object);
			*/
			draw = 1;
		}
	}

	// Unlock backdrop list
	unlock_listlock(&info->objects);

	// Fix selection count
	backdrop_fix_count(info, 1);

	// Fix menus for a lister
	if (info->lister)
		lister_fix_menus(info->lister, 1);

	// Show objects
	if (draw)
		backdrop_show_objects(info, 0);
}

// Select all objects within an area
void backdrop_select_area(BackdropInfo *info, short state)
{
	BackdropObject *object;

	// Dragging?
	if (DOPUS_ATOMIC_LOAD(GUI->flags2) & GUIF2_ICONPOS && info->flags & BDIF_MAIN_DESKTOP)
		return;

	// Lock backdrop list
	lock_listlock(&info->objects, 0);

	// Install clip
	if (info->clip_region)
		InstallClipRegion(info->window->WLayer, info->clip_region);

	// Go through backdrop list
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		// Valid icon?
		if (object->icon)
		{
			// Icon temporarily selected?
			if (object->state == 2)
			{
				// Turn it on?
				if (state == 1)
				{
					// Select object
					object->state = 1;

					// Is this a tool?
					if (object->type != BDO_APP_ICON && object->icon->do_Type == WBTOOL)
					{
						// If no tools selected, remember this one
						if (!info->first_sel_tool)
							info->first_sel_tool = object;
					}
				}

				// See if it needs to be turned off
				else if (state == 0 || !(geo_box_intersect(&object->image_rect, &info->select)))
				{
					// Deselect this object
					object->state = 0;
					object->flags |= BDOF_STATE_CHANGE;
					backdrop_render_object(info, object, 0);
				}
			}

			// Currently off?
			else if (!object->state && state == 2)
			{
				// See if icon is in select area
				if (geo_box_intersect(&object->image_rect, &info->select))
				{
					// Select this object
					object->state = 2;
					object->flags |= BDOF_STATE_CHANGE;
					backdrop_render_object(info, object, 0);
				}
			}
		}
	}

	// Fix selection count
	backdrop_fix_count(info, 1);

	// Remove clip
	if (info->clip_region)
		InstallClipRegion(info->window->WLayer, 0);

	// Unlock backdrop list
	unlock_listlock(&info->objects);
}
