/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_DIALOG_H
#define LINUX_DIALOG_H

#include <stddef.h>

struct Window;
struct DOpusSimpleRequest;

// PW_Flags option to center a desktop progress window on the screen.
#define PWF_CENTER_SCREEN (1 << 12)
// PW_Flags option for a Pause button beside Abort in a desktop progress
// window; only for an owner that reads PW_Paused and waits while it is set.
#define PWF_PAUSE (1 << 13)

/* With desktop frames enabled, the dialog helper shows supported simple
   requesters. TRUE returns the requester's result in *answer. */
BOOL linux_dialog_request(struct Window *parent, struct DOpusSimpleRequest *simple, short *answer);
BOOL linux_dialog_program(char *path, int size);

#define LINUX_DIALOG_INTERRUPTED (-2)

struct _IPC;
struct DialogForm;
// Result of the poll callback of linux_dialog_form_loop() while the dialog goes on
#define LINUX_DIALOG_CONTINUE (-1000)

// A native form (a message dialog without fields): a button index, -1 when
// it cannot start, or what poll returned to end it early. Pass NULL for
// values and capacities when only the button matters.
struct DialogHost;
int linux_dialog_form_loop(struct DialogForm *form,
						   char *const values[],
						   const size_t capacities[],
						   int (*poll)(struct DialogHost *dialog, void *data),
						   void *data);
int linux_dialog_ipc_form(struct _IPC *ipc, struct DialogForm *form, char *const values[], const size_t capacities[]);

/* The same form read in steps, for a process that waits for more than its
   dialog: linux_dialog_form_start() shows it (NULL when it cannot), and
   each linux_dialog_form_read() takes what the helper sent, waiting at most
   timeout_ms for the first news. It returns a button index (the answers are
   in values then), LINUX_DIALOG_CONTINUE while the form is up, or -1 when
   it ended without a button or was not shown within
   LINUX_DIALOG_SHOW_POLLS reads that found nothing. The caller stops the
   dialog (dialoghost_stop()). */
#define LINUX_DIALOG_SHOW_POLLS 100
struct DialogFormRead
{
	int fields, buttons, next, idle;
	BOOL shown;
};
struct DialogHost *linux_dialog_form_start(struct DialogForm *form, struct DialogFormRead *state);
int linux_dialog_form_read(struct DialogHost *dialog,
						   struct DialogFormRead *state,
						   char *const values[],
						   const size_t capacities[],
						   int timeout_ms);

#endif
