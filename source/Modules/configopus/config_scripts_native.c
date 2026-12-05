/* Directory Opus 5, AxRT (Linux) port. */
#include "config_lib.h"
#include "config_native.h"
#include "lister_menu.h"
#include "config_buttons.h"

enum {
	SCRIPT_CANCEL,
	SCRIPT_USE,
	SCRIPT_SAVE,
	SCRIPT_EDIT,
	SCRIPT_CLEAR,
	SCRIPT_NEW,
	SCRIPT_OPEN,
	SCRIPT_SAVE_AS,
	SCRIPT_LAST_SAVED,
	SCRIPT_RESTORE,
	SCRIPT_DEFAULTS
};

static Cfg_Function *script_function(Att_Node *event)
{
	Cfg_Button *button = event ? (Cfg_Button *)event->data : NULL;
	return button ? FindFunctionType((struct List *)&button->function_list, FTYPE_LEFT_BUTTON) : NULL;
}

static int choose_script(lister_menu_data *data, FunctionStartup *editor, int *selection)
{
	const char *const buttons[] = {"_Cancel",
								   "_Use",
								   "_Save",
								   "_Edit",
								   "C_lear",
								   "_New",
								   "_Open...",
								   "Sa_ve As...",
								   "Las_t saved",
								   "_Restore",
								   "_Defaults"};
	int n = Att_NodeCount(data->menu_list);
	char **labels = calloc(n ? n : 1, sizeof(*labels));
	if (!labels)
		return -1;
	int count = 0;
	for (Att_Node *node = (Att_Node *)data->menu_list->list.lh_Head; node->node.ln_Succ;
		 node = (Att_Node *)node->node.ln_Succ)
	{
		const char *name = node->node.ln_Name ? node->node.ln_Name : "";
		Cfg_Function *func = script_function(node);
		const char *key = func ? ((Cfg_ButtonFunction *)func)->label : NULL;
		const char *scope = key && (!stricmp(key, "Disk inserted") || !stricmp(key, "Disk removed") ||
									!stricmp(key, "Bad disk inserted"))
								? " (AxRT disk)"
								: "";
		const char *suffix = func && !IsMinListEmpty(&func->instructions) ? "  (assigned)" : "";
		size_t len = strlen(name) + strlen(scope) + strlen(suffix) + 1;
		if (!(labels[count] = malloc(len)))
			break;
		snprintf(labels[count++], len, "%s%s%s", name, scope, suffix);
	}
	int action = count == n ? config_native_list_form(data->ipc,
													  data->title,
													  (const char *const *)labels,
													  count,
													  selection,
													  buttons,
													  sizeof(buttons) / sizeof(*buttons),
													  SCRIPT_EDIT,
													  editor)
							: -1;
	for (int i = 0; i < count; ++i)
		free(labels[i]);
	free(labels);
	return action;
}

static int edit_script(lister_menu_data *data, FunctionStartup *editor, Cfg_Function *function)
{
	Cfg_Function *copy = CopyFunction(function, NULL, NULL);
	if (!copy)
		return 0;
	editor->function = copy;
	BOOL changed;
	int answer = config_native_function(data->ipc, editor, copy, NULL, &changed);
	editor->function = NULL;
	if ((answer == 1 || editor->native_close == 1) && changed)
	{
		// Copy all instructions into the bank's pool before replacing the old list.
		Cfg_Function *saved = CopyFunction(copy, data->bank->memory, NULL);
		if (saved)
		{
			FreeInstructionList(function);
			function->function = saved->function;
			struct Node *node;
			while ((node = RemHead((struct List *)&saved->instructions)))
				AddTail((struct List *)&function->instructions, node);
			FreeFunction(saved);
			data->change = TRUE;
		}
	}
	FreeFunction(copy);
	return answer;
}

static int scripts_notice(lister_menu_data *data, FunctionStartup *editor, const char *text, BOOL confirm)
{
	const char *const buttons[] = {confirm ? "Cancel" : "Close", "Discard"};
	struct DialogForm form = {.title = data->title,
							  .message = text,
							  .buttons = buttons,
							  .button_count = confirm ? 2 : 1,
							  .cancel_button = 0,
							  .default_button = 0};
	return config_function_form(data->ipc, editor, &form, NULL, NULL);
}

BOOL config_native_scripts(lister_menu_data *data, Cfg_ButtonBank **result, IPCMessage **quit_reply)
{
	FunctionStartup editor = {0};
	function_editor_init(&editor, data->command_list);
	editor.native_quit_reply = quit_reply;
	int selection = 0;
	BOOL shown = FALSE;
	*result = NULL;
	data->restore_bank = CopyButtonBank(data->bank);
	strlcpy(data->last_save_name, data->menu_name, sizeof(data->last_save_name));
	char original_path[sizeof(data->menu_name)];
	strlcpy(original_path, data->menu_name, sizeof(original_path));
	for (;;)
	{
		int action = choose_script(data, &editor, &selection);
		if (action < 0)
		{
			shown |= action == LINUX_DIALOG_INTERRUPTED;
			break;
		}
		shown = TRUE;
		if (action == SCRIPT_CANCEL || action == SCRIPT_NEW || action == SCRIPT_OPEN || action >= SCRIPT_LAST_SAVED)
		{
			if (data->change)
			{
				int discard = scripts_notice(data, &editor, "Discard edits to the scripts?", TRUE);
				if (discard == LINUX_DIALOG_INTERRUPTED)
					break;
				if (discard != 1)
					continue;
			}
		}
		if (action == SCRIPT_CANCEL)
			break;
		Cfg_Function *function = script_function(selection >= 0 ? Att_FindNode(data->menu_list, selection) : NULL);
		if (action == SCRIPT_EDIT)
		{
			if (function && edit_script(data, &editor, function) == LINUX_DIALOG_INTERRUPTED)
				break;
			continue;
		}
		if (action == SCRIPT_CLEAR)
		{
			if (function && !IsMinListEmpty(&function->instructions))
			{
				FreeInstructionList(function);
				data->change = TRUE;
			}
			continue;
		}

		char path[sizeof(data->menu_name)];
		strlcpy(path, data->menu_name, sizeof(path));
		if (action == SCRIPT_SAVE_AS || action == SCRIPT_OPEN)
		{
			int answer = config_native_file(data->ipc,
											&editor,
											action == SCRIPT_SAVE_AS ? "Save Scripts As" : "Open Scripts",
											path,
											path,
											sizeof(path),
											action == SCRIPT_SAVE_AS ? DIALOG_TEXT_SAVE_FILE : 0);
			if (answer == LINUX_DIALOG_INTERRUPTED)
				break;
			if (answer != 1 || !*path)
				continue;
		}
		if (action == SCRIPT_USE || action == SCRIPT_SAVE || action == SCRIPT_SAVE_AS)
		{
			lister_menu_build_buttons(data);
			if (action != SCRIPT_USE)
			{
				if (SaveButtonBank(data->bank, path))
				{
					if (scripts_notice(data, &editor, "Could not save the scripts.", FALSE) == LINUX_DIALOG_INTERRUPTED)
						break;
					continue;
				}
				data->change = FALSE;
			}
			strlcpy(data->menu_name, path, sizeof(data->menu_name));
			if (data->change)
				data->bank->window.flags |= BTNWF_CHANGED;
			*result = data->bank;
			break;
		}

		Cfg_ButtonBank *source = NULL;
		if (action == SCRIPT_RESTORE)
		{
			source = data->restore_bank;
			strlcpy(path, original_path, sizeof(path));
		}
		else if (action == SCRIPT_NEW)
			path[0] = 0;
		else
		{
			if (action == SCRIPT_LAST_SAVED)
				strlcpy(path, data->last_save_name, sizeof(path));
			else if (action == SCRIPT_DEFAULTS)
				snprintf(path, sizeof(path), "DOpus5:Buttons/%s_default", data->default_name);
			source = OpenButtonBank(path);
		}
		if (!source && action != SCRIPT_NEW)
		{
			if (scripts_notice(data, &editor, "Could not load the scripts.", FALSE) == LINUX_DIALOG_INTERRUPTED)
				break;
			continue;
		}
		Cfg_ButtonBank *loaded = lister_menu_load_menu(data, source, path);
		if (source && source != data->restore_bank)
			CloseButtonBank(source);
		if (!loaded)
			break;
		if (action != SCRIPT_DEFAULTS)
			strlcpy(data->menu_name, *path ? path : "DOpus5:Buttons/Scripts", sizeof(data->menu_name));
		data->change = action == SCRIPT_NEW || action == SCRIPT_DEFAULTS;
		selection = 0;
	}
	if (editor.native_close == 1)
	{
		lister_menu_build_buttons(data);
		if (data->change)
			data->bank->window.flags |= BTNWF_CHANGED;
		*result = data->bank;
	}
	return shown;
}
