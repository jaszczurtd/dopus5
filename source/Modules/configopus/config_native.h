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
// EditFiletype() on the Linux desktop (config_filetypes_native.c)
Cfg_Filetype *config_filetype_edit_native(Cfg_Filetype *type,
										  IPCData *ipc,
										  IPTR command_list,
										  ULONG flags,
										  BOOL *shown);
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

/* A font field (DIALOG_FIELD_FONT) of a font name and its size:
   "<name>/<size>", at most CONFIG_NATIVE_FONT_TEXT(sizeof name) bytes; the
   desktop's font for none or topaz.font while the desktop's fonts are on */
#define CONFIG_NATIVE_FONT_TEXT(name_size) ((name_size) + 4)
void config_native_font_text(char *text, size_t size, const char *name, unsigned int font_size);
// The name and size of an answer (changed in place), FALSE when it is not one
BOOL config_native_font_read(char *value, char *name, size_t name_size, unsigned int *font_size);
// FONTS: on the host, where the font fields make their fonts (NULL if none)
const char *config_native_font_directory(char *directory, LONG size, char *work, LONG work_size);

#endif
