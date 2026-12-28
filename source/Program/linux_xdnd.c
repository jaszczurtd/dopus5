/*

Directory Opus 5
AxRT (Linux) port: dropping files on windows of Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A drag of files out of a lister or off the desktop that ends where AxRT
 * finds no window of ours (WhichLayer() returns no layer) ends over the
 * window of another program. The files go to it as a Linux file manager
 * would drop them (linux_xdnd_host.c); a program that takes them gets them
 * like an AppWindow gets dropped icons.
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_xdnd.h"
#include "linux_xdnd_host.h"
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"

#define XDND_PATH_LEN 1024

typedef struct
{
	char **paths;
	int count, max;
	char *name; // AmigaDOS name being built
	char *host;
} DropList;

static BOOL droplist_init(DropList *list, int max)
{
	memset(list, 0, sizeof(*list));
	if (max < 1 || !(list->paths = AllocVec(max * sizeof(char *), MEMF_CLEAR)))
		return FALSE;
	if (!(list->name = AllocVec(XDND_PATH_LEN * 2, 0)))
	{
		FreeVec(list->paths);
		return FALSE;
	}
	list->host = list->name + XDND_PATH_LEN;
	list->max = max;
	return TRUE;
}

// Adds the file named in list->name if it is on the Linux file system
static void droplist_add(DropList *list)
{
	char *copy;

	if (list->count < list->max && linux_host_path(list->name, list->host, XDND_PATH_LEN) &&
		(copy = AllocVec(strlen(list->host) + 1, 0)))
	{
		strcpy(copy, list->host);
		list->paths[list->count++] = copy;
	}
}

static BOOL droplist_drop(DropList *list, short x, short y)
{
	BOOL taken = FALSE;
	int i;

	if (list->count > 0)
		taken = (xdndhost_drop(x, y, (const char *const *)list->paths, list->count) == XDNDHOST_TAKEN);
	for (i = 0; i < list->count; i++)
		FreeVec(list->paths[i]);
	FreeVec(list->paths);
	FreeVec(list->name);
	return taken;
}

BOOL linux_drop_entries(DirBuffer *buffer, DirEntry *entry, BOOL multi, short x, short y)
{
	DropList list;
	DirEntry *first = entry;
	BOOL taken;
	int count = 1;

	// Files of a device list or a custom handler are no host files
	if (!buffer->buf_Path[0] || buffer->buf_CustomHandler[0] || (buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST)))
		return FALSE;

	if (multi)
	{
		count = buffer->buf_SelectedFiles[0] + buffer->buf_SelectedDirs[0];
		first = get_entry(&buffer->entry_list, 1, ENTRY_ANYTHING);
	}
	if (!first || !droplist_init(&list, count))
		return FALSE;

	// The same entries as an AppMessage would carry (alloc_appmsg_files())
	for (entry = first; entry && list.count < count;)
	{
		stccpy(list.name, buffer->buf_Path, XDND_PATH_LEN);
		if (AddPart(list.name, entry->de_Node.dn_Name, XDND_PATH_LEN))
			droplist_add(&list);
		if (!multi)
			break;
		entry = get_entry((struct MinList *)entry, 1, ENTRY_ANYTHING);
	}

	if (!(taken = droplist_drop(&list, x, y)))
		return FALSE;

	// Like a drop on an AppWindow, the files are no longer selected
	for (entry = first; entry;)
	{
		DirEntry *next = multi ? get_entry((struct MinList *)entry, 1, ENTRY_ANYTHING) : 0;

		deselect_entry(buffer, entry);
		entry = next;
	}
	return TRUE;
}

BOOL linux_drop_icons(BackdropInfo *info, short x, short y)
{
	BackdropObject *object;
	DropList list;
	int count = 0;

	lock_listlock(&info->objects, 0);
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
		if (object->state && object->type != BDO_APP_ICON && object->type != BDO_GROUP && object->type != BDO_BAD_DISK)
			count++;
	if (!droplist_init(&list, count))
	{
		unlock_listlock(&info->objects);
		return FALSE;
	}
	for (object = (BackdropObject *)info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
	{
		if (object->state && object->type != BDO_APP_ICON && object->type != BDO_GROUP &&
			object->type != BDO_BAD_DISK && desktop_icon_path(object, list.name, XDND_PATH_LEN, 0))
			droplist_add(&list);
	}
	unlock_listlock(&info->objects);

	return droplist_drop(&list, x, y);
}

typedef struct
{
	struct ArgArray *args;
	BPTR destination;
	char *name;
	char *first_dir;
	BOOL failed;
} ClipboardPaste;

char *linux_paste_destination(Lister *lister)
{
	if (!lister)
		return environment->env->desktop_location;

	DirBuffer *buffer = lister->cur_buffer;
	if (lister->flags & (LISTERF_BUSY | LISTERF_LOCK) || !(buffer->flags & DWF_VALID) ||
		buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST | DWF_TRASH) || buffer->buf_CustomHandler[0] ||
		!buffer->buf_Path[0])
		return NULL;
	return buffer->buf_Path;
}

// File operations in a lister use the directory and the original leaf
// names. The file itself stays in place until Paste starts a move.
BOOL linux_entry_cut(DirBuffer *buffer, DirEntry *entry)
{
	return buffer->buf_HostDir && entry->de_Node.dn_Succ && xdndhost_cut(buffer->buf_HostDir, entry->de_Node.dn_Name);
}

BOOL linux_clip_source(Lister *lister)
{
	return lister && !(lister->flags & LISTERF_VIEW_ICONS) && linux_paste_destination(lister) &&
		   lister->cur_buffer->buf_HostDir;
}

BOOL linux_can_paste(Lister *lister)
{
	return lister && linux_paste_destination(lister) && xdndhost_can_paste();
}

static void refresh_cut_entries(void)
{
	IPC_ListCommand(&GUI->lister_list, LISTER_REFRESH_WINDOW, REFRESHF_FULL, 0, 0);
}

static BOOL offer_entries(DirBuffer *buffer, DirEntry *clicked, BOOL cut)
{
	if (clicked && !(clicked->de_Flags & ENTF_SELECTED))
	{
		const char *name = clicked->de_Node.dn_Name;
		return xdndhost_offer(buffer->buf_HostDir, &name, 1, cut);
	}

	long count = buffer->buf_SelectedDirs[0] + buffer->buf_SelectedFiles[0];
	if (count < 1)
		return FALSE;
	const char **names = AllocVec(count * sizeof(*names), 0);
	if (!names)
		return FALSE;
	long n = 0;
	for (DirEntry *entry = get_entry(&buffer->entry_list, 1, ENTRY_ANYTHING); entry && n < count;
		 entry = get_entry((struct MinList *)entry, 1, ENTRY_ANYTHING))
		names[n++] = entry->de_Node.dn_Name;
	BOOL ok = n == count && xdndhost_offer(buffer->buf_HostDir, names, n, cut);
	FreeVec(names);
	return ok;
}

void linux_clip_entries(Lister *lister, DirEntry *clicked, BOOL cut)
{
	if (!linux_clip_source(lister))
		return;
	DirBuffer *buffer = lister->cur_buffer;
	buffer_lock(buffer, FALSE);
	BOOL ok = offer_entries(buffer, clicked, cut);
	buffer_unlock(buffer);
	if (ok)
		refresh_cut_entries();
	else
		DisplayBeep(GUI->screen_pointer);
}

BOOL linux_clipboard_key(Lister *lister, char key)
{
	if (key == 'v')
		linux_paste_clipboard(lister);
	else if ((key == 'c' || key == 'x') && linux_clip_source(lister))
		linux_clip_entries(lister, NULL, key == 'x');
	else
		return FALSE;
	return TRUE;
}

static void clipboard_add_file(const char *path, int directory, int link, void *data)
{
	ClipboardPaste *paste = data;
	struct ArgArrayEntry *entry;
	char *leaf;
	size_t parent_len;
	BPTR lock;

	if (paste->failed || !linux_root_path(paste->name, FUNC_PATH_LEN, path))
		return;

	leaf = (char *)FilePart(paste->name);
	parent_len = leaf - paste->name;
	char first = *leaf;
	*leaf = 0;
	lock = Lock(paste->name, ACCESS_READ);
	*leaf = first;
	if (!lock)
		return;
	BOOL same = SameLock(lock, paste->destination) == LOCK_SAME;
	UnLock(lock);
	if (same)
		return;

	if (!(entry = NewArgArrayEntry(paste->args, paste->name)))
	{
		paste->failed = TRUE;
		return;
	}
	entry->ae_Flags = (directory ? AEF_DIR : 0) | (link ? AEF_LINK : 0);
	if (++paste->args->aa_Count == 1)
	{
		memcpy(paste->first_dir, paste->name, parent_len);
		paste->first_dir[parent_len] = 0;
	}
}

// An image in the clipboard (a screenshot) goes to dest as a new PNG file
static BOOL paste_clipboard_image(const char *dest)
{
	char *paths = AllocVec(DOPUS_PATH_SIZE * 2, 0);
	if (!paths)
		return FALSE;
	char *program = paths + DOPUS_PATH_SIZE;
	BOOL saved = linux_host_path(dest, paths, DOPUS_PATH_SIZE) && linux_dialog_program(program, DOPUS_PATH_SIZE) &&
				 dialoghost_save_clipboard_image(program, paths);
	FreeVec(paths);
	return saved;
}

static BOOL paste_files(Lister *lister, ClipboardPaste *paste, char *dest, int move, unsigned long owner)
{
	BOOL launched = function_launch(FUNCTION_RUN_FUNCTION_EXTERNAL,
									move ? def_function_move : def_function_copy,
									0,
									lister ? 0 : FUNCF_RESCAN_DESKTOP,
									NULL,
									lister,
									paste->first_dir,
									dest,
									paste->args,
									NULL,
									NULL);
	paste->args = NULL;
	if (launched && move && xdndhost_consume(owner))
		refresh_cut_entries();
	return launched;
}

void linux_paste_clipboard(Lister *lister)
{
	ClipboardPaste paste = {0};
	char *dest = linux_paste_destination(lister);
	BOOL launched = FALSE;

	if (dest && *dest && (paste.destination = Lock(dest, ACCESS_READ)) &&
		(paste.name = AllocVec(FUNC_PATH_LEN * 2, 0)) && (paste.args = NewArgArray()))
	{
		paste.first_dir = paste.name + FUNC_PATH_LEN;
		paste.args->aa_Flags = AAF_FIXED_PATHS;
		unsigned long owner = 0;
		int move = xdndhost_clipboard_files(clipboard_add_file, &paste, &owner);

		if (paste.args->aa_Count && !paste.failed)
		{
			launched = paste_files(lister, &paste, dest, move, owner);
		}
		else if (move < 0 && (launched = paste_clipboard_image(dest)) && !lister &&
				 environment->env->env_flags & ENVF_DESKTOP_FOLDER)
			misc_startup("dopus_desktop_update", MENU_UPDATE_DESKTOP, GUI->window, 0, TRUE);
	}
	UnLock(paste.destination);
	FreeVec(paste.name);
	FreeArgArray(paste.args);
	if (!launched)
		DisplayBeep(GUI->screen_pointer);
}

DOPUS_FUNC(function_paste_clipboard)
{
	Lister *lister;
	lock_listlock(&GUI->lister_list, FALSE);
	lister = lister_view_target();
	if (lister)
		IPC_Command(lister->ipc, LISTER_DO_FUNCTION, 0, (APTR)MENU_PASTE_CLIPBOARD, 0, 0);
	unlock_listlock(&GUI->lister_list);
	if (!lister)
		linux_paste_clipboard(NULL);
	return 1;
}
