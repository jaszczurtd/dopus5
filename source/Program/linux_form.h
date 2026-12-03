/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_FORM_H
#define DOPUS_LINUX_FORM_H

#include <stddef.h>
#include "../Library/linux_dialog_host.h"

struct _FunctionHandle;
extern const char *const linux_protection_names[8];

/* Returns a button index, or -1 if the native dialog cannot start. */
int function_linux_form(struct _FunctionHandle *handle,
						struct DialogForm *form,
						char *const values[],
						const size_t capacities[]);

#endif
