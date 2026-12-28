/*

Directory Opus 5
AxRT (Linux) port: the Trash view of a lister

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_TRASH_VIEW_H
#define DOPUS_LINUX_TRASH_VIEW_H

#ifdef DOPUS_AXRT

	// A row of the Trash view that heads a section (a trash), not an item
	#define TRASH_VIEW_SECTION(buffer, entry) \
		(((buffer)->more_flags & DWF_TRASH) && (entry)->de_Node.dn_Type == ENTRY_DEVICE)

// name (a DOpus path) is the files/ of a trash of the user: a lister that
// reads it shows the Trash view instead. Called from the FUNCTION PROCESS
// (it looks the path up on the disk)
BOOL linux_trash_view_path(const char *name);

// The Trash view in panel side of lister (1-based, 0: the lister): the
// special buffer with the items of every trash of the user, a section for
// each trash that holds items (the home directory, the disks, the network
// shares), sorted within each section. Called from the FUNCTION PROCESS
void linux_trash_view_read(FunctionHandle *handle, Lister *lister, ULONG side);

// Sorts the items of each section of the Trash view buffer (locked) by its
// list format; the sections keep their order
void linux_trash_view_sort(DirBuffer *buffer);

// A double-click on entry of the Trash view of lister: a directory opens
// where it is in its trash, a file gets the action of its filetype there;
// nothing for the row of a section. Called from the LISTER PROCESS
void linux_trash_view_open(Lister *lister, DirEntry *entry, UWORD qual);

// The buttons of the Trash view, Restore Selected Items and Empty Trash, in
// a row under the field titles while the lister shows buffer, the view, as
// a list of names. linux_trash_view_bar_place() lays the row out in area
// at top (left, width; no row: an empty area) and gives the top of the list
// under it. linux_trash_view_bar_height() gives the height of the row of the
// lister, 0 while it has none (also in icon mode, which keeps the area of
// the list of names). linux_trash_view_bar_stale() is TRUE when the lister
// in name mode needs another layout: its buffer has the row and its area
// none, or the other way round. linux_trash_view_bar_show() draws the row
// of the lister (its panel in view). linux_trash_view_bar_click() takes a
// button event of the lister, SELECTDOWN to press a button, SELECTUP to let
// go, with run the command of the button when let go over it; FALSE when
// the event is not for the row. Called from the LISTER PROCESS
short linux_trash_view_bar_place(Lister *lister,
								 GUI_Element *area,
								 DirBuffer *buffer,
								 short left,
								 short top,
								 short width);
short linux_trash_view_bar_height(Lister *lister);
BOOL linux_trash_view_bar_stale(Lister *lister);
void linux_trash_view_bar_show(Lister *lister);
BOOL linux_trash_view_bar_click(Lister *lister, UWORD code, WORD x, WORD y, BOOL run);

	// The buttons of that row for a lister that shows them some other way (the
	// lister of GTK widgets): the text of button num and its command
	#define LINUX_TRASH_BAR_BUTTONS 2
const char *linux_trash_view_bar_label(short num);
void linux_trash_view_bar_run(Lister *lister, short num);

// The commands of the buttons and of the read of the view, made once at the
// start (main.c)
void linux_trash_view_init(void);

// The trashes changed since the last call (trashhost_watch_changes(): a
// Delete into the Trash, Empty Trash of the desktop, items gone for their
// age): each lister hears it (LISTER_TRASH_CHANGED). Called from the task of
// the session every 2 s
void linux_trash_view_poll(void);

// For that change: a lister that shows the Trash view in a panel reads it
// again there (the private command TrashView), with the items selected and
// the item at the top row as they were; FALSE when it shows none or the
// read did not start. Called from the LISTER PROCESS when no read of its
// own runs; a function that holds the lister keeps it until it ends
BOOL linux_trash_view_reread(Lister *lister);

// The lister active last, kept when a button bank or a menu takes the
// activation (GUI->current_lister goes then): Delete from a bank still
// finds the Trash view the user worked in (function_special_source()).
// linux_trash_view_lister_active() when a lister becomes active (its
// process), linux_trash_view_lister_gone() when it closes, before it is
// freed; linux_trash_view_last_lister() under the lock of the lister list,
// NULL when that lister is iconified or shrunk to its title bar
void linux_trash_view_lister_active(Lister *lister);
void linux_trash_view_lister_gone(Lister *lister);
Lister *linux_trash_view_last_lister(void);

// The mode of the Trash view: a list of names unless the user chose icons
// in a Trash view (ENVLF_LINUX_TRASH_ICONS of the Environment, saved with
// it). linux_trash_view_mode_open() gives a new lister of the Trash of the
// desktop that mode before it opens; linux_trash_view_mode_chosen() keeps
// the mode of lister after View As in its Trash view. Called from the
// LISTER PROCESS and the task of the desktop
void linux_trash_view_mode_open(Lister *lister);
void linux_trash_view_mode_chosen(Lister *lister);

// The icon of entry of the Trash view in icon mode (info of its lister,
// the list of the icons unlocked): the icon of the item where it lies in
// its trash, named as it was. Marks an icon there already as ok and gives
// TRUE for it; FALSE for a new one or none. Called from the FUNCTION PROCESS
BOOL linux_trash_view_icon(BackdropInfo *info, DirEntry *entry);
#endif

#endif
