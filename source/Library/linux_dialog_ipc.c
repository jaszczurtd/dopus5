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

DialogHost *linux_dialog_form_start(struct DialogForm *form, struct DialogFormRead *state)
{
	char program[512], fonts[4];
	if (!linux_dialog_program(program, sizeof(program)))
		return NULL;
	form->latin2 = GetVar("dopus/LinuxFonts", fonts, sizeof(fonts), GVF_GLOBAL_ONLY) > 0 && fonts[0] == '1';
	*state = (struct DialogFormRead){.fields = form->field_count, .buttons = form->button_count};
	return form->field_count ? dialoghost_form(program, form) : form_message(program, form);
}

int linux_dialog_form_read(DialogHost *dialog,
						   struct DialogFormRead *state,
						   char *const values[],
						   const size_t capacities[],
						   int timeout_ms)
{
	for (;;)
	{
		int value, next = state->next;
		BOOL field = values && next < state->fields;
		int event =
			dialoghost_read(dialog, timeout_ms, &value, field ? values[next] : NULL, field ? capacities[next] : 0);
		if (event == DIALOGHOST_NONE)
			return state->shown || ++state->idle < LINUX_DIALOG_SHOW_POLLS ? LINUX_DIALOG_CONTINUE : -1;
		if (event == DIALOGHOST_SHOWN)
			state->shown = TRUE;
		else if (event == DIALOGHOST_FIELD && next < state->fields && value == next)
			++state->next;
		else if (event == DIALOGHOST_BUTTON && value >= 0 && value < state->buttons &&
				 (!values || next == state->fields))
			return value;
		else
			return -1;
		// Whatever else came already, without waiting
		timeout_ms = 0;
	}
}

int linux_dialog_form_loop(struct DialogForm *form,
						   char *const values[],
						   const size_t capacities[],
						   int (*poll)(DialogHost *dialog, void *data),
						   void *data)
{
	struct DialogFormRead state;
	DialogHost *dialog = linux_dialog_form_start(form, &state);
	if (!dialog)
		return -1;

	int result;
	do
	{
		result = poll ? poll(dialog, data) : LINUX_DIALOG_CONTINUE;
		if (result == LINUX_DIALOG_CONTINUE)
			result = linux_dialog_form_read(dialog, &state, values, capacities, 50);
	} while (result == LINUX_DIALOG_CONTINUE);
	dialoghost_stop(dialog);
	return result == -1 && state.shown ? form->cancel_button : result;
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
