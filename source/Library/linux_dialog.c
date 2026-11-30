/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * With the window frames of the Linux desktop on, a simple requester with
 * buttons only (SimpleRequest(), AsyncRequest() and everything else that goes
 * through L_DoSimpleRequest()) shows as a dialog of the desktop: the helper
 * dopus-dialog (linux_dialog_helper.c, GTK 3) draws it over the parent
 * window. The caller waits here as it waits for the requester of Intuition,
 * so whatever it blocked (a busy lister, a window with SetWindowBusy()) stays
 * blocked; the dialog only tells the window manager so. The result and the
 * ways out are those of the requester of Intuition: the buttons from the
 * left give their return values, y gives 1, n, Escape and the close button
 * 0; IPC_ABORT and IPC_QUIT -1, the quit signal 0, the signal of SRF_SIGNAL
 * -5; IPC_HIDE closes the dialog and IPC_SHOW opens it again. The helper
 * ends on every way out. Without the helper, or when the dialog does not
 * come up, the requester of Intuition shows instead.
 */

#include "dopuslib.h"
#include "linux_dialog.h"
#include "linux_dialog_host.h"
#include <dopus/linux_frames.h>

#define DIALOG_PROGRAM "DOpus5:dopus-dialog"
#define DIALOG_POLL_MS 50
// Time the helper gets to put the dialog on the screen
#define DIALOG_SHOW_LIMIT_MS 5000
#define DIALOG_MAX_BUTTONS 16

static BOOL env_on(const char *name)
{
	char var[4];

	return GetVar((STRPTR)name, var, sizeof(var), GVF_GLOBAL_ONLY) > 0 && var[0] == '1';
}

// Host path of the helper (the Linux root is ROOT:); without DOpus5: (a
// program that opened the library on its own) none, and no requester asking
// for the volume
static BOOL dialog_program(char *path, int size)
{
	struct Process *proc = (struct Process *)FindTask(0);
	APTR window = proc->pr_WindowPtr;
	char name[512];
	BPTR lock;
	BOOL ok = FALSE;

	proc->pr_WindowPtr = (APTR)-1;
	lock = Lock(DIALOG_PROGRAM, ACCESS_READ);
	proc->pr_WindowPtr = window;
	if (!lock)
		return FALSE;
	if (NameFromLock(lock, name, sizeof(name)) && !strnicmp(name, "ROOT:", 5) && strlen(name + 5) + 2 <= size)
	{
		path[0] = '/';
		strcpy(path + 1, name + 5);
		ok = TRUE;
	}
	UnLock(lock);
	return ok;
}

// Buttons only: no text field, check box or file button
static BOOL dialog_suits(struct DOpusSimpleRequest *simple)
{
	return simple->gadgets && simple->gadgets[0] && simple->return_values && !simple->string_buffer &&
		   !simple->check_text && !(simple->flags & (SRF_CHECKMARK | SRF_FILEREQ));
}

BOOL linux_dialog_request(struct Window *parent, struct DOpusSimpleRequest *simple, short *answer)
{
	char program[512];
	const char *labels[DIALOG_MAX_BUTTONS];
	struct Window *window;
	DialogHost *dialog;
	IPCData *ipc = 0;
	ULONG waitbits, portbit = 0;
	short count, okay = -1, signal = -1;
	BOOL shown = FALSE, done = FALSE, fallback = FALSE;
	int waited = 0, modal, latin2;

	if (!linux_frames_on() || !dialog_suits(simple) || !dialog_program(program, sizeof(program)))
		return FALSE;

	for (count = 0; count < DIALOG_MAX_BUTTONS && simple->gadgets[count]; count++)
	{
		labels[count] = simple->gadgets[count];
		if (okay < 0 && simple->return_values[count] == 1)
			okay = count;
	}

	// The parent window, unless the parent is a screen; the window manager
	// hears that the dialog is modal when the caller blocked the window
	// (an Intuition requester in it, as SetWindowBusy() puts there)
	window = (parent && !(simple->flags & SRF_SCREEN_PARENT)) ? parent : 0;
	modal = window && DOPUS_ATOMIC_LOAD(window->FirstRequest);
	latin2 = env_on("dopus/LinuxFonts");

	// Waits for what the requester of Intuition waits for
	if (simple->flags & SRF_IPC && simple->ipc)
	{
		ipc = simple->ipc;
		portbit = 1 << ipc->command_port->mp_SigBit;
		waitbits = portbit;
	}
	else if (simple->flags & SRF_SIGNAL)
	{
		signal = (short)(IPTR)simple->ipc;
		waitbits = 1 << signal;
	}
	else
	{
		waitbits = IPCSIG_QUIT;
		SetSignal(0, IPCSIG_QUIT);
	}

	if (!(dialog = dialoghost_start(program,
									simple->title,
									simple->message,
									labels,
									count,
									okay,
									(unsigned long)(IPTR)window,
									modal,
									latin2)))
		return FALSE;

	while (!done && !fallback)
	{
		ULONG got;

		// News from the helper (waits a little for it)
		if (dialog)
		{
			int value = 0;

			switch (dialoghost_poll(dialog, DIALOG_POLL_MS, &value))
			{
			case DIALOGHOST_SHOWN:
				shown = TRUE;
				break;

			case DIALOGHOST_BUTTON:
				if (value >= 0 && value < count)
				{
					*answer = simple->return_values[value];
					done = TRUE;
				}
				break;

			case DIALOGHOST_CODE:
				*answer = value;
				done = TRUE;
				break;

			case DIALOGHOST_GONE:
				fallback = TRUE;
				break;

			default:
				if (!shown && (waited += DIALOG_POLL_MS) >= DIALOG_SHOW_LIMIT_MS)
					fallback = TRUE;
				break;
			}
			if (done || fallback)
				break;
		}

		// Hidden (IPC_HIDE): only the messages and signals below
		else
			Delay(2);

		// IPC messages
		if (ipc)
		{
			IPCMessage *imsg;

			SetSignal(0, portbit);
			while ((imsg = (IPCMessage *)GetMsg(ipc->command_port)))
			{
				if (imsg->command == IPC_HIDE)
				{
					dialoghost_stop(dialog);
					dialog = 0;
				}
				else if (imsg->command == IPC_SHOW)
				{
					// The parent window went with the screen: no parent now
					if (!dialog && !done)
					{
						shown = FALSE;
						waited = 0;
						if (!(dialog = dialoghost_start(
								  program, simple->title, simple->message, labels, count, okay, 0, 0, latin2)))
						{
							*answer = 0;
							done = TRUE;
						}
					}
				}
				else if (imsg->command == IPC_ACTIVATE)
					dialoghost_activate(dialog);
				else if (imsg->command == IPC_QUIT || imsg->command == IPC_ABORT)
				{
					*answer = -1;
					done = TRUE;
				}
				L_IPC_Reply(imsg);
			}
			if (done)
				break;
		}

		// The quit signal, the signal of SRF_SIGNAL
		if ((got = SetSignal(0, 0) & waitbits & ~portbit))
		{
			SetSignal(0, got);
			if (got & IPCSIG_QUIT)
				*answer = 0;
			else
				*answer = -5;
			done = TRUE;
		}
	}

	dialoghost_stop(dialog);
	return done;
}
