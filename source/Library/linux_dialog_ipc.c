/* Directory Opus 5, AxRT (Linux) port. */
#include <dopus/common.h>
#include <libraries/dopus5.h>
#include <proto/dos.h>
#include <proto/dopus5.h>
#include "linux_dialog.h"
#include "linux_dialog_host.h"

#define FORM_LABELS_MAX 16
#define FORM_LABEL_SIZE 64

// A dialog without fields uses the simple request of the helper, whose
// button labels follow the Amiga form (the helper picks their keys): the
// GTK mnemonic marks of the native forms go ("_Close" shows as "Close", "__"
// keeps one underscore)
static DialogHost *form_message(const char *program, const struct DialogForm *form)
{
	char labels[FORM_LABELS_MAX][FORM_LABEL_SIZE];
	const char *pointers[FORM_LABELS_MAX];
	int count = form->button_count;

	if (count < 1 || count > FORM_LABELS_MAX)
		return NULL;
	for (int i = 0; i < count; ++i)
	{
		const char *from = form->buttons[i];
		size_t length = 0;

		for (; *from && length < FORM_LABEL_SIZE - 1; ++from)
		{
			if (*from == '_' && from[1] != '_')
				continue;
			if (*from == '_')
				++from;
			labels[i][length++] = *from;
		}
		labels[i][length] = 0;
		pointers[i] = labels[i];
	}
	return dialoghost_start(program,
							form->title,
							form->message,
							pointers,
							count,
							form->default_button,
							form->parent,
							form->modal,
							form->latin2);
}

int linux_dialog_form_loop(struct DialogForm *form,
						   char *const values[],
						   const size_t capacities[],
						   int (*poll)(DialogHost *dialog, void *data),
						   void *data)
{
	char program[512], fonts[4];
	if (!linux_dialog_program(program, sizeof(program)))
		return -1;
	form->latin2 = GetVar("dopus/LinuxFonts", fonts, sizeof(fonts), GVF_GLOBAL_ONLY) > 0 && fonts[0] == '1';
	DialogHost *dialog = form->field_count ? dialoghost_form(program, form) : form_message(program, form);
	if (!dialog)
		return -1;

	int next = 0, idle = 0, result = -1;
	BOOL shown = FALSE;
	while (shown || idle < 100)
	{
		int polled = poll ? poll(dialog, data) : LINUX_DIALOG_CONTINUE;
		if (polled != LINUX_DIALOG_CONTINUE)
		{
			result = polled;
			break;
		}
		int value;
		int event = dialoghost_read(dialog,
									50,
									&value,
									values && next < form->field_count ? values[next] : NULL,
									values && next < form->field_count ? capacities[next] : 0);
		if (event == DIALOGHOST_SHOWN)
			shown = TRUE;
		else if (event == DIALOGHOST_FIELD && next < form->field_count && value == next)
			++next;
		else if (event == DIALOGHOST_BUTTON && value >= 0 && value < form->button_count &&
				 (!values || next == form->field_count))
		{
			result = value;
			break;
		}
		else if (event == DIALOGHOST_NONE)
			++idle;
		else
			break;
	}
	dialoghost_stop(dialog);
	return result == -1 && shown ? form->cancel_button : result;
}

// The process's commands while its dialog is up: quit and abort end it
static int form_ipc_poll(DialogHost *dialog, void *data)
{
	IPCData *ipc = data;
	IPCMessage *message;
	int result = LINUX_DIALOG_CONTINUE;

	if (SetSignal(0, IPCSIG_QUIT) & IPCSIG_QUIT)
		result = LINUX_DIALOG_INTERRUPTED;
	while (ipc && (message = (IPCMessage *)GetMsg(ipc->command_port)))
	{
		switch (message->command)
		{
		case IPC_ABORT:
		case IPC_QUIT:
			result = LINUX_DIALOG_INTERRUPTED;
			break;
		case IPC_HIDE:
			dialoghost_hide(dialog);
			break;
		case IPC_SHOW:
		case IPC_ACTIVATE:
			dialoghost_activate(dialog);
			break;
		}
		IPC_Reply(message);
	}
	return result;
}

int linux_dialog_ipc_form(IPCData *ipc, struct DialogForm *form, char *const values[], const size_t capacities[])
{
	return linux_dialog_form_loop(form, values, capacities, form_ipc_poll, ipc);
}
