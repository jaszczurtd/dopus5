/*
Directory Opus 5
AxRT (Linux) port: colours of files and folders
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef DOPUS_LINUX_FILE_COLOURS_H
#define DOPUS_LINUX_FILE_COLOURS_H

#ifdef DOPUS_AXRT
// The colours the user gives to files and folders (Set Colour in the pop-up
// menu of an entry), kept by host path in DOpus5:System/file-colours. A
// colour follows a rename or a move by DOpus and goes with a delete by
// DOpus; a whole read of a directory forgets the names that are gone.

// At startup: the table from the file; at the end
void file_colours_init(void);
void file_colours_cleanup(void);

// read_dir(): the host directory of the buffer being read, from the
// buffer's memory (0 for one without), and after a whole read the colours
// of the names that are not in the list of entries forgotten
char *file_colours_buffer_dir(DirBuffer *buffer);
void file_colours_prune(const char *host_dir, struct MinList *entries);

// The colour of an entry the lister draws, 0xRRGGBB, -1 for none (also for
// a selected entry: the selection shows); the buffer is locked
long file_colours_entry(DirBuffer *buffer, DirEntry *entry);

// Delete, Rename and Move: name (DOpus) was deleted, or renamed to (also to
// another device, as a copy and a delete)
void file_colours_deleted(const char *name);
void file_colours_moved(const char *from, const char *to);
// The rename of a name in a lister (host directory of its buffer)
void file_colours_renamed(const char *host_dir, const char *from, const char *to);

// The pop-up menu of an entry of a lister in name mode: whether Set Colour
// applies (the lister shows a host directory), and whether Clear Colour has
// something to clear (the entry, or the selected entries when it is one)
void file_colours_menu_state(Lister *lister, const char *name, BOOL *can_set, BOOL *can_clear);
// Set Colour or Clear Colour from that menu, on the selected entries when
// the entry is one, else on the entry alone
void file_colours_menu_run(Lister *lister, DirEntry *entry, BOOL clear);
#endif

#endif
