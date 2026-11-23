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
