/* Directory Opus 5, AxRT (Linux) port. */
#include "dopus.h"
#include "../Library/linux_dialog.h"
#include "linux_form.h"

const char *const linux_protection_names[8] =
	{"Hold (H)", "Script (S)", "Pure (P)", "Archive (A)", "Read (R)", "Write (W)", "Execute (E)", "Delete (D)"};

// A function's dialog ends as Cancel when the function is aborted
#define FORM_ABORTED (-3)

static int function_form_poll(DialogHost *dialog, void *data)
{
	FunctionHandle *handle = data;

	if (function_check_abort(handle))
		return FORM_ABORTED;
	if (handle->flags2 & FUNCF_ACTIVATE_ME)
	{
		dialoghost_activate(dialog);
		handle->flags2 &= ~FUNCF_ACTIVATE_ME;
	}
	return LINUX_DIALOG_CONTINUE;
}

int function_linux_form(FunctionHandle *handle,
						struct DialogForm *form,
						char *const values[],
						const size_t capacities[])
{
	int result = linux_dialog_form_loop(form, values, capacities, function_form_poll, handle);
	return result == FORM_ABORTED ? form->cancel_button : result;
}
