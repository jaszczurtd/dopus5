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

// One pass over the icons (snapshot_objects())
typedef struct
{
	BackdropInfo *info;
	BOOL unsnapshot;
	BOOL automatic;		  // After a drag: only what it moved, and nothing that is stored already
	BOOL beep;			  // When nothing could be snapshotted
	BOOL save_positions;  // The position list has changed
#ifdef DISTINCT_OK
	BOOL save_env;
#endif
	short count;
} SnapshotPass;

// The place of an icon is kept in the position list, unless it is there already
static void snapshot_store_record(SnapshotPass *pass, leftout_record *left, short x, short y)
{
	if (!pass->automatic || left->icon_x != x || left->icon_y != y || left->flags & LEFTOUTF_NO_POSITION)
		pass->save_positions = 1;
	left->icon_x = x;
	left->icon_y = y;
	left->flags &= ~LEFTOUTF_NO_POSITION;
}

// Is this icon part of the pass?
static BOOL snapshot_wanted(SnapshotPass *pass, BackdropObject *object, BOOL all, BackdropObject *icon)
{
	if (!object->icon)
		return 0;

	// Icon supplied?
	if (icon)
		return object == icon;

	// The drag leaves locked icons where they are
	if (pass->automatic && object->flags & BDOF_LOCKED)
		return 0;

	return object->state || all;
}

// Can its position be stored here? An AppIcon may do that itself
static BOOL snapshot_supported(SnapshotPass *pass, BackdropObject *object)
{
	if (object->type != BDO_APP_ICON)
		return object->type != BDO_BAD_DISK;

	if (WB_AppIconFlags((struct AppIcon *)object->misc_data) & APPENTF_SNAPSHOT)
	{
		backdrop_appicon_message(object, (pass->unsnapshot) ? BAPPF_UNSNAPSHOT : 0);
		++pass->count;
		return 0;
	}

	// Otherwise, fake snapshot
	return *object->name != 0;
}

// The window of a drawer or group is stored along with its icon
static void snapshot_drawer_window(SnapshotPass *pass, BackdropObject *object)
{
	IPCData *ipc;

	// A drag stores places only; listers save their windows on close (PositionAutoSave())
	if (pass->automatic || !object->icon->do_DrawerData)
		return;

	// Group icon?
	if (object->type == BDO_GROUP)
	{
		GroupData *group;

		// See if group is open
		if ((group = backdrop_find_group(object)))
			*((struct IBox *)&object->icon->do_DrawerData->dd_NewWindow.LeftEdge) = group->dimensions;
		return;
	}

	for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc->node.mln_Succ; ipc = (IPCData *)ipc->node.mln_Succ)
	{
		Lister *lister = IPCDATA(ipc);

		// Is lister from this icon?
		if (lister->backdrop == object)
		{
			PositionUpdate(lister, POSUPF_SAVE);
			break;
		}
	}
}

static void snapshot_appicon(SnapshotPass *pass, BackdropObject *object, short x, short y)
{
	leftout_record *left;
	ULONG iflags;

	lock_listlock(&GUI->positions, TRUE);
	left = PositionAppIcon(object->name);

	if (pass->unsnapshot)
	{
		// All entries: earlier versions added one with each Snapshot of a long name
		for (; left; left = PositionAppIcon(object->name))
		{
			Remove((struct Node *)left);
			FreeMemH(left);
			pass->save_positions = 1;
		}
		unlock_listlock(&GUI->positions);
		return;
	}

	// Create a new entry
	if (!left && (left = AllocMemH(GUI->position_memory, sizeof(leftout_record))))
	{
		stccpy(left->icon_label, object->name, sizeof(left->icon_label));
		left->node.ln_Name = left->name;
		left->node.ln_Type = PTYPE_APPICON;
		left->flags = LEFTOUTF_NO_POSITION;
		AddTail((struct List *)&GUI->positions, (struct Node *)left);
	}

	if (left)
	{
		// Adjust for borders?
		if (!((iflags = GetIconFlags(object->icon)) & ICONF_BORDER_OFF) &&
			(!(environment->env->desktop_flags & DESKTOPF_NO_BORDERS) || (iflags & ICONF_BORDER_ON)))
		{
			// Shift back by border size
			x -= ICON_BORDER_X;
			y -= ICON_BORDER_Y_TOP;
		}
		snapshot_store_record(pass, left, x, y);
	}
	unlock_listlock(&GUI->positions);
}

// A left-out not in the list is a temporary one
static void snapshot_leftout(SnapshotPass *pass, BackdropObject *object, short x, short y)
{
	struct Node *node;

	lock_listlock(&GUI->positions, 0);
	for (node = GUI->positions.list.lh_Head; node->ln_Succ; node = node->ln_Succ)
		if (node->ln_Type == PTYPE_LEFTOUT && object->misc_data == (IPTR)node)
			break;

	if (node->ln_Succ)
		snapshot_store_record(pass, (leftout_record *)node, x, y);
	unlock_listlock(&GUI->positions);
}

#ifdef DOPUS_AXRT
// Volumes on the desktop and files of the desktop folder: the position goes to
// the position list, not into a Disk.info in the root of a Linux file system
// or a .info next to the Linux file (which would then show its frozen image
// instead of the icon theme's)
static void snapshot_desktop(SnapshotPass *pass, BackdropObject *object, short x, short y)
{
	char key[300];
	short old_x, old_y;

	if (object->type == BDO_DISK)
		stccpy(key, object->name, sizeof(key));
	else
		lsprintf(key, "desktop:%s", (IPTR)object->name);

	if (pass->automatic && PositionDiskFind(key, &old_x, &old_y) && old_x == x && old_y == y)
		return;

	if (!PositionDiskStore(key, x, y))
		return;

	// The next layout of the desktop uses it (backdrop_get_icon())
	if (pass->unsnapshot)
		object->flags &= ~BDOF_CUSTOM_POS;
	else
	{
		object->custom_pos = ((ULONG)(UWORD)x << 16) | (UWORD)y;
		object->flags |= BDOF_CUSTOM_POS;
	}
}

static BOOL snapshot_on_linux_desktop(SnapshotPass *pass, BackdropObject *object)
{
	return pass->info->flags & BDIF_MAIN_DESKTOP && (object->type == BDO_DISK || object->type == BDO_LEFT_OUT);
}
#endif

static char *snapshot_icon_name(BackdropObject *object)
{
	return (object->icon->do_Type == WBDISK) ? "Disk" : object->name;
}

static void snapshot_set_position(struct DiskObject *icon, BOOL unsnapshot, short x, short y)
{
	// Using Workbench positions?
	if (environment->env->display_options & DISPOPTF_ICON_POS)
	{
		icon->do_CurrentX = (unsnapshot) ? NO_ICON_POSITION : x - WBICONMAGIC_X;
		icon->do_CurrentY = (unsnapshot) ? NO_ICON_POSITION : y - WBICONMAGIC_Y;

		// Remove Opus position from icon
		if (environment->env->display_options & DISPOPTF_REMOPUSPOS)
			SetIconFlags(icon, GetIconFlags(icon) & ~ICONF_POSITION_OK);
	}

	// Using Opus positions
	else
	{
		SetIconFlags(icon, GetIconFlags(icon) | ICONF_POSITION_OK);
		SetIconPosition(icon, x, y);
	}
}

typedef struct
{
	LONG x, y;			   // Workbench position
	short opus_x, opus_y;  // Opus position
	ULONG flags;
} IconPlace;

static void snapshot_get_place(struct DiskObject *icon, IconPlace *place)
{
	place->x = icon->do_CurrentX;
	place->y = icon->do_CurrentY;
	GetIconPosition(icon, &place->opus_x, &place->opus_y);
	place->flags = GetIconFlags(icon);
}

// Store the place of a dragged icon in its file, unless it is there already. Only
// the place: the icon in memory may have another image than the file, or older
// contents. An icon that is not on disk is not created
static BOOL snapshot_write_place(char *name, short x, short y)
{
	struct DiskObject *disk;
	IconPlace before, after;
	BOOL written = 0;

	if (!(disk = GetDiskObject(name)))
		return 0;

	snapshot_get_place(disk, &before);
	snapshot_set_position(disk, FALSE, x, y);
	snapshot_get_place(disk, &after);
	if (before.x != after.x || before.y != after.y || before.opus_x != after.opus_x || before.opus_y != after.opus_y ||
		before.flags != after.flags)
		written = WriteIcon(name, disk);

	FreeDiskObject(disk);
	return written;
}

// The icon file has been written, reload it in its lister
static void snapshot_reload(SnapshotPass *pass, BackdropObject *object)
{
	char name[256];

#ifdef DOPUS_AXRT
	if (pass->unsnapshot)
		object->flags &= ~BDOF_LISTER_PINNED;
	else
		object->flags |= BDOF_LISTER_PINNED;
#endif

	// In quotes, as the name can have spaces
	snprintf(name, sizeof(name), "\"%s.info\"", snapshot_icon_name(object));
	rexx_lister_reload_file(pass->info->lister, name);
}

// Save the position to the icon; FALSE when nothing was written
static BOOL snapshot_icon_file(SnapshotPass *pass, BackdropObject *object, short x, short y)
{
	BPTR lock, old;
	BOOL written = 0;

	if (!pass->automatic)
		snapshot_set_position(object->icon, pass->unsnapshot, x, y);

	if (!(lock = backdrop_icon_lock(object)))
		return 0;
	old = CurrentDir(lock);

	if (!pass->automatic)
		written = WriteIcon(snapshot_icon_name(object), object->icon);
	else if (!disk_write_protected("") && (written = snapshot_write_place(snapshot_icon_name(object), x, y)))
		snapshot_set_position(object->icon, FALSE, x, y);

	if (written && pass->info->lister)
		snapshot_reload(pass, object);

	CurrentDir(old);
	UnLock(lock);
	return written;
}

static void snapshot_object(SnapshotPass *pass, BackdropObject *object)
{
	BackdropInfo *info = pass->info;
	BOOL written = 1;

	// "No position" for UnSnapshot
	short x = -1, y = -1;

	if (!pass->unsnapshot)
	{
		snapshot_drawer_window(pass, object);
		x = object->pos.Left;
		y = object->pos.Top;
	}

	if (object->type == BDO_APP_ICON)
		snapshot_appicon(pass, object, x, y);

	// Left-out on desktop?
	else if (object->type == BDO_LEFT_OUT && !(object->flags & BDOF_DESKTOP_FOLDER) && info->flags & BDIF_MAIN_DESKTOP)
		snapshot_leftout(pass, object, x, y);

#ifdef DOPUS_AXRT
	else if (snapshot_on_linux_desktop(pass, object))
		snapshot_desktop(pass, object, x, y);
#endif

#ifdef DISTINCT_OK
	// Distinct icon positions?
	else if (environment->env->desktop_flags & DESKTOPF_DISTINCT && info->flags & BDIF_MAIN_DESKTOP)
	{
		desktop_snapshot_icon(object, x, y);
		pass->save_env = 1;
	}
#endif

	else if (info->flags & BDIF_GROUP)
		group_snapshot_icon(info, object, x, y);

	else
		written = snapshot_icon_file(pass, object, x, y);

	// Automatically, only count what was written
	if (!pass->automatic || written)
		++pass->count;
}

static void snapshot_objects(SnapshotPass *pass, BOOL all, BackdropObject *icon)
{
	BackdropInfo *info = pass->info;
	BackdropObject *object;

	lock_listlock(&info->objects, 0);
	lock_listlock(&GUI->lister_list, 0);
	lock_listlock(&GUI->group_list, 0);

	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		if (!snapshot_wanted(pass, object, all, icon))
			continue;
		pass->beep = !pass->automatic;

		if (snapshot_supported(pass, object))
			snapshot_object(pass, object);

		if (icon)
			break;
	}

	// Failed to do anything?
	if (!pass->count && pass->beep)
		DisplayBeep(info->window->WScreen);

	unlock_listlock(&GUI->group_list);
	unlock_listlock(&info->objects);
	unlock_listlock(&GUI->lister_list);

#ifdef DISTINCT_OK
	if (pass->save_env && environment->env->flags & ENVF_CHANGED)
	{
		if (environment_save(environment, environment->path, 0, 0))
			environment->env->flags &= ~ENVF_CHANGED;
	}
#endif

	if (pass->save_positions)
	{
		lock_listlock(&GUI->positions, 0);
		SavePositions(&GUI->positions.list, GUI->position_name);
		unlock_listlock(&GUI->positions);
	}

	// If this is a lister, update its datestamp
	if (info->lister && (pass->count || !pass->automatic))
		update_buffer_stamp(info->lister);
}

// Snapshot objects
void backdrop_snapshot(BackdropInfo *info, BOOL unsnapshot, BOOL all, BackdropObject *icon)
{
	SnapshotPass pass = {info, unsnapshot};

	snapshot_objects(&pass, all, icon);
}

// Save the positions of the icons that were just dragged, if the option is on
void backdrop_auto_snapshot(BackdropInfo *info)
{
	SnapshotPass pass = {info, FALSE, TRUE};
	APTR window_ptr;

	if (!(environment->env->env_flags & ENVF_AUTO_SNAPSHOT))
		return;

	if (info->lister && !PositionAutoBuffer(info->lister))
		return;

	window_ptr = dos_requesters_off();
	snapshot_objects(&pass, FALSE, 0);
	dos_requesters_restore(window_ptr);
}
