#ifndef CONFIG_NATIVE_H
#define CONFIG_NATIVE_H

#include "../../Library/linux_dialog.h"
#include "../../Library/linux_dialog_host.h"

int config_native_list(IPCData *ipc,
					   const char *title,
					   const char *const entries[],
					   int count,
					   int *selected,
					   const char *const buttons[],
					   int button_count,
					   int edit);
BOOL config_native_bank(IPCData *ipc,
						Cfg_ButtonBank *original,
						char *path,
						const char *title,
						BOOL hotkeys,
						IPTR *result);

BOOL config_native_instructions(IPCData *ipc, Cfg_Function *function, APTR memory, BOOL *interrupted);

#endif
