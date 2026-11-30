/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_DIALOG_HOST_H
#define LINUX_DIALOG_HOST_H

/* Host side of linux_dialog.c: starts the dialog helper (dopus-dialog, a
   Linux program with GTK 3) with the request on its standard input and
   reads its answer from its standard output. */

typedef struct DialogHost DialogHost;

/* What dialoghost_poll() saw */
#define DIALOGHOST_NONE 0	 /* nothing within the time */
#define DIALOGHOST_SHOWN 1	 /* the dialog is on the screen */
#define DIALOGHOST_BUTTON 2	 /* a button: *value is its position (0 = left) */
#define DIALOGHOST_CODE 3	 /* a key or the close button: *value is the code */
#define DIALOGHOST_PATH 5	 /* one selected path */
#define DIALOGHOST_MATCH 6	 /* match one file name */
#define DIALOGHOST_PATTERN 7 /* change the editable pattern */
#define DIALOGHOST_GONE 4	 /* the helper ended without an answer */

/* Is program (a host path) a file DOpus may run? */
int dialoghost_usable(const char *program);

/* Starts program for one dialog. title, message and labels (count buttons,
   left to right) are in the code page of DOpus's fonts (latin2: ISO-8859-2,
   else ISO-8859-1) or in UTF-8; the helper takes valid UTF-8 as it is.
   okay: position of the button Return chooses, or -1. parent: address of
   the Intuition window the dialog belongs to (0: none); the helper finds
   its X window by the _AXRT_WINDOW property AxRT puts on it. modal: the
   parent is blocked (an Intuition requester in it), the window manager is
   told so. Returns 0 when the helper could not start. */
DialogHost *dialoghost_start(const char *program,
							 const char *title,
							 const char *message,
							 const char *const labels[],
							 int count,
							 int okay,
							 unsigned long parent,
							 int modal,
							 int latin2);

enum DialogChooserMode { DIALOG_CHOOSER_OPEN = 1, DIALOG_CHOOSER_SAVE, DIALOG_CHOOSER_FOLDER };

struct DialogChooser
{
	const char *title, *okay, *cancel, *folder, *initial, *pattern;
	unsigned long parent;
	unsigned int path_capacity;
	int latin2, mode, multiple, reject_icons, editable, filter;
};

DialogHost *dialoghost_choose(const char *program, const struct DialogChooser *choice);
int dialoghost_read(DialogHost *d, int timeout_ms, int *value, char *path, unsigned long capacity);
void dialoghost_filter_reply(DialogHost *d, int success);

/* Waits up to timeout_ms for news from the helper; returns DIALOGHOST_* */
int dialoghost_poll(DialogHost *d, int timeout_ms, int *value);

/* Brings the dialog to the front and activates it */
void dialoghost_activate(DialogHost *d);

/* Closes the dialog and ends the helper; frees d (0 is allowed) */
void dialoghost_stop(DialogHost *d);

#endif
