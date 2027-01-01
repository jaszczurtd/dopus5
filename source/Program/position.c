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
	#include "../Library/linux_window_host.h"
#endif

// The least size of a chunk with a record, 0 for a chunk without one
static long position_min_size(ULONG id)
{
	switch (id)
	{
	case ID_POSI:
		return (long)(sizeof(position_rec) - sizeof(struct Node));
	case ID_LOUT:
	case ID_ICON:
#ifdef DOPUS_AXRT
	case ID_DPOS:
#endif
		return (long)(sizeof(leftout_record) - sizeof(struct Node));
	}
	return 0;
}

// Load position list
void GetPositions(struct ListLock *list, APTR memory, char *name)
{
	ULONG id;
	APTR iff;

	// Open file
	if (!(iff = IFFOpen(name, IFF_READ, ID_OPUS)))
		return;

	// Lock list
	lock_listlock(list, TRUE);

	// Initialise list
	NewList(&list->list);

	// Read file
	while ((id = IFFNextChunk(iff, 0)))
	{
		struct Node *entry;
		long chunk_size;
		long min_size;

		// Valid chunk?
		if (!(min_size = position_min_size(id)))
			continue;

		chunk_size = IFFChunkSize(iff);
		if (chunk_size < min_size || chunk_size >= 0x7fff0000L)
			continue;

		// Allocate record (extra byte guarantees NUL-terminated name)
		if (!(entry = AllocMemH(memory, (ULONG)chunk_size + sizeof(struct Node) + 1)))
			continue;

		// Read chunk data
		if (IFFReadChunkBytes(iff, (APTR)(entry + 1), chunk_size) != chunk_size)
		{
			FreeMemH(entry);
			continue;
		}
		((char *)(entry + 1))[chunk_size] = 0;

		// Set type and name pointer
		if (id == ID_POSI)
		{
			position_rec *rec = (position_rec *)entry;

#ifdef __AROS__
			rec->icon_x = AROS_BE2WORD(rec->icon_x);
			rec->icon_y = AROS_BE2WORD(rec->icon_y);

			rec->text_dims.Left = AROS_BE2WORD(rec->text_dims.Left);
			rec->text_dims.Top = AROS_BE2WORD(rec->text_dims.Top);
			rec->text_dims.Width = AROS_BE2WORD(rec->text_dims.Width);
			rec->text_dims.Height = AROS_BE2WORD(rec->text_dims.Height);
			rec->icon_dims.Left = AROS_BE2WORD(rec->icon_dims.Left);
			rec->icon_dims.Top = AROS_BE2WORD(rec->icon_dims.Top);
			rec->icon_dims.Width = AROS_BE2WORD(rec->icon_dims.Width);
			rec->icon_dims.Height = AROS_BE2WORD(rec->icon_dims.Height);

			rec->code = AROS_BE2WORD(rec->code);
			rec->qual = AROS_BE2WORD(rec->qual);
			rec->qual_mask = AROS_BE2WORD(rec->qual_mask);
			rec->qual_same = AROS_BE2WORD(rec->qual_same);
			rec->flags = AROS_BE2LONG(rec->flags);
#endif

			// Set type and name
			entry->ln_Type = PTYPE_POSITION;
			entry->ln_Name = rec->name;

			// Check flags
			rec->flags &= ~POSITIONF_SESSION;
			if (!(rec->flags & POSITIONF_NEW_FLAG))
				rec->flags |= POSITIONF_POSITION | POSITIONF_NEW_FLAG;
		}
		else if (id == ID_LOUT)
		{
#ifdef __AROS__
			leftout_record *rec = (leftout_record *)entry;

			rec->icon_x = AROS_BE2WORD(rec->icon_x);
			rec->icon_y = AROS_BE2WORD(rec->icon_y);
			rec->flags = AROS_BE2LONG(rec->flags);
#endif

			entry->ln_Type = PTYPE_LEFTOUT;
			entry->ln_Name = ((leftout_record *)entry)->name;
		}
		else if (id == ID_ICON)
		{
#ifdef __AROS__
			leftout_record *rec = (leftout_record *)entry;

			rec->icon_x = AROS_BE2WORD(rec->icon_x);
			rec->icon_y = AROS_BE2WORD(rec->icon_y);
			rec->flags = AROS_BE2LONG(rec->flags);
#endif

			entry->ln_Type = PTYPE_APPICON;
			entry->ln_Name = ((leftout_record *)entry)->name;
		}
#ifdef DOPUS_AXRT
		else if (id == ID_DPOS)
		{
			leftout_record *rec = (leftout_record *)entry;

			rec->icon_x = AROS_BE2WORD(rec->icon_x);
			rec->icon_y = AROS_BE2WORD(rec->icon_y);
			rec->flags = AROS_BE2LONG(rec->flags);
			entry->ln_Type = PTYPE_DISKPOS;
			entry->ln_Name = rec->name;
		}
#endif

		// Add to list
		AddTail((struct List *)list, entry);
	}

	// Close file
	IFFClose(iff);

	// Unlock list
	unlock_listlock(list);
}

// Find a record of the position list by type and name; the caller has the list locked
static position_rec *position_find_type(struct List *list, char *name, UBYTE type)
{
	struct Node *node = (struct Node *)list;

	do
		node = FIND_POSITION_NAME((struct List *)node, name);
	while (node && node->ln_Type != type);
	return (position_rec *)node;
}

// The position record of a directory; the caller has the list locked
static position_rec *position_find(char *path)
{
	return position_find_type(&GUI->positions.list, path, PTYPE_POSITION);
}

static position_rec *position_new(char *path, UBYTE type)
{
	position_rec *pos;

	if ((pos = AllocMemH(GUI->position_memory, sizeof(position_rec) + strlen(path))))
	{
		pos->node.ln_Type = type;
		pos->node.ln_Name = pos->name;
		strcpy(pos->name, path);
		AddTail(&GUI->positions.list, &pos->node);
	}
	return pos;
}

// Listers leave their last place in the record of a directory, for the session.
// Only a Snapshot changes what position-info has for it, but the list is always
// written as a whole: a PTYPE_STORED node keeps the values that go to disk.

// which: POSITIONF_SESSION_PLACE and POSITIONF_SESSION_VIEW
static void position_copy_values(position_rec *from, position_rec *to, ULONG which)
{
	ULONG mask = 0;

	if (which & POSITIONF_SESSION_PLACE)
	{
		to->text_dims = from->text_dims;
		to->icon_dims = from->icon_dims;
		mask = POSITIONF_POSITION;
	}
	if (which & POSITIONF_SESSION_VIEW)
		mask |= POSITIONF_VIEW;
	to->flags = (to->flags & ~mask) | (from->flags & mask);
}

// The node with the stored values of a record, a new one if there is none
static position_rec *position_stored_node(position_rec *pos)
{
	position_rec *stored;

	if ((stored = position_find_type(&GUI->positions.list, pos->name, PTYPE_STORED)))
		return stored;
	return position_new(pos->name, PTYPE_STORED);
}

// The session is about to change this record
static void position_keep_stored(position_rec *pos)
{
	position_rec *stored;

	if (pos->flags & POSITIONF_TEMP || !(stored = position_stored_node(pos)))
		return;

	position_copy_values(pos, stored, ~pos->flags & POSITIONF_SESSION);
	pos->flags |= POSITIONF_SESSION;
}

// A record is written from now on. When that is for its format only, the place
// a temporary one has is still that of the session
static void position_end_temp(position_rec *pos, BOOL format_only)
{
	position_rec *stored;

	if (pos->flags & POSITIONF_TEMP && format_only && (stored = position_stored_node(pos)))
	{
		stored->flags = 0;
		pos->flags |= POSITIONF_SESSION;
	}
	pos->flags &= ~POSITIONF_TEMP;
}

// What the record has now is to be stored
static void position_forget_stored(position_rec *pos)
{
	position_rec *stored;

	if ((stored = position_find_type(&GUI->positions.list, pos->name, PTYPE_STORED)))
	{
		Remove(&stored->node);
		FreeMemH(stored);
	}
	pos->flags &= ~POSITIONF_SESSION;
}

// Turn a copy of a record into what is stored for it
static void position_restore_stored(struct List *list, position_rec *copy)
{
	position_rec *stored;

	if (copy->flags & POSITIONF_SESSION && (stored = position_find_type(list, copy->node.ln_Name, PTYPE_STORED)))
		position_copy_values(stored, copy, copy->flags);
	copy->flags &= ~POSITIONF_SESSION;
}

#ifdef __AROS__
static void position_dims_to_be(struct IBox *dims)
{
	dims->Left = AROS_WORD2BE(dims->Left);
	dims->Top = AROS_WORD2BE(dims->Top);
	dims->Width = AROS_WORD2BE(dims->Width);
	dims->Height = AROS_WORD2BE(dims->Height);
}

static void position_to_be(struct Node *node)
{
	position_rec *pos = (position_rec *)node;
	leftout_record *left = (leftout_record *)node;

	// These two start every record
	left->icon_x = AROS_WORD2BE(left->icon_x);
	left->icon_y = AROS_WORD2BE(left->icon_y);
	if (node->ln_Type != PTYPE_POSITION)
	{
		left->flags = AROS_LONG2BE(left->flags);
		return;
	}

	position_dims_to_be(&pos->text_dims);
	position_dims_to_be(&pos->icon_dims);
	pos->code = AROS_WORD2BE(pos->code);
	pos->qual = AROS_WORD2BE(pos->qual);
	pos->qual_mask = AROS_WORD2BE(pos->qual_mask);
	pos->qual_same = AROS_WORD2BE(pos->qual_same);
	pos->flags = AROS_LONG2BE(pos->flags);
}
#endif

// The chunk of a record and its size without the name; 0 if it is not written
static ULONG position_chunk(struct Node *node, long *size)
{
	*size = sizeof(leftout_record) - sizeof(struct Node);

	switch (node->ln_Type)
	{
	case PTYPE_POSITION:
		*size = sizeof(position_rec) - sizeof(struct Node);
		return (((position_rec *)node)->flags & POSITIONF_TEMP || !node->ln_Name || !*node->ln_Name) ? 0 : ID_POSI;
	case PTYPE_LEFTOUT:
		return (!node->ln_Name || !*node->ln_Name) ? 0 : ID_LOUT;
	case PTYPE_APPICON:
		return ID_ICON;
#ifdef DOPUS_AXRT
	// Volume icon on the desktop
	case PTYPE_DISKPOS:
		return ID_DPOS;
#endif
	}
	return 0;
}

static BOOL position_write(APTR iff, struct List *list, struct Node *node, ULONG id, long size)
{
	struct Node *copy;
	BOOL ok;

	size += strlen(node->ln_Name);
	if (!(copy = AllocVec(sizeof(struct Node) + size, MEMF_CLEAR)))
		return FALSE;
	CopyMem((char *)node, (char *)copy, sizeof(struct Node) + size);

	if (node->ln_Type == PTYPE_POSITION)
		position_restore_stored(list, (position_rec *)copy);
#ifdef __AROS__
	position_to_be(copy);
#endif
	ok = IFFWriteChunk(iff, (APTR)(copy + 1), id, size) != 0;
	FreeVec(copy);
	return ok;
}

// Save all positions
void SavePositions(struct List *list, char *name)
{
	APTR iff;
	struct Node *node;
	ULONG id;
	long size;

	// Open file
	if (!(iff = IFFOpen(name, IFF_WRITE | IFF_SAFE, ID_OPUS)))
		return;

	// Go through entries
	for (node = list->lh_Head; node->ln_Succ; node = node->ln_Succ)
	{
		if ((id = position_chunk(node, &size)) && !position_write(iff, list, node, id, size))
		{
			// Mark failure
			IFFFailure(iff);
			break;
		}
	}

	// Close file
	IFFClose(iff);
}

// The record of an AppIcon. The label in it was cut twice: to the name of an
// object, and to the room for 31 characters. The caller has the list locked
leftout_record *PositionAppIcon(const char *label)
{
	struct Node *node;
	size_t len = sizeof(((leftout_record *)0)->icon_label) - 1;

	if (len > (size_t)GUI->def_filename_length - 1)
		len = GUI->def_filename_length - 1;

	for (node = GUI->positions.list.lh_Head; node->ln_Succ; node = node->ln_Succ)
	{
		leftout_record *left = (leftout_record *)node;

		if (node->ln_Type == PTYPE_APPICON && !strncmp(left->icon_label, label, len))
			return left;
	}
	return 0;
}

#ifdef DOPUS_AXRT
// Volume icons on the desktop keep their snapshot positions in the position
// list: on Linux the root of a volume is often read-only (ROOT:), and a
// Disk.info written there would land on the user's media.

static leftout_record *position_disk_record(const char *name)
{
	struct Node *node;

	for (node = GUI->positions.list.lh_Head; node->ln_Succ; node = node->ln_Succ)
		if (node->ln_Type == PTYPE_DISKPOS && strcmp(node->ln_Name, name) == 0)
			return (leftout_record *)node;
	return 0;
}

// Desktop position of the icon of volume <name>; FALSE when it has none
BOOL PositionDiskFind(const char *name, short *x, short *y)
{
	leftout_record *rec;

	lock_listlock(&GUI->positions, FALSE);
	if ((rec = position_disk_record(name)))
	{
		*x = rec->icon_x;
		*y = rec->icon_y;
	}
	unlock_listlock(&GUI->positions);
	return rec != 0;
}

// Stores the desktop position of the icon of volume <name> (x and y -1
// remove it) and saves the position list; FALSE when out of memory
BOOL PositionDiskStore(const char *name, short x, short y)
{
	leftout_record *rec;
	BOOL ok = TRUE;

	lock_listlock(&GUI->positions, TRUE);
	rec = position_disk_record(name);
	if (x == -1 && y == -1)
	{
		if (rec)
		{
			Remove((struct Node *)rec);
			FreeMemH(rec);
		}
	}
	else
	{
		if (!rec && (rec = AllocMemH(GUI->position_memory, sizeof(leftout_record) + strlen(name))))
		{
			strcpy(rec->name, name);
			stccpy(rec->icon_label, name, sizeof(rec->icon_label));
			rec->node.ln_Name = rec->name;
			rec->node.ln_Type = PTYPE_DISKPOS;
			AddTail((struct List *)&GUI->positions, (struct Node *)rec);
		}
		if (rec)
		{
			rec->icon_x = x;
			rec->icon_y = y;
			rec->flags = 0;
		}
		else
			ok = FALSE;
	}
	if (ok)
		SavePositions(&GUI->positions.list, GUI->position_name);
	unlock_listlock(&GUI->positions);
	return ok;
}
#endif

#ifdef DOPUS_AXRT
// The view the environment gives a lister opened from an icon of the desktop
static short environment_desktop_mode(void)
{
	switch (environment->env->env_desktop_view)
	{
	case ENV_DESKTOP_VIEW_ICON:
		return LISTERMODE_ICON | LISTERMODE_SHOW_ALL;
	case ENV_DESKTOP_VIEW_ACTION:
		return LISTERMODE_ICON | LISTERMODE_ICON_ACTION | LISTERMODE_SHOW_ALL;
	}
	return 0;
}

// The view a Snapshot or Save Layout saved in the .info of an icon
static BOOL icon_saved_view(const BackdropObject *object)
{
	return (BOOL)((environment->env->display_options & DISPOPTF_ICON_POS) && !(object->flags & BDOF_FAKE_ICON) &&
				  object->icon && object->icon->do_DrawerData &&
				  object->icon->do_DrawerData->dd_ViewModes != WBVIEWMODE_DEFAULT);
}

// A position of a session alone (POSITIONF_TEMP, the last place of a
// closed lister) keeps the place of the window, not its view
short PositionDesktopMode(BackdropObject *object, position_rec *pos, short mode, struct IBox *position)
{
	if (icon_saved_view(object))
		return mode;
	mode = environment_desktop_mode();

	lock_listlock(&GUI->positions, FALSE);
	if (pos && (pos->flags & POSITIONF_POSITION))
	{
		if (!(pos->flags & POSITIONF_TEMP))
		{
			mode = (pos->flags & POSITIONF_SHOW_ALL) ? LISTERMODE_SHOW_ALL : 0;
			if (pos->flags & POSITIONF_ICON)
				mode |= LISTERMODE_ICON | ((pos->flags & POSITIONF_ICON_ACTION) ? LISTERMODE_ICON_ACTION : 0);
			else if (pos->flags & POSITIONF_DUAL)
				mode |= LISTERMODE_DUAL;
		}
		*position = (mode & LISTERMODE_ICON) ? pos->icon_dims : pos->text_dims;
	}
	unlock_listlock(&GUI->positions);
	return mode;
}

void PositionSaveListers(void)
{
	IPC_ListCommand(&GUI->lister_list, LISTER_DO_FUNCTION, 0, MENU_LISTER_SNAPSHOT, FALSE);
}
#endif

// Lister mode for the view stored in the icon of a drawer
static short position_drawer_mode(struct DrawerData *drawer)
{
	short mode = LISTERMODE_ICON;

	// Not icon mode? May be a dual lister
	if (drawer->dd_ViewModes != WBVIEWMODE_ICON && drawer->dd_ViewModes != WBVIEWMODE_DEFAULT)
		return (drawer->dd_Flags & WBSHOWFLAG_DUAL) ? LISTERMODE_DUAL : 0;

	// Action?
	if (drawer->dd_Flags & WBSHOWFLAG_ACTION)
		mode |= LISTERMODE_ICON_ACTION;

	// Show all?
	if (drawer->dd_Flags & WBSHOWFLAG_SHOWALL)
		mode |= LISTERMODE_SHOW_ALL;
	return mode;
}

// Store the view of a lister in the icon of its drawer
static void position_set_drawer_view(struct DrawerData *drawer, Lister *lister)
{
	// Clear flags
	drawer->dd_Flags &= ~(WBSHOWFLAG_SHOWALL | WBSHOWFLAG_ACTION | WBSHOWFLAG_DUAL);

	// Currently in text mode?
	if (!(lister->flags & LISTERF_VIEW_ICONS))
	{
		drawer->dd_ViewModes = WBVIEWMODE_NAME;
		if (lister_dual_one_window(lister))
			drawer->dd_Flags |= WBSHOWFLAG_DUAL;
		return;
	}

	drawer->dd_ViewModes = WBVIEWMODE_ICON;

	// Icon action?
	if (lister->flags & LISTERF_ICON_ACTION)
		drawer->dd_Flags |= WBSHOWFLAG_ACTION;

	// Show all?
	if (lister->flags & LISTERF_SHOW_ALL)
		drawer->dd_Flags |= WBSHOWFLAG_SHOWALL;
}

// Get the position for a lister
position_rec *GetListerPosition(char *path,
								char *device,
								struct DiskObject *icon,
								struct IBox *position,
								short *mode,
								ListFormat *format,
								struct Window *parent,
								Lister *lister,
								unsigned long flags)
{
	position_rec *pos;

	// Lock position list
	lock_listlock(&GUI->positions, FALSE);

	// Default to text mode
	if (mode && !(flags & GLPF_USE_MODE))
		*mode = 0;

	// Use Workbench icon positions?
	if (environment->env->display_options & DISPOPTF_ICON_POS)
	{
		// Is position stored in the icon, and we're using icon mode?
		if (icon && icon->do_DrawerData)
		{
			// Get position from icon
			*position = *((struct IBox *)&icon->do_DrawerData->dd_NewWindow.LeftEdge);

			// Want mode?
			if (mode)
				*mode |= position_drawer_mode(icon->do_DrawerData);

			// Got position
			position = 0;
		}
	}

	// Default format
	if (format)
		*format = environment->env->list_format;

	// Found in list?
	if ((pos = position_find(path)))
	{
		// Get format
		if (format && (pos->flags & POSITIONF_FORMAT))
		{
			// Copy format
			CopyMem((char *)&pos->format, (char *)format, sizeof(ListFormatStorage));

			// Parse wildcard stuff
			ParsePatternNoCase(format->show_pattern, format->show_pattern_p, 80);
			ParsePatternNoCase(format->hide_pattern, format->hide_pattern_p, 80);
		}

		// Want position?
		if (position)
		{
			// See if it has a valid position
			if (pos->flags & POSITIONF_POSITION)
			{
				// Mode supplied?
				if (mode && flags & GLPF_USE_MODE)
				{
					// Icon mode?
					if ((*mode) & LISTERMODE_ICON)
						*position = pos->icon_dims;

					// Text mode
					else
						*position = pos->text_dims;
				}

				// Get mode from file; icon mode?
				else if (pos->flags & POSITIONF_ICON)
				{
					// Want mode?
					if (mode)
					{
						*mode |= LISTERMODE_ICON;
						if (pos->flags & POSITIONF_ICON_ACTION)
							*mode |= LISTERMODE_ICON_ACTION;
					}

					// Store position
					*position = pos->icon_dims;
				}

				// Text mode
				else
				{
					*position = pos->text_dims;

					// Dual lister?
					if (mode && pos->flags & POSITIONF_DUAL)
						*mode |= LISTERMODE_DUAL;
				}

				// Show all?
				if (mode && !(flags & GLPF_USE_MODE) && pos->flags & POSITIONF_SHOW_ALL)
					*mode |= LISTERMODE_SHOW_ALL;
			}
			else
				pos = 0;
		}
	}

	// Unlock list
	unlock_listlock(&GUI->positions);

	// Got a position?
	if (pos || !position)
		return pos;

	// Need to get mode?
	if (!(flags & GLPF_USE_MODE))
	{
		// See if icon view mode is set in icon
		if (icon && GetIconFlags(icon) & ICONF_ICON_VIEW)
		{
			// Get mode
			*mode |= LISTERMODE_ICON;
		}

		// Parent lister?
		else if (lister)
		{
			// Get modes from lister
			if (lister->flags & LISTERF_VIEW_ICONS)
			{
				*mode |= LISTERMODE_ICON;
			}
			if (lister->flags & LISTERF_ICON_ACTION)
				*mode |= LISTERMODE_ICON_ACTION;
			if (lister->flags & LISTERF_SHOW_ALL)
				*mode |= LISTERMODE_SHOW_ALL;
		}

		// Use global settings
		else
		{
			// Get modes from global settings
			if (GUI->flags & GUIF_VIEW_ICONS)
			{
				*mode |= LISTERMODE_ICON;
			}
			if (GUI->flags & GUIF_ICON_ACTION)
				*mode |= LISTERMODE_ICON | LISTERMODE_ICON_ACTION;
			if (GUI->flags & GUIF_SHOW_ALL)
				*mode |= LISTERMODE_SHOW_ALL;
		}
	}

	// Is position stored in the icon, and we're using icon mode?
	if (icon && icon->do_DrawerData && (*mode) & LISTERMODE_ICON)
	{
		// Get position from icon
		*position = *((struct IBox *)&icon->do_DrawerData->dd_NewWindow.LeftEdge);
	}

	// Otherwise
	else
	{
		/*
				// Default position relative to parent
				if (parent)
				{
					position->Left=parent->LeftEdge+parent->BorderLeft;
					position->Top=parent->TopEdge+parent->BorderTop;
				}

				// Relative to mouse
				else
		*/
		if (GUI->screen_pointer)
		{
			position->Left = GUI->screen_pointer->MouseX - 32;
			position->Top = GUI->screen_pointer->MouseY - 32;
		}

		// Default size
		position->Width = (environment->env->lister_width < 64) ? 320 : environment->env->lister_width;
		position->Height = (environment->env->lister_height < 32) ? 200 : environment->env->lister_height;
	}

	return 0;
}

// The icon of a directory, when it can hold the position of a window; name
// (512 bytes) gets its name
static struct DiskObject *position_path_icon(const char *path, char *name, BOOL *disk)
{
	struct DiskObject *icon;
	char *ptr;

	// Get path, strip trailing '/' character
	strcpy(name, path);
	if (*(ptr = name + strlen(name) - 1) == '/')
		*ptr = 0;

	// Disk?
	if (*ptr == ':')
	{
		strcat(ptr, "Disk");
		*disk = 1;
	}

	// Can't use an icon without drawer info
	if ((icon = GetDiskObject(name)) && !icon->do_DrawerData)
	{
		FreeDiskObject(icon);
		icon = 0;
	}
	return icon;
}

static struct DiskObject *position_drawer_icon(Lister *lister, char *name, BOOL *disk)
{
	return position_path_icon(lister->cur_buffer->buf_Path, name, disk);
}

// Is there a position for this very directory in the position list?
BOOL HaveListerPosition(char *path)
{
	position_rec *pos;
	BOOL found;

	lock_listlock(&GUI->positions, FALSE);
	found = (BOOL)((pos = position_find(path)) && pos->flags & POSITIONF_POSITION);
	unlock_listlock(&GUI->positions);
	return found;
}

// The icon of a drawer with a Snapshot of a list view in it, for a lister that is
// not opened from the icon. Most icons have the default view or show icons; those
// must not turn a name mode lister into an icon window. path is at most 511 long
struct DiskObject *GetListSnapshotIcon(char *path)
{
	struct DiskObject *icon;
	char name[512 + 4];
	BOOL disk;

	if (!(environment->env->display_options & DISPOPTF_ICON_POS) || !path[0])
		return 0;

	if ((icon = position_path_icon(path, name, &disk)) && (icon->do_DrawerData->dd_ViewModes == WBVIEWMODE_DEFAULT ||
														   icon->do_DrawerData->dd_ViewModes == WBVIEWMODE_ICON))
	{
		FreeDiskObject(icon);
		icon = 0;
	}
	return icon;
}

// Where a window ends up when resized to this size. Intuition keeps it on the
// screen; on Linux that is up to the window manager (PositionAutoResized())
static void position_resized_box(Lister *lister, short width, short height, struct IBox *box)
{
	struct Screen *screen = lister->window->WScreen;

	*box = *((struct IBox *)&lister->window->LeftEdge);
	box->Width = (width > screen->Width) ? screen->Width : width;
	box->Height = (height > screen->Height) ? screen->Height : height;
#ifndef DOPUS_AXRT
	if (box->Left + box->Width > screen->Width)
		box->Left = screen->Width - box->Width;
	if (box->Top + box->Height > screen->Height)
		box->Top = screen->Height - box->Height;
#endif
}

// The box the window has, or goes back to if it is zoomed (either way of zooming)
static void position_real_box(Lister *lister, struct IBox *box)
{
	if (lister->more_flags & LISTERF_TITLEBARRED)
		position_resized_box(lister, lister->restore_dims.Width, lister->restore_dims.Height, box);
	else if (DOPUS_ATOMIC_LOAD(lister->window->Flags) & WFLG_ZOOMED)
		*box = lister->dimensions.wd_Normal;
	else
		*box = *((struct IBox *)&lister->window->LeftEdge);
}

// Is the window somewhere else than the program put it?
static BOOL position_moved(Lister *lister)
{
	struct IBox dims;

	position_real_box(lister, &dims);

	return memcmp(&dims, &lister->autosave_dims, sizeof(struct IBox)) &&
		   memcmp(&dims, &lister->autosave_expect, sizeof(struct IBox));
}

// Has the window manager maximised the window? Intuition does not know, nor
// the size it goes back to
static BOOL position_host_maximised(Lister *lister)
{
#ifdef DOPUS_AXRT
	return linux_window_maximised((uintptr_t)lister->window) != 0;
#else
	return FALSE;
#endif
}

// The box to remember for the window of a lister. With auto snapshot a zoomed or
// maximised icon window counts at its normal size, which it opens with again
void PositionWindowBox(Lister *lister, struct IBox *box)
{
	*box = *((struct IBox *)&lister->window->LeftEdge);
	if (!(environment->env->env_flags & ENVF_AUTO_SNAPSHOT) || !(lister->flags & LISTERF_VIEW_ICONS))
		return;

	position_real_box(lister, box);
	if (lister->autosave_expect.Width && position_moved(lister) && position_host_maximised(lister))
		*box = lister->autosave_expect;
}

// The box PositionUpdate() stores: a Snapshot takes the window as it is on screen
static struct IBox *position_update_box(Lister *lister, short flags, struct IBox *box)
{
	if (!lister_valid_window(lister))
		return &lister->cur_buffer->dimensions;

	if (flags & POSUPF_SAVE)
		*box = *((struct IBox *)&lister->window->LeftEdge);
	else
		PositionWindowBox(lister, box);
	return box;
}

// A Snapshot stores what is on screen; auto snapshot has nothing to add to it.
// The fields of auto snapshot belong to the process of the lister: after a
// Snapshot from the desktop it finds the position stored (position_is_saved())
static void position_snapshot_taken(Lister *lister, short flags)
{
	if (!(flags & POSUPF_FORMAT) && lister->ipc->proc == (struct Process *)FindTask(0))
		PositionAutoRebase(lister);
}

// Update position list for a lister
position_rec *PositionUpdate(Lister *lister, short flags)
{
	position_rec *pos = 0;
	struct IBox *dims, box;
	struct DiskObject *icon = 0;
	char icon_path[512];
	BOOL new = 0, disk_flag = 0;

#ifdef DOPUS_AXRT
	// An archive lister is owned by its handler. Its display path is not a
	// DOS volume and must not be used to open Disk.info on close.
	if (!(flags & POSUPF_SAVE) && lister->cur_buffer->buf_CustomHandler[0])
		return 0;
#endif

	// Just update position, in workbench icon mode?
	if (flags == 0 && environment->env->display_options & DISPOPTF_ICON_POS && lister && lister->backdrop)
	{
		IPCData *ipc;

		// Get lister list lock
		lock_listlock(&GUI->lister_list, FALSE);

		// Go through listers
		for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc; ipc = (IPCData *)ipc->node.mln_Succ)
		{
			BackdropInfo *info = 0;

			// Valid lister?
			if (ipc->node.mln_Succ)
			{
				Lister *test;

				// Get lister
				if ((test = IPCDATA(ipc)))
				{
					// If lister is in icon mode, get backdrop info
					if (test->flags & LISTERF_VIEW_ICONS)
						info = test->backdrop_info;
				}
			}

			// Otherwise, use desktop
			else
			{
				info = GUI->backdrop;
			}

			// Valid backdrop?
			if (info)
			{
				BackdropObject *object;

				// Lock icon list
				lock_listlock(&info->objects, 0);

				// Go through icons
				for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
					 object = (BackdropObject *)object->node.ln_Succ)
				{
					// Is lister from this icon?
					if (lister->backdrop == object)
					{
						// If we have an icon, set info in that
						if (object->icon && object->icon->do_DrawerData)
						{
							// Set position in icon
							*((struct IBox *)&object->icon->do_DrawerData->dd_NewWindow.LeftEdge) =
								*position_update_box(lister, flags, &box);

							position_set_drawer_view(object->icon->do_DrawerData, lister);
						}
						break;
					}
				}

				// Unlock icon list
				unlock_listlock(&info->objects);

				// Matched?
				if (object->node.ln_Succ)
					break;
			}
		}

		// Unlock lister list lock
		unlock_listlock(&GUI->lister_list);
	}

	// Save?
	if (flags & POSUPF_SAVE)
	{
		position_snapshot_taken(lister, flags);

		// Custom handler?
		if (lister->cur_buffer->buf_CustomHandler[0])
		{
			// Send SnapShot message
			rexx_handler_msg(0, lister->cur_buffer, RXMF_WARN, HA_String, 0, "snapshot", HA_Value, 1, lister, TAG_END);
			return 0;
		}
	}

	// Invalid path?
	if (!lister->cur_buffer->buf_ExpandedPath[0] || !(lister->cur_buffer->flags & DWF_VALID))
		return 0;

	// Lock list
	lock_listlock(&GUI->positions, TRUE);

	// Use Workbench icon positions?
	if (environment->env->display_options & DISPOPTF_ICON_POS && !(flags & POSUPF_FORMAT))
		icon = position_drawer_icon(lister, icon_path, &disk_flag);

	// Store in position-info if no icon
	if (!icon)
	{
		// Not found?
		if (!(pos = position_find(lister->cur_buffer->buf_ExpandedPath)))
		{
			// Fail?
			if (flags & POSUPF_FAIL)
			{
				unlock_listlock(&GUI->positions);
				return 0;
			}

			// Allocate new entry
			if (!(pos = position_new(lister->cur_buffer->buf_ExpandedPath, PTYPE_POSITION)))
			{
				// Fail
				unlock_listlock(&GUI->positions);
				return 0;
			}

			// Initialise entry
			pos->code = 0xffff;
			new = 1;

			// Store default format
			CopyMem((char *)&environment->env->list_format, (char *)&pos->format, sizeof(ListFormatStorage));

			// Initially a temporary entry
			pos->flags |= POSITIONF_TEMP | POSITIONF_NEW_FLAG;
		}

		// Store position pointer
		lister->pos_rec = pos;

		// Just storing format?
		if (flags & POSUPF_FORMAT)
		{
			// Store format
			CopyMem((char *)&lister->cur_buffer->buf_ListFormat, (char *)&pos->format, sizeof(ListFormatStorage));

			// Default format?
			if (flags & POSUPF_DEFAULT)
			{
				// Clear format flag
				pos->flags &= ~POSITIONF_FORMAT;

				// No position saved?
				if (!(pos->flags & POSITIONF_POSITION))
				{
					// Remove from list and free
					Remove((struct Node *)pos);
					FreeMemH((struct Node *)pos);
					pos = 0;
				}
			}

			// Set format flag
			else
				pos->flags |= POSITIONF_FORMAT;
		}

		// Otherwise, snapshot position
		else
		{
			if (flags & POSUPF_SAVE)
				position_forget_stored(pos);
			else
				position_keep_stored(pos);

			// Get dimensions pointer
			dims = position_update_box(lister, flags, &box);

			// Currently in icon mode?
			if (lister->flags & LISTERF_VIEW_ICONS)
			{
				// Set flags
				pos->flags |= POSITIONF_ICON;
				if (lister->flags & LISTERF_ICON_ACTION)
					pos->flags |= POSITIONF_ICON_ACTION;
				else
					pos->flags &= ~POSITIONF_ICON_ACTION;

				// Save icon dimensions
				pos->icon_dims = *dims;
				if (new)
					pos->text_dims = *dims;
			}

			// Or in text mode
			else
			{
				// Clear flags
				pos->flags &= ~(POSITIONF_ICON | POSITIONF_ICON_ACTION);

				// Save text dimensions
				pos->text_dims = *dims;
				if (new)
					pos->icon_dims = *dims;
			}

			// Show all?
			if (lister->flags & LISTERF_SHOW_ALL)
				pos->flags |= POSITIONF_SHOW_ALL;
			else
				pos->flags &= ~POSITIONF_SHOW_ALL;

			// Dual lister?
			if (lister_dual_one_window(lister))
				pos->flags |= POSITIONF_DUAL;
			else
				pos->flags &= ~POSITIONF_DUAL;

			// Set position flag
			pos->flags |= POSITIONF_POSITION;
		}
	}

	// Save position?
	if (flags & POSUPF_SAVE)
	{
		// If we have an icon, save to that
		if (icon)
		{
			// Get position
			dims = position_update_box(lister, flags, &box);

			// Set position in icon
			CopyMem((char *)dims, (char *)&icon->do_DrawerData->dd_NewWindow.LeftEdge, sizeof(struct IBox));

			position_set_drawer_view(icon->do_DrawerData, lister);

			// Fix offset
			icon->do_DrawerData->dd_CurrentX = lister->backdrop_info->offset_x - lister->backdrop_info->area.MinX;
			icon->do_DrawerData->dd_CurrentY = lister->backdrop_info->offset_y - lister->backdrop_info->area.MinY;

			// Save icon
			PutDiskObject(icon_path, icon);

			// If it was a disk, signal to update datestamp so we don't reread
			if (disk_flag)
				IPC_Command(lister->ipc, LISTER_UPDATE_STAMP, 0, 0, 0, 0);
		}

		// Save position info
		else
		{
			// Clear temp flag, unless the default format leaves nothing to store, and save list
			if (pos && !(flags & POSUPF_DEFAULT))
				position_end_temp(pos, flags & POSUPF_FORMAT);
			SavePositions(&GUI->positions.list, GUI->position_name);
		}
	}

	// Free icon
	if (icon)
		FreeDiskObject(icon);

	// Unlock list
	unlock_listlock(&GUI->positions);

	return pos;
}

// Is the window of a lister stored as it is now (dims), or impossible to store?
static BOOL position_is_saved(Lister *lister, struct IBox *dims)
{
	struct DiskObject *icon;
	position_rec *pos, stored;
	char icon_path[512];
	BOOL saved = 0, disk;

	// Workbench icon positions are stored in the drawer's icon
	if (environment->env->display_options & DISPOPTF_ICON_POS &&
		(icon = position_drawer_icon(lister, icon_path, &disk)))
	{
		saved = !memcmp(&icon->do_DrawerData->dd_NewWindow.LeftEdge, dims, sizeof(struct IBox)) &&
				icon->do_DrawerData->dd_ViewModes == WBVIEWMODE_ICON;
		FreeDiskObject(icon);
		return saved || disk_write_protected(lister->cur_buffer->buf_Path);
	}

	// Otherwise they are in the position list; a temporary record is never written
	lock_listlock(&GUI->positions, FALSE);
	if ((pos = position_find(lister->cur_buffer->buf_ExpandedPath)))
	{
		stored = *pos;
		position_restore_stored(&GUI->positions.list, &stored);
		saved = (stored.flags & (POSITIONF_POSITION | POSITIONF_ICON | POSITIONF_TEMP)) ==
					(POSITIONF_POSITION | POSITIONF_ICON) &&
				!memcmp(&stored.icon_dims, dims, sizeof(struct IBox));
	}
	unlock_listlock(&GUI->positions);

	return saved;
}

static BOOL position_untouched(Lister *lister)
{
	return !lister->autosave_expect.Width || !position_moved(lister) || position_host_maximised(lister);
}

// Start afresh: the lister as it is now is not the user's doing
static void position_auto_reset(Lister *lister)
{
	lister->autosave_dims = *((struct IBox *)&lister->window->LeftEdge);
	lister->autosave_expect = lister->autosave_dims;
}

// Remember where a window opened, unless it is already known
void PositionAutoOpen(Lister *lister)
{
#ifdef DOPUS_AXRT
	int left, top, width, height;
#endif

	if (lister->autosave_dims.Width)
		return;
	position_auto_reset(lister);

#ifdef DOPUS_AXRT
	// The window manager may have put it elsewhere, to keep its frame on the
	// screen for example, and Intuition does not know yet
	if (linux_window_box((uintptr_t)lister->window, &left, &top, &width, &height))
	{
		struct IBox placed = {left, top, width, height};

		lister->autosave_expect = placed;
	}
#endif
}

// A window closing with nothing left to save starts afresh when it is reopened, so that
// what the program does to it then (fitting it on a smaller screen) is not saved
void PositionAutoClose(Lister *lister)
{
	if (position_untouched(lister))
		lister->autosave_dims.Width = 0;
}

// The program is about to resize a lister; an untouched window stays untouched
void PositionAutoResize(Lister *lister, short width, short height)
{
	struct IBox box;

	position_resized_box(lister, width, height, &box);
	if ((box.Width != lister->window->Width || box.Height != lister->window->Height) && position_untouched(lister))
		lister->autosave_expect.Width = 0;
}

// The window has a new size, the first since then is the one the program asked for
void PositionAutoResized(Lister *lister)
{
	if (!lister->autosave_expect.Width)
		lister->autosave_expect = *((struct IBox *)&lister->window->LeftEdge);
}

// The program is about to resize a lister for an icon mode; coming from Name
// mode, the icon window starts afresh
void PositionAutoIconMode(Lister *lister, short width, short height)
{
	if (!(lister->flags & LISTERF_VIEW_ICONS))
		position_auto_reset(lister);
	PositionAutoResize(lister, width, height);
}

// Remember the directory the lister was opened for; that is the one lister->backdrop belongs to
static void position_note_home(Lister *lister)
{
	if (!lister->autosave_home[0] && lister->cur_buffer && lister->cur_buffer->flags & DWF_VALID)
		stccpy(lister->autosave_home, lister->cur_buffer->buf_ExpandedPath, sizeof(lister->autosave_home));
}

// The lister is about to show something else: save this directory's window first
void PositionAutoLeave(Lister *lister)
{
	position_note_home(lister);
	PositionAutoSave(lister);

	// The next directory starts from the window as it is
	PositionAutoRebase(lister);
}

// The window as it is now has been dealt with, or is not meant for what is shown
// next; a further change is measured from here
void PositionAutoRebase(Lister *lister)
{
	if (!lister->window || position_untouched(lister))
		return;

	position_real_box(lister, &lister->autosave_dims);
	lister->autosave_expect = lister->autosave_dims;
}

// Can what a lister shows be saved automatically? Custom handlers (FTP, archives)
// only hear about an explicit Snapshot, and in a list of caches or devices an entry
// is not where its icon is
BOOL PositionAutoBuffer(Lister *lister)
{
	DirBuffer *buffer = lister->cur_buffer;

	return buffer && buffer != lister->special_buffer && !buffer->buf_CustomHandler[0] && buffer->buf_ExpandedPath[0] &&
		   buffer->flags & DWF_VALID;
}

// Can the window of this lister be saved automatically?
static BOOL position_auto_allowed(Lister *lister)
{
	if (!(environment->env->env_flags & ENVF_AUTO_SNAPSHOT) || !(lister->flags & LISTERF_VIEW_ICONS))
		return FALSE;

	// A zoomed window is not the drawer's normal size
	if (!lister_valid_window(lister) || DOPUS_ATOMIC_LOAD(lister->window->Flags) & WFLG_ZOOMED)
		return FALSE;

	return PositionAutoBuffer(lister);
}

// Snapshot an icon mode lister by itself, if the option is on and the user moved or resized it
void PositionAutoSave(Lister *lister)
{
	struct IBox dims;
	APTR window_ptr;

	if (!position_auto_allowed(lister))
		return;

	position_note_home(lister);

	// Not moved or resized by the user?
	if (position_untouched(lister))
		return;
	dims = *((struct IBox *)&lister->window->LeftEdge);

	window_ptr = dos_requesters_off();
	if (!position_is_saved(lister, &dims))
	{
		PositionUpdate(lister, POSUPF_SAVE);

		// Keep the drawer icon in memory in step (lister_cleanup() skips this with "Always use snapshot")
		if (environment->env->lister_options & LISTEROPTF_SNAPSHOT &&
			SAME_POSITION_NAME(lister->autosave_home, lister->cur_buffer->buf_ExpandedPath))
			PositionUpdate(lister, 0);
	}
	dos_requesters_restore(window_ptr);

	PositionAutoRebase(lister);
}

// Remove position list for a lister
void PositionRemove(Lister *lister, BOOL save)
{
	position_rec *entry;

	// Save?
	if (save)
	{
		// Unsnapshot; auto snapshot must not store the window again as it is now
		PositionAutoRebase(lister);

		// Custom handler?
		if (lister->cur_buffer->buf_CustomHandler[0])
		{
			// Send SnapShot message
			rexx_handler_msg(
				0, lister->cur_buffer, RXMF_WARN, HA_String, 0, "unsnapshot", HA_Value, 1, lister, TAG_END);
			return;
		}
	}

	// Invalid path?
	if (!lister->cur_buffer->buf_ExpandedPath[0] || !(lister->cur_buffer->flags & DWF_VALID))
		return;

	// Lock list
	lock_listlock(&GUI->positions, TRUE);

	// Found?
	if ((entry = position_find(lister->cur_buffer->buf_ExpandedPath)))
	{
		// Clear position flag
		position_forget_stored(entry);
		entry->flags &= ~POSITIONF_POSITION;

		// Remove and free if no format
		if (!(entry->flags & POSITIONF_FORMAT))
		{
			// Remove and free
			Remove((struct Node *)entry);
			FreeMemH((struct Node *)entry);

			// Clear pointer
			lister->pos_rec = 0;
		}

		// Save position?
		if (save)
			SavePositions(&GUI->positions.list, GUI->position_name);
	}

	// Unlock list
	unlock_listlock(&GUI->positions);
}

// Copy position list
void CopyPositions(struct ListLock *source, struct List *dest, APTR memory)
{
	struct Node *node, *new;
	const char *name;
	short size;

	// Lock list
	lock_listlock(source, FALSE);

	// Initialise destination list
	NewList(dest);

	// Go through position list
	for (node = source->list.lh_Head; node->ln_Succ; node = node->ln_Succ)
	{
		// Position?
		if (node->ln_Type == PTYPE_POSITION)
			size = sizeof(position_rec);

		// Leftout
		else
			size = sizeof(leftout_record);

		// Allocate copy sized for full name
		name = (node->ln_Name) ? node->ln_Name : "";
		if ((new = AllocMemH(memory, size + strlen(name) + 1)))
		{
			// Copy data across
			CopyMem((char *)node, (char *)new, size);

			// Set name pointer
			if (node->ln_Type == PTYPE_POSITION)
				new->ln_Name = ((position_rec *)new)->name;
			else
				new->ln_Name = ((leftout_record *)new)->name;

			// Copy name
			strcpy(new->ln_Name, name);

			// Add to new list
			AddTail(dest, new);
		}
	}

	// Unlock list
	unlock_listlock(source);
}

// Free position list
void FreePositions(struct List *list)
{
	struct Node *pos, *next;

	// Go through list
	for (pos = list->lh_Head; pos->ln_Succ; pos = next)
	{
		// Store next
		next = pos->ln_Succ;

		// Free this node
		FreeMemH(pos);
	}

	// Initialise list
	NewList(list);
}
