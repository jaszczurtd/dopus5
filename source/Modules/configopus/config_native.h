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
						IPTR command_list,
						IPTR *result);

int config_native_list_form(IPCData *,
							const char *,
							const char *const[],
							int,
							int *,
							const char *const[],
							int,
							int,
							FunctionStartup *);
int config_native_file(IPCData *, FunctionStartup *, const char *, const char *, char *, size_t, unsigned int);
int config_function_form(IPCData *, FunctionStartup *, struct DialogForm *, char *const[], const size_t[]);
int config_function_edit_form(IPCData *, FunctionStartup *, struct DialogForm *, char *const[], const size_t[]);
char *config_function_row(Cfg_Instruction *);
enum {
	FUNCTION_ACCEPT = 7,
	FUNCTION_PROPERTIES,
	FUNCTION_COPY,
	FUNCTION_CUT,
	FUNCTION_PASTE,
	FUNCTION_EXPORT_TEXT,
	FUNCTION_EXPORT_COMMAND
};
int config_function_choose(IPCData *, FunctionStartup *, int, BOOL, char *, size_t);
int config_function_action(IPCData *, FunctionStartup *, int, Cfg_Function *);
int config_native_function(IPCData *, FunctionStartup *, Cfg_Function *, APTR, BOOL *);
BOOL config_native_instructions(IPCData *ipc,
								Cfg_Function *function,
								APTR memory,
								IPTR command_list,
								BOOL *interrupted);

#endif
