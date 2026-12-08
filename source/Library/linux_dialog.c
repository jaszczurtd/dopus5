/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Supported requesters from L_DoSimpleRequest() show as dialogs of the
 * desktop, with or without the window frames of the Linux desktop. The helper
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
#include "linux_filechooser_protocol.h"

#define DIALOG_POLL_MS 50
// Time the helper gets to put the dialog on the screen
#define DIALOG_SHOW_LIMIT_MS 5000
#define DIALOG_MAX_BUTTONS 16

static BOOL env_on(const char *name)
{
	char var[4];

	return GetVar((STRPTR)name, var, sizeof(var), GVF_GLOBAL_ONLY) > 0 && var[0] == '1';
}

static BOOL dialog_suits(struct DOpusSimpleRequest *simple)
{
	// A requester placed at the pointer shows as a dialog over its parent
	// window, as the button-only requesters always did
	return simple->gadgets && simple->gadgets[0] && simple->return_values &&
		   (!simple->string_buffer || (simple->string_len > 0 && simple->string_len <= CHOOSER_PATH_BYTES)) &&
		   (!(simple->flags & SRF_BUFFER2) ||
			(simple->string_buffer && simple->string_buffer_2 && simple->string_len_2 > 0 &&
			 simple->string_len_2 <= CHOOSER_PATH_BYTES)) &&
		   (!(simple->flags & SRF_CHECKMARK) || (simple->check_text && simple->check_ptr));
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
	short cancel = -1;
	BOOL shown = FALSE, done = FALSE, fallback = FALSE;
	int waited = 0, modal, latin2;
	struct DialogField fields[3];
	int field_count = 0, received = 0, text_count = 0;
	int check_index = -1;
	char *incoming = NULL, *destinations[2], *responses[2];
	const char **history = NULL;
	int checked = 0;

	if (!dialog_suits(simple) || !linux_dialog_program(program, sizeof(program)))
		return FALSE;

	for (count = 0; count < DIALOG_MAX_BUTTONS && simple->gadgets[count]; count++)
	{
		labels[count] = simple->gadgets[count];
		if (okay < 0 && simple->return_values[count] == 1)
			okay = count;
		if (cancel < 0 && simple->return_values[count] == 0)
			cancel = count;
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

	if (simple->string_buffer)
	{
		BOOL two_texts = (simple->flags & SRF_BUFFER2) != 0;
		int total = simple->string_len + (two_texts ? simple->string_len_2 : 0);
		unsigned int options = 0;
		if (!(incoming = AllocVec(total, MEMF_ANY)))
			return FALSE;
		if (simple->flags & SRF_SECURE)
			options |= DIALOG_TEXT_PASSWORD;
		if (simple->flags & SRF_PATH_FILTER)
			options |= DIALOG_TEXT_BASENAME;
		if (simple->flags & SRF_LONGINT)
			options |= DIALOG_TEXT_INTEGER;
		if (simple->flags & SRF_CENTJUST)
			options |= DIALOG_TEXT_CENTER;
		else if (simple->flags & SRF_RIGHTJUST)
			options |= DIALOG_TEXT_RIGHT;
		if (two_texts)
		{
			destinations[text_count] = simple->string_buffer_2;
			responses[text_count++] = incoming;
			fields[field_count++] = (struct DialogField){.page = "",
														 .label = "_Current name",
														 .text = simple->string_buffer_2,
														 .kind = DIALOG_FIELD_TEXT,
														 .maximum = simple->string_len_2 - 1,
														 .text_options = options};
		}
		destinations[text_count] = simple->string_buffer;
		responses[text_count++] = incoming + (two_texts ? simple->string_len_2 : 0);
		fields[field_count++] = (struct DialogField){
			.page = "",
			.label = two_texts ? "_New name" : "",
			.text = simple->string_buffer,
			.kind = (simple->flags & SRF_FILEREQ) && simple->filereq ? DIALOG_FIELD_FILE : DIALOG_FIELD_TEXT,
			.maximum = simple->string_len - 1,
			.text_options = options};
		if ((simple->flags & SRF_HISTORY) && simple->history)
		{
			Att_List *list = simple->history;
			struct DialogField *field = &fields[field_count - 1];
			long count = L_Att_NodeCount(list);
			if (count > 0 && (history = AllocVec(count * sizeof(*history), MEMF_ANY)))
			{
				field->text_options |= DIALOG_TEXT_HISTORY;
				field->number = -1;
				field->choices = history;
				for (Att_Node *node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ && field->choice_count < count;
					 node = (Att_Node *)node->node.ln_Succ)
				{
					if (node == list->current)
						field->number = field->choice_count;
					history[field->choice_count++] = node->node.ln_Name;
				}
			}
		}
	}
	if (simple->flags & SRF_CHECKMARK)
	{
		check_index = field_count;
		fields[field_count++] = (struct DialogField){.page = "",
													 .label = simple->check_text,
													 .kind = DIALOG_FIELD_CHECK,
													 .maximum = 1,
													 .number = *simple->check_ptr};
	}
	struct DialogForm form = {.title = simple->title,
							  .message = simple->message,
							  .buttons = labels,
							  .fields = fields,
							  .parent = (unsigned long)(IPTR)window,
							  .modal = modal,
							  .latin2 = latin2,
							  .button_count = count,
							  .field_count = field_count,
							  .default_button = okay,
							  .cancel_button = cancel,
							  .focus_field = text_count == 2 ? 1 : 0};
	dialog = field_count
				 ? dialoghost_form(program, &form)
				 : dialoghost_start(program, form.title, form.message, labels, count, okay, form.parent, modal, latin2);
	if (!dialog)
	{
		FreeVec(history);
		FreeVec(incoming);
		return FALSE;
	}

	while (!done && !fallback)
	{
		ULONG got;

		// News from the helper (waits a little for it)
		if (dialog)
		{
			int value = 0;
			char check_value[2];
			char *field_value = received < text_count ? responses[received] : check_value;
			unsigned long capacity = received < text_count ? fields[received].maximum + 1 : sizeof(check_value);

			switch (dialoghost_read(dialog, DIALOG_POLL_MS, &value, field_value, capacity))
			{
			case DIALOGHOST_SHOWN:
				shown = TRUE;
				break;
			case DIALOGHOST_FIELD:
				if (value != received || received == field_count)
					fallback = TRUE;
				else
				{
					if (received == check_index)
						checked = check_value[0] == '1';
					++received;
				}
				break;

			case DIALOGHOST_BUTTON:
				if (value >= 0 && value < count && received == field_count)
				{
					for (int i = 0; i < text_count; ++i)
						strcpy(destinations[i], responses[i]);
					if (check_index >= 0)
						*simple->check_ptr = checked;
					*answer = simple->return_values[value];
					done = TRUE;
				}
				break;

			case DIALOGHOST_CODE:
				*answer = value;
				done = TRUE;
				break;

			case DIALOGHOST_GONE:
				if (shown)
				{
					*answer = 0;
					done = TRUE;
				}
				else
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
					received = 0;
				}
				else if (imsg->command == IPC_SHOW)
				{
					// The parent window went with the screen: no parent now
					if (!dialog && !done)
					{
						shown = FALSE;
						waited = 0;
						form.parent = 0;
						form.modal = 0;
						dialog = field_count
									 ? dialoghost_form(program, &form)
									 : dialoghost_start(
										   program, form.title, form.message, labels, count, okay, 0, 0, latin2);
						if (!dialog)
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
	FreeVec(history);
	FreeVec(incoming);
	return done;
}
