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

#endif
