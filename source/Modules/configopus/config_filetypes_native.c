/* Directory Opus 5, AxRT (Linux) port. */
#include "config_lib.h"
#include "config_filetypes.h"
#include "config_native.h"

enum { TYPES_CANCEL, TYPES_SAVE, TYPES_EDIT, TYPES_ADD, TYPES_DUPLICATE, TYPES_STORE, TYPES_REMOVE };

static void edit_type_actions(config_filetypes_data *data, Cfg_Filetype *type, BOOL *interrupted)
{
	const char *const buttons[] = {"_Done", "_Edit"};
	const char *labels[32];
	int count = 0, selected = 0;
	for (const short *action = filetype_action_lookup; action[0] && count < 32; action += 2)
		labels[count++] = GetString(locale, action[0]);

	while (!*interrupted)
	{
		int answer = config_native_list(data->ipc, "File Type Actions", labels, count, &selected, buttons, 2, 1);
		if (answer == LINUX_DIALOG_INTERRUPTED)
			*interrupted = TRUE;
		if (answer <= 0)
			return;
		if (selected < 0)
			continue;

		int action = filetype_action_lookup[selected * 2 + 1];
		Cfg_Function *function = FindFunctionType(&type->function_list, action);
		BOOL add = function == NULL;
		if (add)
			function = NewFunction(data->memory, action);
		if (!function)
			continue;
		config_native_instructions(data->ipc, function, data->memory, data->command_list, interrupted);
		if (add && !IsMinListEmpty(&function->instructions))
			AddTail(&type->function_list, &function->node);
		else if (add)
			FreeFunction(function);
	}
}

struct RecognitionRule
{
	unsigned char command;
	char *argument;
};

static const char *recognition_label(int command)
{
	for (int i = 0; fileclass_match_lookup[i]; ++i)
		if (fileclass_match_lookup[i] == command)
			return GetString(locale, matchtype_labels[i * 2]);
	return "Unknown rule";
}

static void edit_type_recognition(config_filetypes_data *data, Cfg_Filetype *type, BOOL *interrupted)
{
	const char *const buttons[] = {"_Done", "_Edit", "_Add", "_Remove", "Move _up", "Move do_wn"};
	const char *const apply[] = {"_Cancel", "_Apply"};
	const char *names[32];
	int kinds = 0, count = 0, selected = 0;
	while (kinds < (int)(sizeof(names) / sizeof(*names)) && fileclass_match_lookup[kinds])
	{
		names[kinds] = GetString(locale, matchtype_labels[kinds * 2]);
		++kinds;
	}
	const unsigned char *src = type->recognition ? type->recognition : (const unsigned char *)"";
	struct RecognitionRule *rules = calloc(strlen((const char *)src) + 1, sizeof(*rules));
	if (!rules)
		return;
	BOOL changed = FALSE;
	while (*src)
	{
		unsigned char command = *src++;
		if (command == FTOP_ENDSECTION)
			continue;
		if ((command >= FTOP_LAST && command != FTOP_AND && command != FTOP_OR) || !command)
			goto finish;
		size_t length = command < FTOP_LAST ? strcspn((const char *)src, "\xfd\xfe\xff") : 0;
		char *argument = strndup((const char *)src, length);
		if (!argument)
			goto finish;
		rules[count++] = (struct RecognitionRule){command, argument};
		src += length;
	}

	while (!*interrupted)
	{
		const char **choices = calloc(count ? count : 1, sizeof(*choices));
		if (!choices)
			break;
		int row_count = 0;
		for (; row_count < count; ++row_count)
		{
			const char *name = recognition_label(rules[row_count].command);
			const char *value = rules[row_count].argument;
			size_t length = strlen(name) + strlen(value) + 5;
			char *label = malloc(length);
			if (!label)
				break;
			snprintf(label, length, "%s%s%s", name, *value ? "   " : "", value);
			choices[row_count] = label;
		}
		if (selected >= row_count)
			selected = row_count - 1;
		int action = config_native_list(data->ipc,
										"Recognition Rules",
										choices,
										row_count,
										&selected,
										buttons,
										sizeof(buttons) / sizeof(*buttons),
										row_count ? 1 : 2);
		for (int i = 0; i < row_count; ++i)
			free((char *)choices[i]);
		free(choices);
		if (action == LINUX_DIALOG_INTERRUPTED)
			*interrupted = TRUE;
		if (action <= 0)
			break;

		if (action == 2 || (action == 1 && selected >= 0))
		{
			int kind = 2;
			BOOL adding = action == 2;
			if (!adding)
			{
				for (kind = 0; kind < kinds; ++kind)
					if (fileclass_match_lookup[kind] == rules[selected].command)
						break;
				if (kind == kinds)
					continue;
			}
			struct DialogField fields[] = {
				{.page = "",
				 .label = "_Match",
				 .kind = DIALOG_FIELD_COMBO,
				 .maximum = kinds - 1,
				 .number = kind,
				 .choices = names},
				{.page = "",
				 .label = "_Value",
				 .kind = DIALOG_FIELD_TEXT,
				 .maximum = 1023,
				 .text = adding ? "" : rules[selected].argument},
			};
			char option[32], value[1024];
			char *const values[] = {option, value};
			const size_t capacities[] = {sizeof(option), sizeof(value)};
			struct DialogForm form = {.title = "Recognition Rule",
									  .buttons = apply,
									  .fields = fields,
									  .button_count = 2,
									  .field_count = 2,
									  .default_button = 1,
									  .cancel_button = 0};
			int answer = linux_dialog_ipc_form(data->ipc, &form, values, capacities);
			if (answer == LINUX_DIALOG_INTERRUPTED)
				*interrupted = TRUE;
			if (answer != 1)
				continue;
			int command = fileclass_match_lookup[atoi(option)];
			char *argument = strdup(command >= FTOP_LAST ? "" : value);
			if (!argument)
				break;
			if (adding)
			{
				struct RecognitionRule *expanded = realloc(rules, (count + 1) * sizeof(*rules));
				if (!expanded)
				{
					free(argument);
					break;
				}
				rules = expanded;
				selected = count++;
			}
			else
				free(rules[selected].argument);
			rules[selected] = (struct RecognitionRule){command, argument};
		}
		else if (action == 3 && selected >= 0)
		{
			free(rules[selected].argument);
			--count;
			memmove(rules + selected, rules + selected + 1, (count - selected) * sizeof(*rules));
		}
		else if ((action == 4 && selected > 0) || (action == 5 && selected >= 0 && selected + 1 < count))
		{
			int other = selected + (action == 4 ? -1 : 1);
			struct RecognitionRule before = rules[other];
			rules[other] = rules[selected];
			rules[selected] = before;
			selected = other;
		}
		else
			continue;
		changed = TRUE;
	}
	if (changed && !*interrupted)
	{
		size_t capacity = 1;
		for (int i = 0; i < count; ++i)
			capacity += 2 + strlen(rules[i].argument);
		unsigned char *recognition = AllocMemH(data->memory, capacity);
		if (recognition)
		{
			unsigned char *dest = recognition;
			for (int i = 0; i < count; ++i)
			{
				int command = rules[i].command;
				if (command >= FTOP_LAST && dest != recognition && dest[-1] == FTOP_ENDSECTION)
					--dest;
				*dest++ = command;
				if (command < FTOP_LAST)
				{
					size_t len = strlen(rules[i].argument);
					memcpy(dest, rules[i].argument, len);
					dest += len;
					*dest++ = FTOP_ENDSECTION;
				}
			}
			*dest = 0;
			FreeMemH(type->recognition);
			type->recognition = recognition;
		}
	}
finish:
	for (int i = 0; i < count; ++i)
		free(rules[i].argument);
	free(rules);
}

static Cfg_Instruction *icon_menu_label(Cfg_Function *function)
{
	for (Cfg_Instruction *entry = (Cfg_Instruction *)function->instructions.mlh_Head; entry->node.mln_Succ;
		 entry = (Cfg_Instruction *)entry->node.mln_Succ)
		if (entry->type == INST_LABEL)
			return entry;
	return NULL;
}

static void edit_icon_menu(config_filetypes_data *data, Cfg_Filetype *type, BOOL *interrupted)
{
	const char *const buttons[] = {"_Done", "_Edit", "_Add", "_Remove"};
	int selected = 0;
	while (!*interrupted)
	{
		int count = 0, index = 0;
		for (struct Node *node = type->function_list.lh_Head; node->ln_Succ; node = node->ln_Succ)
			if (((Cfg_Function *)node)->function.flags2 & FUNCF2_LABEL_FUNC)
				++count;
		Cfg_Function **functions = calloc(count ? count : 1, sizeof(*functions));
		const char **labels = calloc(count ? count : 1, sizeof(*labels));
		if (!functions || !labels)
		{
			free(functions);
			free(labels);
			return;
		}
		for (struct Node *node = type->function_list.lh_Head; node->ln_Succ; node = node->ln_Succ)
		{
			Cfg_Function *function = (Cfg_Function *)node;
			if (function->function.flags2 & FUNCF2_LABEL_FUNC)
			{
				Cfg_Instruction *label = icon_menu_label(function);
				functions[index] = function;
				labels[index++] = label && label->string ? label->string : "(Unnamed)";
			}
		}
		if (selected >= index)
			selected = index - 1;
		int answer =
			config_native_list(data->ipc, "File Type Icon Menu", labels, index, &selected, buttons, 4, index ? 1 : 2);
		Cfg_Function *function = selected >= 0 ? functions[selected] : NULL;
		free(labels);
		free(functions);
		if (answer == LINUX_DIALOG_INTERRUPTED)
			*interrupted = TRUE;
		if (answer <= 0)
			return;
		if (answer == 3 && function)
		{
			Remove(&function->node);
			FreeFunction(function);
		}
		else if (answer == 2 || (answer == 1 && function))
		{
			if (answer == 2)
			{
				function = NewFunction(data->memory, FTYPE_LIST);
				if (!function)
					continue;
				Cfg_Instruction *label = NewInstruction(data->memory, INST_LABEL, "Untitled");
				if (!label)
				{
					FreeFunction(function);
					continue;
				}
				function->function.flags2 |= FUNCF2_LABEL_FUNC;
				AddHead((struct List *)&function->instructions, (struct Node *)label);
				AddTail(&type->function_list, &function->node);
				selected = count;
			}
			config_native_instructions(data->ipc, function, data->memory, data->command_list, interrupted);
			Cfg_Instruction *label = icon_menu_label(function);
			if (!label || !label->string || !label->string[0])
			{
				Remove(&function->node);
				FreeFunction(function);
			}
		}
	}
}

static BOOL edit_type(config_filetypes_data *data, Cfg_Filetype *copy, BOOL *interrupted, BOOL *shown)
{
	const char *const buttons[] = {"_Cancel", "_Apply", "Ac_tions...", "_Recognition...", "Icon _Menu..."};
	char name[sizeof(copy->type.name)], id[sizeof(copy->type.id)], priority[32], icon[1024];

	struct DialogField fields[] = {
		{.page = "", .label = "_Name", .kind = DIALOG_FIELD_TEXT, .maximum = sizeof(name) - 1, .text = copy->type.name},
		{.page = "", .label = "_ID", .kind = DIALOG_FIELD_TEXT, .maximum = sizeof(id) - 1, .text = copy->type.id},
		{.page = "",
		 .label = "_Priority",
		 .kind = DIALOG_FIELD_NUMBER,
		 .minimum = -128,
		 .maximum = 127,
		 .number = (signed char)copy->type.priority},
		{.page = "",
		 .label = "I_con",
		 .kind = DIALOG_FIELD_FILE,
		 .maximum = sizeof(icon) - 1,
		 .text = copy->icon_path ? copy->icon_path : ""},
	};
	char *const values[] = {name, id, priority, icon};
	const size_t capacities[] = {sizeof(name), sizeof(id), sizeof(priority), sizeof(icon)};
	struct DialogForm form = {.title = "Edit File Type",
							  .buttons = buttons,
							  .fields = fields,
							  .button_count = 5,
							  .field_count = 4,
							  .default_button = 1,
							  .cancel_button = 0};
	while (!*interrupted)
	{
		int answer = linux_dialog_ipc_form(data->ipc, &form, values, capacities);
		*shown |= answer >= 0 || answer == LINUX_DIALOG_INTERRUPTED;
		if (answer == LINUX_DIALOG_INTERRUPTED)
			*interrupted = TRUE;
		if (answer <= 0)
			return FALSE;

		char *icon_path = NULL;
		if (!name[0])
			continue;
		if (icon[0] && !(icon_path = AllocMemH(data->memory, strlen(icon) + 1)))
			return FALSE;
		if (icon_path)
			strcpy(icon_path, icon);

		strcpy(copy->type.name, name);
		strcpy(copy->type.id, id);
		copy->type.priority = atoi(priority);
		FreeMemH(copy->icon_path);
		copy->icon_path = icon_path;
		if (answer == 1)
			return TRUE;
		if (answer == 2)
			edit_type_actions(data, copy, interrupted);
		else if (answer == 3)
			edit_type_recognition(data, copy, interrupted);
		else
			edit_icon_menu(data, copy, interrupted);

		fields[2].number = (signed char)copy->type.priority;
		fields[3].text = copy->icon_path ? copy->icon_path : "";
	}
	return FALSE;
}

// What stops a new file type from taking this name: each one is saved in a
// file of its name, so the name must be new to the list (also among the new
// types not saved yet) and to the disk. NULL when the name is fine
static const char *filetype_name_problem(config_filetypes_data *data, const char *name)
{
	char path[256];
	BPTR existing;

	if (!*name || strpbrk(name, "/:"))
		return "Enter a name without '/' or ':'.";
	for (Att_Node *node = (Att_Node *)data->filetype_list->list.lh_Head; node->node.ln_Succ;
		 node = (Att_Node *)node->node.ln_Succ)
		if (!stricmp(((FiletypeNode *)node->data)->type->type.name, name))
			return "A file type of this name exists already.";
	snprintf(path, sizeof(path), "DOpus5:Filetypes/%s", name);
	if ((existing = Lock(path, ACCESS_READ)))
	{
		UnLock(existing);
		return "A file type of this name exists already.";
	}
	return NULL;
}

static BOOL replace_type(config_filetypes_data *data,
						 Cfg_Filetype *original,
						 BOOL duplicate,
						 BOOL *interrupted,
						 BOOL *shown)
{
	Cfg_Filetype *copy = original ? CopyFiletype(original, data->memory) : NewFiletype(data->memory);
	if (!copy)
		return FALSE;
	if (!original)
		strcpy(copy->type.name, "Untitled");
	else if (duplicate)
		snprintf(copy->type.name, sizeof(copy->type.name), "%.23s copy", original->type.name);
	for (;;)
	{
		const char *problem;

		if (!edit_type(data, copy, interrupted, shown))
		{
			FreeFiletype(copy);
			return FALSE;
		}
		if ((original && !duplicate) || !(problem = filetype_name_problem(data, copy->type.name)))
			break;

		// Back to the editor with the edits, after saying why
		const char *const buttons[] = {"_Close"};
		struct DialogForm message = {.title = "File Types",
									 .message = problem,
									 .buttons = buttons,
									 .button_count = 1,
									 .default_button = 0,
									 .cancel_button = 0};
		if (linux_dialog_ipc_form(data->ipc, &message, NULL, NULL) == LINUX_DIALOG_INTERRUPTED)
		{
			*interrupted = TRUE;
			FreeFiletype(copy);
			return FALSE;
		}
	}

	if (original && !duplicate)
	{
		copy->list = original->list;
		Insert(&copy->list->filetype_list, &copy->node, &original->node);
		FreeFiletype(original);
	}
	else
	{
		copy->list = AllocMemH(data->memory, sizeof(*copy->list));
		if (!copy->list)
		{
			FreeFiletype(copy);
			return FALSE;
		}
		NewList(&copy->list->filetype_list);
		AddTail(&data->list_list, &copy->list->node);
		AddTail(&copy->list->filetype_list, &copy->node);
	}
	copy->list->flags |= FTLISTF_CHANGED;
	return TRUE;
}

static Cfg_Filetype *native_find_type(config_filetypes_data *data, const char *name)
{
	if (!data->filetype_list)
		return NULL;
	for (Att_Node *node = (Att_Node *)data->filetype_list->list.lh_Head; node->node.ln_Succ;
		 node = (Att_Node *)node->node.ln_Succ)
	{
		Cfg_Filetype *type = ((FiletypeNode *)node->data)->type;
		if (!stricmp(type->type.name, name) || !stricmp(type->list->path, name))
			return type;
	}
	return NULL;
}

BOOL config_filetypes_native(config_filetypes_data *data, char *name, short *result)
{
	const char *const buttons[] = {"_Cancel", "_Save", "_Edit", "_Add", "_Duplicate", "S_tore", "_Remove"};
	BOOL shown = FALSE, interrupted = FALSE;
	int selected = 0, retries = 0;

	filetype_build_list(data);
	if (name && *name)
	{
		BOOL path = strpbrk(name, ":/") != NULL;
		Cfg_Filetype *type = native_find_type(data, name);
		Cfg_FiletypeList *import = NULL;
		if (!type && path)
		{
			import = ReadFiletypes(name, data->memory);
			if (import && !IsListEmpty(&import->filetype_list))
			{
				int size = snprintf(import->path, sizeof(import->path), "DOpus5:Filetypes/%s", FilePart(name));
				BPTR existing = size >= 0 && (size_t)size < sizeof(import->path) ? Lock(import->path, ACCESS_READ) : 0;
				if (existing)
				{
					BPTR requested = Lock(name, ACCESS_READ);
					if (requested && SameLock(existing, requested) == LOCK_SAME)
						type = native_find_type(data, import->path);
					UnLock(requested);
					UnLock(existing);
				}
				else if (size >= 0 && (size_t)size < sizeof(import->path))
				{
					AddTail(&data->list_list, &import->node);
					type = (Cfg_Filetype *)import->filetype_list.lh_Head;
				}
			}
			if (import && !import->node.ln_Succ)
			{
				FreeFiletypeList(import);
				import = NULL;
			}
			if (!type && !import)
				type = native_find_type(data, FilePart(name));
		}
		if (type)
		{
			data->change = replace_type(data, type, FALSE, &interrupted, &shown);
			if (import && shown && !interrupted)
			{
				import->flags = FTLISTF_CHANGED;
				data->change = TRUE;
			}
			if (data->change)
				filetype_build_list(data);
			if (!shown && import)
			{
				Remove(&import->node);
				FreeFiletypeList(import);
			}
			if (!shown)
				return FALSE;
		}
	}
	while (!interrupted && data->filetype_list)
	{
		int count = Att_NodeCount(data->filetype_list), index = 0;
		const char **choices = calloc(count ? count : 1, sizeof(*choices));
		if (!choices)
			break;
		for (Att_Node *node = (Att_Node *)data->filetype_list->list.lh_Head; node->node.ln_Succ;
			 node = (Att_Node *)node->node.ln_Succ)
			choices[index++] = node->node.ln_Name;
		if (selected >= count)
			selected = count - 1;
		int answer = config_native_list(data->ipc,
										"File Types",
										choices,
										count,
										&selected,
										buttons,
										sizeof(buttons) / sizeof(*buttons),
										count ? TYPES_EDIT : TYPES_ADD);
		free(choices);
		// A helper that did not show the list in time (a slow start) gets
		// two more tries before the edits are given up
		if (answer == -1 && shown && ++retries < 3)
			continue;
		retries = 0;
		shown |= answer >= 0 || answer == LINUX_DIALOG_INTERRUPTED;
		if (answer <= 0)
			break;
		if (answer == TYPES_SAVE)
		{
			if (!data->change || (*result = filetype_save(data)))
				break;
			continue;
		}

		Att_Node *row = selected >= 0 ? Att_FindNode(data->filetype_list, selected) : NULL;
		Cfg_Filetype *type = row ? ((FiletypeNode *)row->data)->type : NULL;
		BOOL changed = FALSE;
		if (answer == TYPES_ADD || (type && (answer == TYPES_EDIT || answer == TYPES_DUPLICATE)))
			changed =
				replace_type(data, answer == TYPES_ADD ? NULL : type, answer == TYPES_DUPLICATE, &interrupted, &shown);
		else if (type && (answer == TYPES_STORE || answer == TYPES_REMOVE))
		{
			if (answer == TYPES_STORE)
			{
				type->list->flags |= FTLISTF_STORE | FTLISTF_CHANGED;
				changed = TRUE;
			}
			else
			{
				const char *const buttons[] = {"_Cancel", "_Remove"};
				char message[144];
				snprintf(message, sizeof(message), "Remove the file type \"%s\"?", type->type.name);
				struct DialogForm confirm = {.title = "Remove File Type",
											 .message = message,
											 .buttons = buttons,
											 .button_count = 2,
											 .default_button = 0,
											 .cancel_button = 0};
				int remove = linux_dialog_ipc_form(data->ipc, &confirm, NULL, NULL);
				interrupted = remove == LINUX_DIALOG_INTERRUPTED;
				if (remove == 1)
				{
					type->list->flags |= FTLISTF_CHANGED;
					FreeFiletype(type);
					changed = TRUE;
				}
			}
		}
		if (changed)
		{
			data->change = TRUE;
			filetype_build_list(data);
		}
	}
	return shown;
}
