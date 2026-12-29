/*

Directory Opus 5
AxRT (Linux) port: the Trash view of a lister

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A lister that reads the files/ of a trash of the user (Trash:, the
 * Trash of the desktop) shows the items of every trash of the user in its
 * special buffer instead (DWF_TRASH): a section for each trash that holds
 * items, headed by a row with its disk and the number of its items. An item
 * shows the name it had, its size (of a directory: its tree, from
 * directorysizes), when it was deleted, and the directory it was deleted
 * from as its comment; DE_LinuxTrash keeps where it is in files/. The local
 * trashes are read here, those of network shares come from the last look
 * of the thread of the Trash, which does not wait for a share that does not
 * answer when DOpus asks.
 */

#include "dopus.h"
#include "linux_trash.h"
#include "linux_trash_view.h"
#include "linux_launch.h"
#include <dopus/linux_names.h>

// The most trashes of a kind the view shows
#define VIEW_TRASHES 16

// The kind and the rights of the owner in TrashEntry.mode (POSIX values:
// the tasks of DOpus do not see <sys/stat.h> of Linux)
#define VIEW_MODE_DIR(mode) (((mode) & 0170000) == 0040000)
#define VIEW_MODE_READ 0400
#define VIEW_MODE_WRITE 0200
#define VIEW_MODE_EXEC 0100

BOOL linux_trash_view_path(const char *name)
{
	char *host;
	BOOL found;

	// Each form of the path of a trash names it: Trash:, .Trash-1000/files
	if (!strstri(name, "trash") || !(host = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)))
		return FALSE;
	found = linux_host_path(name, host, DOPUS_PATH_SIZE) && trashhost_is_files(host);
	FreeVec(host);
	return found;
}

// The items of one trash for the view, while they are read
typedef struct
{
	DirBuffer *buffer;
	struct MinList items;
	long section, count, files, dirs;
	const char *trash;
	char *text;
} ViewFill;

// A selected item of the view: its name, the directory it was deleted from
// and where it lies in files/ of its trash
typedef struct
{
	struct MinNode node;
	char *name, *origin;
	char host[1];
} ViewItem;

// What the user has in the view, which a read for a change of the trashes
// keeps: the selected items (ViewItem) and the item at the top row (where it
// lies in files/; NULL for the row of a section), else that row
typedef struct
{
	struct MinList items;
	char *top;
	long offset;
} ViewKeep;

// The protection bits of AmigaDOS for the rights of the owner in mode
static ULONG view_protection(unsigned int mode)
{
	ULONG prot = 0;

	if (!(mode & VIEW_MODE_READ))
		prot |= FIBF_READ;
	if (!(mode & VIEW_MODE_WRITE))
		prot |= FIBF_WRITE | FIBF_DELETE;
	if (!(mode & VIEW_MODE_EXEC))
		prot |= FIBF_EXECUTE;
	return prot;
}

// An item of a trash (trashhost_items()) as an entry of the view
static void view_item(const TrashEntry *item, void *data)
{
	ViewFill *fill = data;
	const char *name = strrchr(item->path, '/');
	struct DateStamp date;
	DirEntry *entry;
	BOOL dir = VIEW_MODE_DIR(item->mode);
	long long size = item->size < 0 ? 0 : item->size;
	size_t len;

	// Where it is in files/ must fit a path of DOpus
	if (strlen(fill->trash) + strlen(item->name) + sizeof("/files/") > DOPUS_PATH_SIZE)
		return;

	// The directory it was in, as its comment ("/" for the root)
	name = name ? name + 1 : item->path;
	if (!*name)
		name = item->name;
	len = (name - item->path > 1) ? (size_t)(name - item->path - 1) : 1;
	stccpy(fill->text, item->path, (len < DOPUS_PATH_SIZE) ? len + 1 : DOPUS_PATH_SIZE);

	date_from_host(item->deleted >= 0 ? item->deleted : item->modified, &date);
	if (!(entry = create_file_entry(fill->buffer,
									0,
									(char *)name,
									(UQUAD)size,
									dir ? ST_USERDIR : ST_FILE,
									&date,
									fill->text,
									view_protection(item->mode),
									0,
									0,
									0,
									0)))
		return;

	direntry_set_mode(entry, item->mode & 07777);

	// Where it is in files/
	lsprintf(fill->text, "%s/files/%s", (IPTR)fill->trash, (IPTR)item->name);
	if (!direntry_add_string(fill->buffer, entry, DE_LinuxTrash, fill->text))
		return;
	entry->de_UserData = fill->section;
	AddTail((struct List *)&fill->items, (struct Node *)entry);
	fill->count++;
	if (dir)
		fill->dirs++;
	else
		fill->files++;
}

// The trashes of kind that hold items into used (VIEW_TRASHES of them):
// the local ones as they are now, those of network shares as their thread
// last saw them. Returns how many went into used
static int view_used(int kind, TrashUsed *used)
{
	int count = (kind == TRASH_LOCAL) ? trashhost_used(NULL, kind, used, VIEW_TRASHES)
									  : trashhost_watch_used(kind, used, VIEW_TRASHES);

	return count < VIEW_TRASHES ? count : VIEW_TRASHES;
}

// The trash of used: the directory of its files/, into trash
// (DOPUS_PATH_SIZE)
static void view_trash_dir(const TrashUsed *used, char *trash)
{
	stccpy(trash, used->files, DOPUS_PATH_SIZE);
	if (strlen(trash) > 6 && !strcmp(trash + strlen(trash) - 6, "/files"))
		trash[strlen(trash) - 6] = 0;
}

// The items of a trash (used: its files/ and top directory) after the row
// of its section, at the end of the buffer
static void view_trash(ViewFill *fill, const TrashUsed *used)
{
	char *trash = fill->text + DOPUS_PATH_SIZE;
	struct Node *node;
	DirEntry *row;
	const char *disk;

	view_trash_dir(used, trash);
	fill->trash = trash;
	fill->count = 0;
	++fill->section;
	NewList((struct List *)&fill->items);
	trashhost_items(trash, view_item, fill);
	if (!fill->count)
		return;

	// The row of the section: a disk, its name and the number of items
	disk = used->top[0] ? used->top : (const char *)GetString(&locale, MSG_LINUX_TRASH_HOME);
	if (strlen(disk) + strlen(GetString(&locale, MSG_LINUX_TRASH_ITEMS)) + 16 > DOPUS_PATH_SIZE)
		disk = FilePart((char *)disk);
	lsprintf(fill->text, GetString(&locale, MSG_LINUX_TRASH_ITEMS), (IPTR)disk, fill->count);
	if ((row =
			 create_file_entry(fill->buffer, 0, (char *)disk, DLT_DEVICE, ENTRY_DEVICE, 0, 0, 0, 0, fill->text, 0, 0)))
	{
		row->de_UserData = fill->section;
		AddTail((struct List *)&fill->buffer->entry_list, (struct Node *)row);
	}
	while ((node = RemHead((struct List *)&fill->items)))
		AddTail((struct List *)&fill->buffer->entry_list, node);
}

// The item of the view that lies at host is kept selected
static BOOL view_kept(const ViewKeep *keep, const char *host)
{
	ViewItem *item;

	for (item = (ViewItem *)keep->items.mlh_Head; item->node.mln_Succ; item = (ViewItem *)item->node.mln_Succ)
		if (!strcmp(item->host, host))
			return TRUE;
	return FALSE;
}

// The view read again (buffer locked): the items kept selected again, the
// item at the top row there again (else the row), as far as they are left
static void view_reselect(DirBuffer *buffer, const ViewKeep *keep)
{
	DirEntry *entry, *top = 0;
	const char *host;

	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		if (!(host = (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags)))
			continue;
		if (!top && keep->top && !strcmp(host, keep->top))
			top = entry;
		if (view_kept(keep, host))
		{
			entry->de_Flags |= ENTF_SELECTED;
			select_update_info(entry, buffer);
		}
	}
	buffer->buf_VertOffset = top ? lister_line_of_entry(buffer, top) : keep->offset;
}

// linux_trash_view_read(), with what the user had in the view when keep
static void view_read(FunctionHandle *handle, Lister *lister, ULONG side, const ViewKeep *keep)
{
	TrashUsed *used = AllocVec(sizeof(TrashUsed) * VIEW_TRASHES, MEMF_ANY);
	ViewFill fill;
	DirBuffer *buffer;
	int count, num, kind;

	memset(&fill, 0, sizeof(fill));
	if (!used || !(fill.text = AllocVec(DOPUS_PATH_SIZE * 2, MEMF_ANY)))
	{
		FreeVec(used);
		function_error_text(handle, ERROR_NO_FREE_STORE);
		return;
	}

	// The special buffer of the lister, with the field titles (a read for a
	// change of the trashes leaves the status as it is)
	IPC_Command(lister->ipc, LISTER_SHOW_TRASH, side, 0, 0, REPLY_NO_PORT);
	if (!keep)
		status_text_side(lister, side, GetString(&locale, MSG_READING_DIRECTORY));
	fill.buffer = buffer = lister->special_buffer;
	buffer_lock(buffer, TRUE);
	stccpy(buffer->buf_CustomTitle, GetString(&locale, MSG_LINUX_TRASH_NAME), sizeof(buffer->buf_CustomTitle));

	// The local trashes, then those of the network shares
	for (kind = TRASH_LOCAL; kind <= TRASH_REMOTE; kind <<= 1)
		for (num = 0, count = view_used(kind, used); num < count; num++)
			view_trash(&fill, used + num);

	// Sorted for the lister
	linux_trash_view_sort(buffer);
	if (keep)
		view_reselect(buffer, keep);
	buffer_unlock(buffer);
	FreeVec(fill.text);
	FreeVec(used);

	// Shown as after the read of a directory: the title and the status, in
	// icon mode the icons of the items
	IPC_Command(lister->ipc,
				LISTER_REFRESH_WINDOW,
				REFRESHF_UPDATE_NAME | REFRESHF_STATUS | REFRESHF_SLIDERS,
				(APTR)(IPTR)side,
				0,
				0);
	if (lister->flags & (LISTERF_VIEW_ICONS | LISTERF_ICON_ACTION))
		lister_get_icons(handle, lister, 0, GETICONSF_SHOW);
}

void linux_trash_view_read(FunctionHandle *handle, Lister *lister, ULONG side)
{
	view_read(handle, lister, side, 0);
}

void linux_trash_view_sort(DirBuffer *buffer)
{
	struct MinList items;
	DirEntry *entry, *next, **rows;
	struct Node *node;
	long count = 0, num, files = 0, dirs = 0;

	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
		if (entry->de_Node.dn_Type == ENTRY_DEVICE)
			count++;
	if (!(rows = AllocVec(sizeof(DirEntry *) * (count + 1), MEMF_CLEAR)))
		return;

	// The rows of the sections apart, all items in one list (the rejected
	// ones too: they are tested again)
	NewList((struct List *)&items);
	for (count = 0; (entry = (DirEntry *)RemHead((struct List *)&buffer->entry_list));)
	{
		if (entry->de_Node.dn_Type == ENTRY_DEVICE)
			rows[count++] = entry;
		else
			AddTail((struct List *)&items, (struct Node *)entry);
	}
	while ((entry = (DirEntry *)RemHead((struct List *)&buffer->reject_list)))
	{
		entry->de_Flags &= ~ENTF_REJECTED;
		AddTail((struct List *)&items, (struct Node *)entry);
	}
	for (entry = (DirEntry *)items.mlh_Head; entry->de_Node.dn_Succ; entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		if (ENTRYTYPE(entry->de_Node.dn_Type) == ENTRY_FILE)
			files++;
		else
			dirs++;
	}

	// Sorted as one list by the list format of the buffer
	buffer->buf_TotalEntries[0] = 0;
	LISTER_LINES_CLEAR(buffer);
	buffer->buf_TotalFiles[0] = 0;
	buffer->buf_TotalDirs[0] = 0;
	buffer->buf_TotalBytes[0] = 0;
	buffer->buf_SelectedFiles[0] = 0;
	buffer->buf_SelectedDirs[0] = 0;
	buffer->buf_SelectedBytes[0] = 0;
	buffer->first_file = 0;
	buffer->first_dir = 0;
	buffer_sort_list(buffer, &items, files, dirs);

	// Each row of a section with its items after it, in the sorted order
	NewList((struct List *)&items);
	while ((node = RemHead((struct List *)&buffer->entry_list)))
		AddTail((struct List *)&items, node);
	for (num = 0; num < count; num++)
	{
		AddTail((struct List *)&buffer->entry_list, (struct Node *)rows[num]);
		++buffer->buf_TotalEntries[0];
		LISTER_LINES_ADD(buffer, rows[num]);
		for (entry = (DirEntry *)items.mlh_Head; (next = (DirEntry *)entry->de_Node.dn_Succ); entry = next)
		{
			if (entry->de_UserData == rows[num]->de_UserData)
			{
				Remove((struct Node *)entry);
				AddTail((struct List *)&buffer->entry_list, (struct Node *)entry);
			}
		}
	}
	while ((node = RemHead((struct List *)&items)))
		AddTail((struct List *)&buffer->entry_list, node);
	buffer->first_file = 0;
	buffer->first_dir = 0;
	buffer->buf_ShowHidden = environment_show_hidden();
	FreeVec(rows);
}

void linux_trash_view_open(Lister *lister, DirEntry *entry, UWORD qual)
{
	const char *host = (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags);
	char *path, *dir;
	short action;

	if (TRASH_VIEW_SECTION(lister->cur_buffer, entry) || !host || !(path = AllocVec(DOPUS_PATH_SIZE * 2, MEMF_ANY)))
		return;
	dir = path + DOPUS_PATH_SIZE;
	if (linux_root_path(path, DOPUS_PATH_SIZE, host))
	{
		// A directory: a lister reads it in its trash (a new one with shift)
		if (entry->de_Node.dn_Type >= ENTRY_DIRECTORY)
		{
			AddPart(path, "", DOPUS_PATH_SIZE);
			if (!(qual & IEQUAL_ANYSHIFT) || !read_new_lister(path, lister, qual))
				read_directory(lister, path, GETDIRF_CANMOVEEMPTY | GETDIRF_CANCHECKBUFS);
		}

		// A file: the action of its filetype, in the directory of files/
		else
		{
			if (qual & IEQUALIFIER_CONTROL)
				action = FTTYPE_CTRL_DOUBLECLICK;
			else if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
				action = FTTYPE_ALT_DOUBLECLICK;
			else
				action = FTTYPE_DOUBLE_CLICK;
			stccpy(dir, path, DOPUS_PATH_SIZE);
			*PathPart(dir) = 0;
			function_launch(FUNCTION_FILETYPE,
							0,
							(qual << 16) | action,
							(qual & IEQUAL_ANYSHIFT) ? 0 : FUNCF_RUN_NO_ICONS,
							0,
							0,
							dir,
							0,
							BuildArgArray(path, 0),
							0,
							0);
		}
	}
	FreeVec(path);
}

/****************************** The buttons of the view ******************************/

// Restore Selected Items, Empty Trash
#define BAR_BUTTONS LINUX_TRASH_BAR_BUTTONS

// The lister active last (linux_trash_view_lister_active())
static Lister *view_last_lister;

void linux_trash_view_lister_active(Lister *lister)
{
	DOPUS_ATOMIC_STORE(view_last_lister, lister);
}

void linux_trash_view_lister_gone(Lister *lister)
{
	Forbid();
	DOPUS_ATOMIC_CLEAR_IF(view_last_lister, lister);
	Permit();
}

Lister *linux_trash_view_last_lister(void)
{
	Lister *lister = DOPUS_ATOMIC_LOAD(view_last_lister);

	// Not one hidden as an icon or shrunk to its title bar since
	if (lister && ((DOPUS_ATOMIC_LOAD(lister->flags) & LISTERF_ICONIFIED) ||
				   (DOPUS_ATOMIC_LOAD(lister->more_flags) & LISTERF_TITLEBARRED)))
		return 0;
	return lister;
}

// The commands of the buttons, and the read of the view for a change of the
// trashes (linux_trash_view_init())
static Cfg_Function *bar_functions[BAR_BUTTONS];
static Cfg_Function *view_function;

void linux_trash_view_init(void)
{
	bar_functions[0] = new_default_function("TrashRestore", global_memory_pool);
	bar_functions[1] = new_default_function("TrashEmpty", global_memory_pool);
	view_function = new_default_function("TrashView", global_memory_pool);
}

// The lister shows buffer with the row of buttons: the view as a list of names
static BOOL bar_wanted(Lister *lister, DirBuffer *buffer)
{
	return buffer && (buffer->more_flags & DWF_TRASH) && !(lister->flags & LISTERF_VIEW_ICONS);
}

short linux_trash_view_bar_place(Lister *lister,
								 GUI_Element *area,
								 DirBuffer *buffer,
								 short left,
								 short top,
								 short width)
{
	area->box.Left = left;
	area->box.Top = top;
	area->box.Width = width;
	area->box.Height = bar_wanted(lister, buffer) ? lister->window->WScreen->RastPort.Font->tf_YSize + 6 : 0;
	area->font = lister->window->WScreen->RastPort.Font;
	display_gui_complete(area, lister->window->RPort);
	return top + area->box.Height;
}

short linux_trash_view_bar_height(Lister *lister)
{
	return bar_wanted(lister, lister->cur_buffer) ? lister->trash_area.box.Height : 0;
}

BOOL linux_trash_view_bar_stale(Lister *lister)
{
	return !(lister->flags & LISTERF_VIEW_ICONS) &&
		   (lister->trash_area.box.Height > 0) != bar_wanted(lister, lister->cur_buffer);
}

// Button num of the row: two halves with a gap between them
static void bar_button(Lister *lister, short num, struct Rectangle *rect)
{
	GUI_Element *area = &lister->trash_area;
	short half = (area->box.Width - 2) / 2;

	rect->MinY = area->rect.MinY + 1;
	rect->MaxY = area->rect.MaxY - 1;
	rect->MinX = num ? area->rect.MinX + half + 2 : area->rect.MinX;
	rect->MaxX = num ? area->rect.MaxX : area->rect.MinX + half - 1;
}

// The button at x, y, -1 for none
static short bar_at(Lister *lister, WORD x, WORD y)
{
	struct Rectangle rect;
	short num;

	if (linux_trash_view_bar_height(lister) <= 0 || !point_in_element(&lister->trash_area, x, y))
		return -1;
	for (num = 0; num < BAR_BUTTONS; num++)
	{
		bar_button(lister, num, &rect);
		if (x >= rect.MinX && x <= rect.MaxX && y >= rect.MinY && y <= rect.MaxY)
			return num;
	}
	return -1;
}

void linux_trash_view_bar_show(Lister *lister)
{
	GUI_Element *area = &lister->trash_area;
	struct RastPort *rp = &area->rast;
	struct TextExtent extent;
	struct Rectangle rect;
	const char *text;
	short num, len;

	if (linux_trash_view_bar_height(lister) <= 0 || !lister_valid_window(lister))
		return;
	SetAPen(rp, LISTER_DRAW_INFO->dri_Pens[BACKGROUNDPEN]);
	RectFill(rp, area->rect.MinX, area->rect.MinY, area->rect.MaxX, area->rect.MaxY);
	SetDrMd(rp, JAM1);
	for (num = 0; num < BAR_BUTTONS; num++)
	{
		bar_button(lister, num, &rect);
		if (rect.MaxX - rect.MinX < 8)
			continue;

		// Pressed: sunk, filled with the colour of a selection
		do3dbox(rp, &rect, lister->trash_press == num + 1);
		if (lister->trash_press == num + 1)
		{
			SetAPen(rp, LISTER_DRAW_INFO->dri_Pens[FILLPEN]);
			RectFill(rp, rect.MinX + 1, rect.MinY + 1, rect.MaxX - 1, rect.MaxY - 1);
		}

		// The label in the middle, cut to the button
		text = linux_trash_view_bar_label(num);
		len = TextFit(rp, (STRPTR)text, strlen(text), &extent, 0, 1, rect.MaxX - rect.MinX - 7, rp->TxHeight);
		SetAPen(rp, LISTER_DRAW_INFO->dri_Pens[(lister->trash_press == num + 1) ? FILLTEXTPEN : TEXTPEN]);
		Move(rp,
			 rect.MinX + (rect.MaxX - rect.MinX + 1 - extent.te_Width) / 2,
			 rect.MinY + (rect.MaxY - rect.MinY + 1 - rp->TxHeight) / 2 + rp->TxBaseline);
		Text(rp, (STRPTR)text, len);
	}
	SetDrMd(rp, JAM2);
}

BOOL linux_trash_view_bar_click(Lister *lister, UWORD code, WORD x, WORD y, BOOL run)
{
	short num;

	// Pressed
	if (code == SELECTDOWN)
	{
		if ((num = bar_at(lister, x, y)) < 0)
			return FALSE;
		lister->trash_press = num + 1;
		linux_trash_view_bar_show(lister);
		return TRUE;
	}

	// Let go: the command when over the button pressed
	if (code != SELECTUP || !lister->trash_press)
		return FALSE;
	num = lister->trash_press - 1;
	lister->trash_press = 0;
	linux_trash_view_bar_show(lister);
	if (run && bar_at(lister, x, y) == num && bar_functions[num])
		function_launch_quick(FUNCTION_RUN_FUNCTION, bar_functions[num], lister_dual_active_side(lister));
	return TRUE;
}

const char *linux_trash_view_bar_label(short num)
{
	return GetString(&locale, num ? MSG_EMPTY_TRASH : MSG_LINUX_TRASH_RESTORE);
}

void linux_trash_view_bar_run(Lister *lister, short num)
{
	if (num >= 0 && num < BAR_BUTTONS && bar_functions[num])
		function_launch_quick(FUNCTION_RUN_FUNCTION, bar_functions[num], lister_dual_active_side(lister));
}

/****************************** The commands of the buttons ******************************/

// The Trash view of the source of handle, and its dual panel (1-based, 0:
// the lister); NULL when the source does not show the view
static Lister *view_source(FunctionHandle *handle, ULONG *side)
{
	PathNode *path = function_path_current(&handle->source_paths);

	if (!path || !path->lister || !(function_path_buffer(path)->more_flags & DWF_TRASH))
		return 0;
	*side = (path->flags & LISTNF_DUAL_SIDE) ? path->dual_side + 1 : 0;
	return path->lister;
}

// The selected items of the view of lister into list, on the memory of the
// function; FALSE when out of memory
static BOOL view_selected(FunctionHandle *handle, DirBuffer *buffer, struct MinList *list)
{
	DirEntry *entry;
	ViewItem *item;
	const char *host, *origin;
	BOOL ok = TRUE;

	buffer_lock(buffer, FALSE);
	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; ok && entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		if (!(entry->de_Flags & ENTF_SELECTED) || !(host = (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags)))
			continue;
		if (!(origin = (const char *)GetTagData(DE_Comment, 0, entry->de_Tags)))
			origin = "";
		if (!(item = AllocMemH(handle->memory,
							   sizeof(ViewItem) + strlen(host) + strlen(entry->de_Node.dn_Name) + strlen(origin) + 2)))
		{
			ok = FALSE;
			break;
		}
		strcpy(item->host, host);
		item->name = item->host + strlen(host) + 1;
		strcpy(item->name, entry->de_Node.dn_Name);
		item->origin = item->name + strlen(item->name) + 1;
		strcpy(item->origin, origin);
		AddTail((struct List *)list, (struct Node *)item);
	}
	buffer_unlock(buffer);
	return ok;
}

// The question when another file has the place of item: 1 Keep Both, 2
// Skip, 0 Cancel (also without memory for its text)
static short view_taken(FunctionHandle *handle, ViewItem *item)
{
	const char *format = GetString(&locale, MSG_LINUX_TRASH_TAKEN);
	char *text;
	short ret;

	if (!(text = AllocVec(strlen(format) + strlen(item->name) + strlen(item->origin) + 1, MEMF_ANY)))
		return 0;
	lsprintf(text, format, (IPTR)item->name, (IPTR)item->origin);
	ret = function_request(handle,
						   text,
						   0,
						   GetString(&locale, MSG_KEEP_BOTH),
						   GetString(&locale, MSG_SKIP),
						   GetString(&locale, MSG_CANCEL),
						   0);
	FreeVec(text);
	return ret;
}

// The trash item lies in, <trash>/files/<name>, into trash
// (DOPUS_PATH_SIZE), and its name there; NULL for another path
static const char *view_item_trash(const ViewItem *item, char *trash)
{
	const char *name = strrchr(item->host, '/');
	size_t dir = name ? (size_t)(name - item->host) : 0;

	if (dir < 6 || strncmp(name - 6, "/files", 6) || dir - 6 >= DOPUS_PATH_SIZE)
		return 0;
	memcpy(trash, item->host, dir - 6);
	trash[dir - 6] = 0;
	return name + 1;
}

// One item back where it was deleted from (trash: DOPUS_PATH_SIZE for the
// trash it lies in); 1 done or skipped, -1 to stop
static short view_restore(FunctionHandle *handle, ViewItem *item, char *trash)
{
	const char *name = view_item_trash(item, trash);
	int flags = 0, err, fault;
	short ret;

	if (!name)
		return 1;
	for (;;)
	{
		// Back, or gone already (the view shows it no more)
		err = trashhost_restore(trash, name, flags, 0, 0);
		if ((fault = trashhost_fault(err)) == TRASH_FAULT_NONE || fault == TRASH_FAULT_NOT_FOUND)
			return 1;

		// Another file has its place: both kept (a numbered name), skipped
		// or no more
		if (fault == TRASH_FAULT_EXISTS && !flags)
		{
			if ((ret = view_taken(handle, item)) == 1)
			{
				flags = TRASH_RESTORE_NUMBER;
				continue;
			}
			return ret == 2 ? 1 : -1;
		}

		// Try again, skip or stop
		if ((ret = function_error(handle, item->name, MSG_LINUX_TRASH_RESTORING, linux_host_error(err))) != 1)
			return ret == -1 ? -1 : 1;
	}
}

// One item deleted for good (trash as for view_restore()); 1 done or
// skipped, -1 to stop
static short view_delete(FunctionHandle *handle, ViewItem *item, char *trash)
{
	const char *name = view_item_trash(item, trash);
	int err;
	short ret;

	// Gone, or gone already
	while (name && (err = trashhost_remove(trash, name)))
		if ((ret = function_error(handle, item->name, MSG_DELETING, linux_host_error(err))) != 1)
			return ret == -1 ? -1 : 1;
	return 1;
}

// act() for each selected item of the Trash view of the source of handle,
// until it stops or the function is aborted, then the view again; with
// question (a string with the number of the items) when it gives Delete.
// -1 when the source shows no Trash view, 0 out of memory, else 1
static int view_items(FunctionHandle *handle, short (*act)(FunctionHandle *, ViewItem *, char *), int question)
{
	struct MinList items;
	ViewItem *item;
	Lister *lister;
	ULONG side = 0;
	long count = 0;
	char *trash;

	if (!(lister = view_source(handle, &side)))
		return -1;
	NewList((struct List *)&items);
	if (!(trash = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)) ||
		!view_selected(handle, function_path_buffer(function_path_current(&handle->source_paths)), &items))
	{
		FreeVec(trash);
		function_error_text(handle, ERROR_NO_FREE_STORE);
		return 0;
	}
	for (item = (ViewItem *)items.mlh_Head; item->node.mln_Succ; item = (ViewItem *)item->node.mln_Succ)
		count++;
	if (count && question)
	{
		lsprintf(trash, GetString(&locale, question), count);
		if (!function_request(handle, trash, 0, GetString(&locale, MSG_DELETE), GetString(&locale, MSG_CANCEL), 0))
			count = 0;
	}
	for (item = (ViewItem *)items.mlh_Head; count && item->node.mln_Succ; item = (ViewItem *)item->node.mln_Succ)
		if (act(handle, item, trash) < 0 || function_check_abort(handle))
			break;
	FreeVec(trash);

	// The threads look again (the sizes, the Trash of the desktop); the
	// view without the items that went
	if (count)
	{
		trashhost_watch_kick();
		linux_trash_view_read(handle, lister, side);
	}
	return 1;
}

DOPUS_FUNC(function_trashrestore)
{
	(void)command;
	(void)args;
	(void)instruction;
	return view_items(handle, view_restore, 0) != 0;
}

// Delete: in the Trash view its selected items for good, after a question,
// else, and for files it names, as anywhere else (function_delete())
DOPUS_FUNC(function_delete_view)
{
	int view = function_names_files(instruction) ? -1 : view_items(handle, view_delete, MSG_LINUX_TRASH_DELETE);

	return view >= 0 ? view : function_delete(command, handle, args, instruction);
}

// fn() for each trash the view shows
static void view_each_trash(TrashUsed *used, char *trash, void (*fn)(const char *))
{
	int count, num, kind;

	for (kind = TRASH_LOCAL; kind <= TRASH_REMOTE; kind <<= 1)
		for (num = 0, count = view_used(kind, used); num < count; num++)
		{
			view_trash_dir(used + num, trash);
			fn(trash);
		}
}

static void view_empty_trash(const char *trash)
{
	trashhost_empty(trash);
}

DOPUS_FUNC(function_trashempty)
{
	TrashUsed *used;
	Lister *lister;
	ULONG side = 0;
	char *trash;

	(void)command;
	(void)args;
	(void)instruction;
	if (!function_request(handle,
						  GetString(&locale, MSG_LINUX_EMPTY_TRASH),
						  0,
						  GetString(&locale, MSG_EMPTY_TRASH),
						  GetString(&locale, MSG_CANCEL),
						  0))
		return 1;
	if (!(used = AllocVec(sizeof(TrashUsed) * VIEW_TRASHES + DOPUS_PATH_SIZE, MEMF_ANY)))
	{
		function_error_text(handle, ERROR_NO_FREE_STORE);
		return 0;
	}
	trash = (char *)(used + VIEW_TRASHES);

	// Each trash the view shows, here: the view then shows them empty
	trashhost_empty_begin();
	linux_trash_emptying();
	view_each_trash(used, trash, trashhost_empty_count);
	view_each_trash(used, trash, view_empty_trash);
	trashhost_empty_end();
	FreeVec(used);
	trashhost_watch_kick();
	if ((lister = view_source(handle, &side)))
		linux_trash_view_read(handle, lister, side);
	return 1;
}

/****************************** Changes of the trashes ******************************/

// What the user has in the view of buffer into keep, on the memory of the
// function; FALSE when out of memory
static BOOL view_keep(FunctionHandle *handle, DirBuffer *buffer, ViewKeep *keep)
{
	DirEntry *entry;
	const char *host;

	NewList((struct List *)&keep->items);
	keep->top = 0;
	if (!view_selected(handle, buffer, &keep->items))
		return FALSE;
	buffer_lock(buffer, FALSE);
	keep->offset = buffer->buf_VertOffset;
	if ((entry = lister_entry_at_line(buffer, buffer->buf_VertOffset, 0, 0)) &&
		(host = (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags)) &&
		(keep->top = AllocMemH(handle->memory, strlen(host) + 1)))
		strcpy(keep->top, host);
	buffer_unlock(buffer);
	return TRUE;
}

// TrashView: the Trash view of the source read again for a change of the
// trashes (linux_trash_view_reread()), with what the user had in it
DOPUS_FUNC(function_trashview)
{
	DirBuffer *buffer;
	ViewKeep keep;
	Lister *lister;
	ULONG side = 0;

	(void)command;
	(void)args;
	(void)instruction;
	if (!(lister = view_source(handle, &side)))
		return 1;
	buffer = function_path_buffer(function_path_current(&handle->source_paths));
	view_read(handle, lister, side, view_keep(handle, buffer, &keep) ? &keep : 0);
	return 1;
}

void linux_trash_view_poll(void)
{
	static unsigned seen;
	unsigned changes = trashhost_watch_changes();

	if (changes != seen)
	{
		seen = changes;
		IPC_ListCommand(&GUI->lister_list, LISTER_TRASH_CHANGED, 0, 0, FALSE);
	}
}

BOOL linux_trash_view_reread(Lister *lister)
{
	BOOL read = FALSE;

	// The panel that shows the view, loaded for the launch
	if (view_function && lister->special_buffer && (lister->special_buffer->more_flags & DWF_TRASH) &&
		lister_dual_view_buffer(lister, lister->special_buffer))
		read = function_launch_quick(FUNCTION_RUN_FUNCTION, view_function, lister);
	lister_dual_active_side(lister);
	return read;
}

/****************************** The mode of the view ******************************/

void linux_trash_view_mode_open(Lister *lister)
{
	if (DOPUS_ATOMIC_LOAD(environment->env->env_lister_flags) & ENVLF_LINUX_TRASH_ICONS)
		DOPUS_ATOMIC_OR(lister->flags, LISTERF_VIEW_ICONS);
	else
		DOPUS_ATOMIC_AND(lister->flags, ~(LISTERF_VIEW_ICONS | LISTERF_ICON_ACTION));
}

void linux_trash_view_mode_chosen(Lister *lister)
{
	if (!lister->cur_buffer || !(lister->cur_buffer->more_flags & DWF_TRASH))
		return;
	if (lister->flags & LISTERF_VIEW_ICONS)
		DOPUS_ATOMIC_OR(environment->env->env_lister_flags, ENVLF_LINUX_TRASH_ICONS);
	else
		DOPUS_ATOMIC_AND(environment->env->env_lister_flags, (UBYTE)~ENVLF_LINUX_TRASH_ICONS);
}

BOOL linux_trash_view_icon(BackdropInfo *info, DirEntry *entry)
{
	const char *host = (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags);
	BackdropObject *object;
	struct List *search;
	char *dir, *name;

	if (entry->de_Node.dn_Type == ENTRY_DEVICE || !host || !(dir = AllocVec(DOPUS_PATH_SIZE * 2, MEMF_ANY)))
		return FALSE;

	// The directory of files/ as DOpus names it, and the name there
	name = dir + DOPUS_PATH_SIZE;
	if (!linux_root_path(dir, DOPUS_PATH_SIZE, host))
	{
		FreeVec(dir);
		return FALSE;
	}
	stccpy(name, FilePart(dir), DOPUS_PATH_SIZE);
	*PathPart(dir) = 0;

	// Shown already?
	lock_listlock(&info->objects, 0);
	for (search = &info->objects.list; (object = (BackdropObject *)FindName(search, name));
		 search = (struct List *)object)
		if (object->path && !strcmp(object->path, dir))
		{
			object->flags |= BDOF_OK;
			break;
		}
	unlock_listlock(&info->objects);

	// The icon of the item where it lies, labelled with the name it had
	if (!object)
	{
		lock_listlock(&info->objects, 1);
		if ((object = backdrop_leftout_new(info, name, dir, BLNF_CUSTOM_LABEL)))
		{
			stccpy(object->device_name, entry->de_Node.dn_Name, GUI->def_filename_length);
			object->date = entry->de_Date;
			object->size = entry->de_Size;
			object->flags |= BDOF_OK;
			backdrop_get_icon(info, object, GETICON_CD | GETICON_SAVE_POS);
		}
		unlock_listlock(&info->objects);
		object = 0;
	}
	FreeVec(dir);
	return object != 0;
}
