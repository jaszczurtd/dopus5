/*

Directory Opus 5
AxRT (Linux) port: dropping files on windows of Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_XDND_H
#define DOPUS_LINUX_XDND_H

#ifdef DOPUS_AXRT
	#define DOPUS_PASTE_COMMAND "PasteClipboard"

// Drops the dragged entries of a lister (entry, or all selected ones when
// multi) on the window of a Linux program at screen position x,y; on success
// they are deselected. FALSE when no program took them.
BOOL linux_drop_entries(DirBuffer *buffer, DirEntry *entry, BOOL multi, short x, short y);

// The same for the selected icons of a desktop or an icon lister
BOOL linux_drop_icons(BackdropInfo *info, short x, short y);

/* NULL lister selects the Linux Opus desktop folder. */
char *linux_paste_destination(Lister *lister);
void linux_paste_clipboard(Lister *lister);
#endif

#endif
