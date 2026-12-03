/* Directory Opus 5, AxRT (Linux) port. */
#include "config_lib.h"
#include "config_native.h"

int config_native_list(IPCData *ipc,
					   const char *title,
					   const char *const entries[],
					   int count,
					   int *selected,
					   const char *const buttons[],
					   int button_count,
					   int edit)
{
	const char *const empty[] = {"(Empty)"};
	const struct DialogField field = {.page = "",
									  .label = title,
									  .kind = DIALOG_FIELD_LIST,
									  .minimum = 0,
									  .maximum = count ? count - 1 : 0,
									  .number = *selected,
									  .choices = count ? entries : empty};
	struct DialogForm form = {.title = title,
							  .buttons = buttons,
							  .fields = &field,
							  .field_count = 1,
							  .button_count = button_count,
							  .default_button = edit,
							  .cancel_button = 0};
	char selection[32];
	char *const values[] = {selection};
	const size_t capacities[] = {sizeof(selection)};
	int result = linux_dialog_ipc_form(ipc, &form, values, capacities);
	if (result > 0)
	{
		int row = atoi(selection);
		*selected = row >= 0 && row < count ? row : -1;
	}
	return result;
}

static int native_message(IPCData *ipc, const char *title, const char *text)
{
	const char *const buttons[] = {"_Close"};
	struct DialogForm form = {.title = title,
							  .message = text,
							  .buttons = buttons,
							  .button_count = 1,
							  .default_button = 0,
							  .cancel_button = 0};
	return linux_dialog_ipc_form(ipc, &form, NULL, NULL);
}

static const char *entry_name(Cfg_ButtonFunction *function)
{
	const char *name = function_label(function);
	return name ? name : "";
}

static BOOL submenu_entry(Cfg_ButtonFunction *function)
{
	return function && (entry_name(function)[0] || !IsMinListEmpty(&function->instructions));
}

enum {
	BANK_CANCEL,
	BANK_USE,
	BANK_SAVE,
	BANK_EDIT,
	BANK_ADD,
	BANK_REMOVE,
	BANK_DUPLICATE,
	BANK_UP,
	BANK_DOWN,
	BANK_OPEN,
	BANK_SAVE_AS,
	BANK_RESTORE
};

struct BankRow
{
	Cfg_Button *button;
	Cfg_ButtonFunction *function;
};

static BOOL choose_bank_row(IPCData *ipc,
							Cfg_ButtonBank *bank,
							const char *title,
							BOOL hotkeys,
							int *selection,
							int *action,
							struct BankRow *row)
{
	const char *const buttons[] = {"_Cancel",
								   "_Use",
								   "_Save",
								   "_Edit",
								   "_Add",
								   "_Remove",
								   "_Duplicate",
								   "Move u_p",
								   "Move do_wn",
								   "_Open...",
								   "Sa_ve As...",
								   "Res_tore"};
	int count = 0, index = 0;
	for (Cfg_Button *button = (Cfg_Button *)bank->buttons.lh_Head; button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
	{
		++count;
		if (!hotkeys && !IsMinListEmpty(&button->function_list))
			for (struct MinNode *node = button->function_list.mlh_Head->mln_Succ; node->mln_Succ; node = node->mln_Succ)
				++count;
	}

	struct BankRow *rows = calloc(count ? count : 1, sizeof(*rows));
	const char **choices = calloc(count ? count : 1, sizeof(*choices));
	if (!rows || !choices)
	{
		free(rows);
		free(choices);
		return FALSE;
	}
	for (Cfg_Button *button = (Cfg_Button *)bank->buttons.lh_Head; button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
	{
		BOOL first = TRUE;
		Cfg_ButtonFunction *function = (Cfg_ButtonFunction *)button->function_list.mlh_Head;
		do
		{
			if (!function->node.ln_Succ)
				function = NULL;
			if (!first && !submenu_entry(function))
			{
				function = (Cfg_ButtonFunction *)function->node.ln_Succ;
				continue;
			}
			const char *name = entry_name(function);
			const char *indent = first ? (button->button.flags & BUTNF_TITLE ? "" : "  ") : "      ";
			char shortcut[128] = {0};
			if (hotkeys && function && function->function.code != 0xffff)
				BuildKeyString(function->function.code,
							   function->function.qual,
							   function->function.qual_mask,
							   function->function.qual_same,
							   shortcut);
			size_t length = strlen(indent) + strlen(name) + strlen(shortcut) + 10;
			char *label = malloc(length);
			if (!label)
				break;
			snprintf(label, length, "%s%s%s%s", hotkeys ? "" : indent, name, *shortcut ? "     " : "", shortcut);
			choices[index] = label;
			rows[index++] = (struct BankRow){button, function};
			first = FALSE;
			if (function)
				function = (Cfg_ButtonFunction *)function->node.ln_Succ;
		} while (!hotkeys && function && function->node.ln_Succ);
	}
	if (*selection >= index)
		*selection = index - 1;
	*action = config_native_list(ipc,
								 title,
								 choices,
								 index,
								 selection,
								 buttons,
								 sizeof(buttons) / sizeof(*buttons),
								 index ? BANK_EDIT : BANK_ADD);
	if (*selection >= 0)
		*row = rows[*selection];
	for (int i = 0; i < index; ++i)
		free((char *)choices[i]);
	free(choices);
	free(rows);
	return TRUE;
}

static int bank_entry_form(IPCData *ipc,
						   const char *title,
						   BOOL hotkeys,
						   BOOL adding,
						   BOOL subitem,
						   const Cfg_Button *button,
						   Cfg_ButtonFunction *function,
						   char *name,
						   char *shortcut,
						   char *global,
						   int *kind)
{
	const char *const buttons[] = {"_Cancel", "_Apply"};
	const char *const kinds[] = {"Item", "Menu", "Sub-item"};
	char key[128] = {0};
	if (function && function->function.code != 0xffff)
		BuildKeyString(function->function.code,
					   function->function.qual,
					   function->function.qual_mask,
					   function->function.qual_same,
					   key);
	struct DialogField fields[] = {
		{.page = "", .label = "_Name", .kind = DIALOG_FIELD_TEXT, .maximum = 127, .text = entry_name(function)},
		{.page = "", .label = "_Shortcut", .kind = DIALOG_FIELD_TEXT, .maximum = 127, .text = key},
		{.page = "",
		 .label = "S_ystem-wide shortcut",
		 .kind = DIALOG_FIELD_CHECK,
		 .number = button && (button->button.flags & BUTNF_GLOBAL)},
	};
	char *const values[] = {name, shortcut, global};
	const size_t capacities[] = {128, 128, 32};
	if (adding && !hotkeys)
	{
		fields[2] = (struct DialogField){
			.page = "", .label = "_Type", .kind = DIALOG_FIELD_COMBO, .maximum = subitem ? 2 : 1, .choices = kinds};
	}
	struct DialogForm form = {.title = title,
							  .buttons = buttons,
							  .fields = fields,
							  .button_count = 2,
							  .field_count = hotkeys || adding ? 3 : 2,
							  .default_button = 1,
							  .cancel_button = 0};
	int result = linux_dialog_ipc_form(ipc, &form, values, capacities);
	if (adding && !hotkeys && result == 1)
		*kind = atoi(global);
	return result;
}

static int edit_function_flags(IPCData *ipc, Cfg_Function *function)
{
	const char *const buttons[] = {"_Cancel", "_Apply"};
	struct DialogField fields[16];
	char answers[16][16];
	char *values[16];
	size_t capacities[16];
	int count = 0;
	for (const long *flag = _funced_flaglist; *flag && count < 16; flag += 2, ++count)
	{
		fields[count] = (struct DialogField){.page = "",
											 .label = GetString(locale, flag[1]),
											 .kind = DIALOG_FIELD_CHECK,
											 .number = (function->function.flags & *flag) != 0};
		values[count] = answers[count];
		capacities[count] = sizeof(answers[count]);
	}
	struct DialogForm form = {.title = "Function Options",
							  .buttons = buttons,
							  .fields = fields,
							  .field_count = count,
							  .button_count = 2,
							  .default_button = 1,
							  .cancel_button = 0};
	int answer = linux_dialog_ipc_form(ipc, &form, values, capacities);
	if (answer == 1)
	{
		const ULONG before = function->function.flags;
		for (int i = 0; i < count; ++i)
		{
			ULONG flag = _funced_flaglist[i * 2];
			BOOL on = atoi(answers[i]) != 0;
			if (on == ((before & flag) != 0))
				continue;
			if (on)
				function->function.flags |= flag;
			else
				function->function.flags &= ~flag;
			funced_check_flag(&function->function.flags, flag);
		}
	}
	return answer;
}

BOOL config_native_instructions(IPCData *ipc, Cfg_Function *function, APTR memory, BOOL *interrupted)
{
	const char *const buttons[] = {"_Done", "_Edit", "_Add", "_Remove", "Move _up", "Move do_wn", "_Options..."};
	const char *const kind_names[] = {"DOpus command", "Shell command", "Run program", "Script", "ARexx", "Label"};
	int selected = 0;
	BOOL changed = FALSE;
	for (;;)
	{
		int count = 0, index = 0;
		for (struct MinNode *node = function->instructions.mlh_Head; node->mln_Succ; node = node->mln_Succ)
			++count;
		const char **names = calloc(count ? count : 1, sizeof(*names));
		if (!names)
			break;
		for (struct MinNode *node = function->instructions.mlh_Head; node->mln_Succ; node = node->mln_Succ)
			names[index++] = ((Cfg_Instruction *)node)->string;
		if (selected >= count)
			selected = count - 1;
		int action = config_native_list(
			ipc, "Instructions", names, count, &selected, buttons, sizeof(buttons) / sizeof(*buttons), count ? 1 : 2);
		free(names);
		if (action == LINUX_DIALOG_INTERRUPTED)
			*interrupted = TRUE;
		if (action <= 0)
			break;
		if (action == 6)
		{
			int options = edit_function_flags(ipc, function);
			*interrupted = options == LINUX_DIALOG_INTERRUPTED;
			changed |= options == 1;
			if (*interrupted)
				break;
			continue;
		}

		struct MinNode *node = function->instructions.mlh_Head;
		for (int i = 0; i < selected; ++i)
			node = node->mln_Succ;
		Cfg_Instruction *instruction = selected >= 0 ? (Cfg_Instruction *)node : NULL;
		if (action == 2 || (action == 1 && instruction))
		{
			const char *const apply[] = {"_Cancel", "_Apply"};
			int old_kind = instruction && action == 1 ? instruction->type : INST_COMMAND;
			BOOL known = old_kind >= INST_COMMAND && old_kind <= INST_LABEL;
			BOOL adding = action == 2;
			struct DialogField fields[] = {
				{.page = "",
				 .label = "_Instruction",
				 .kind = DIALOG_FIELD_TEXT,
				 .maximum = 1023,
				 .text = adding ? "" : instruction->string},
				{.page = "",
				 .label = "_Type",
				 .kind = DIALOG_FIELD_COMBO,
				 .maximum = INST_LABEL,
				 .number = known ? old_kind : 0,
				 .choices = kind_names},
			};
			char command[1024], kind[32];
			char *const values[] = {command, kind};
			const size_t capacities[] = {sizeof(command), sizeof(kind)};
			struct DialogForm form = {.title = "Instruction",
									  .buttons = apply,
									  .fields = fields,
									  .button_count = 2,
									  .field_count = known ? 2 : 1,
									  .default_button = 1,
									  .cancel_button = 0};
			int outcome = linux_dialog_ipc_form(ipc, &form, values, capacities);
			if (outcome == LINUX_DIALOG_INTERRUPTED)
			{
				*interrupted = TRUE;
				break;
			}
			if (outcome != 1)
				continue;
			Cfg_Instruction *replacement = NewInstruction(memory, known ? atoi(kind) : old_kind, command);
			if (!replacement)
				continue;
			if (adding)
			{
				AddTail((struct List *)&function->instructions, (struct Node *)replacement);
				selected = count;
			}
			else
			{
				Insert((struct List *)&function->instructions, (struct Node *)replacement, (struct Node *)node);
				Remove((struct Node *)node);
				FreeMemH(instruction->string);
				FreeMemH(instruction);
			}
		}
		else if (action == 3 && instruction)
		{
			Remove((struct Node *)node);
			FreeMemH(instruction->string);
			FreeMemH(instruction);
		}
		else if (action == 4 && selected > 0)
		{
			struct MinNode *prev = node->mln_Pred->mln_Pred;
			Remove((struct Node *)node);
			Insert((struct List *)&function->instructions, (struct Node *)node, (struct Node *)prev);
			--selected;
		}
		else if (action == 5 && instruction && selected + 1 < count)
		{
			struct MinNode *next = node->mln_Succ;
			Remove((struct Node *)node);
			Insert((struct List *)&function->instructions, (struct Node *)node, (struct Node *)next);
			++selected;
		}
		else
			continue;
		changed = TRUE;
	}
	return changed;
}

static BOOL set_bank_entry(IPCData *ipc,
						   Cfg_ButtonBank *bank,
						   struct BankRow row,
						   BOOL hotkeys,
						   BOOL adding,
						   BOOL *interrupted)
{
	char name[128], key[128], global[32];
	int kind = 0;
	Cfg_ButtonFunction *function = row.function;
	BOOL subitem = row.button && !(row.button->button.flags & BUTNF_TITLE) &&
				   !IsMinListEmpty(&row.button->function_list) &&
				   strncmp(entry_name((Cfg_ButtonFunction *)row.button->function_list.mlh_Head), "---", 3);
	int outcome = bank_entry_form(ipc,
								  adding ? "New Entry" : "Edit Entry",
								  hotkeys,
								  adding,
								  subitem,
								  row.button,
								  function,
								  name,
								  key,
								  global,
								  &kind);
	if (outcome == LINUX_DIALOG_INTERRUPTED)
		*interrupted = TRUE;
	if (outcome != 1)
		return FALSE;

	IX shortcut = {0};
	shortcut.ix_Code = 0xffff;
	if (!name[0] || (key[0] && ParseIX(key, &shortcut)))
	{
		const char *message =
			name[0] ? "Enter a key name with optional modifiers, such as Ctrl Alt R." : "Enter a name.";
		*interrupted = native_message(ipc, "Edit Entry", message) == LINUX_DIALOG_INTERRUPTED;
		return FALSE;
	}

	char *label = AllocMemH(bank->memory, strlen(name) + 1);
	if (!label)
		return FALSE;
	strcpy(label, name);
	Cfg_Button *button = row.button;
	if ((adding && kind != 2) || !button)
	{
		button = NewButtonWithFunc(bank->memory, name, FTYPE_LEFT_BUTTON);
		if (!button)
		{
			FreeMemH(label);
			return FALSE;
		}
		if (kind == 1 || (!hotkeys && IsListEmpty(&bank->buttons)))
			button->button.flags |= BUTNF_TITLE;
		else if (!hotkeys)
			button->button.flags |= BUTNF_ITEM;
		if (row.button && kind != 1)
			Insert(&bank->buttons, &button->node, &row.button->node);
		else
			AddTail(&bank->buttons, &button->node);
		++bank->window.rows;
		function = (Cfg_ButtonFunction *)button->function_list.mlh_Head;
	}
	else if ((adding && kind == 2) || !function)
	{
		function = NewButtonFunction(bank->memory, FTYPE_LEFT_BUTTON);
		if (!function)
		{
			FreeMemH(label);
			return FALSE;
		}
		AddTail((struct List *)&button->function_list, &function->node);
	}

	FreeMemH(function->label);
	FreeMemH(function->node.ln_Name);
	function->label = label;
	function->node.ln_Name = NULL;
	if (hotkeys)
	{
		if (atoi(global))
			button->button.flags |= BUTNF_GLOBAL;
		else
			button->button.flags &= ~BUTNF_GLOBAL;
	}
	if (!(button->button.flags & BUTNF_TITLE))
	{
		function->function.code = shortcut.ix_Code;
		function->function.qual = QualValid(shortcut.ix_Qualifier);
		function->function.qual_mask = shortcut.ix_QualMask;
		function->function.qual_same = shortcut.ix_QualSame;
		function->function.flags2 |= FUNCF2_VALID_IX;
		config_native_instructions(ipc, (Cfg_Function *)function, bank->memory, interrupted);
	}
	return TRUE;
}

static BOOL change_bank_row(Cfg_ButtonBank *bank, struct BankRow row, int action, BOOL hotkeys)
{
	Cfg_Button *button = row.button;
	if (!button)
		return FALSE;
	struct Node *node = &button->node;
	BOOL submenu = row.function && row.function->node.ln_Pred->ln_Pred;
	BOOL title = !hotkeys && (button->button.flags & BUTNF_TITLE);
	struct List *list = submenu ? (struct List *)&button->function_list : &bank->buttons;
	if (submenu)
		node = &row.function->node;

	if (action == BANK_REMOVE)
	{
		if (submenu)
		{
			Remove(node);
			FreeButtonFunction(row.function);
		}
		else
		{
			struct Node *next;
			do
			{
				next = node->ln_Succ;
				Remove(node);
				FreeButton((Cfg_Button *)node);
				--bank->window.rows;
				node = next;
			} while (title && node->ln_Succ && !(((Cfg_Button *)node)->button.flags & BUTNF_TITLE));
		}
		return TRUE;
	}
	if (action == BANK_DUPLICATE)
	{
		if (submenu)
		{
			Cfg_Button *copy = CopyButton(button, bank->memory, 0);
			if (!copy)
				return FALSE;
			struct Node *function = (struct Node *)copy->function_list.mlh_Head;
			for (struct Node *src = (struct Node *)button->function_list.mlh_Head; src != node; src = src->ln_Succ)
				function = function->ln_Succ;
			Remove(function);
			Insert(list, function, node);
			FreeButton(copy);
		}
		else
		{
			struct List copies;
			NewList(&copies);
			struct Node *copy_source = node;
			do
			{
				Cfg_Button *copy = CopyButton((Cfg_Button *)copy_source, bank->memory, 0);
				if (!copy)
				{
					while ((copy = (Cfg_Button *)RemHead(&copies)))
						FreeButton(copy);
					return FALSE;
				}
				AddTail(&copies, &copy->node);
				copy_source = copy_source->ln_Succ;
			} while (title && copy_source->ln_Succ && !(((Cfg_Button *)copy_source)->button.flags & BUTNF_TITLE));
			struct Node *after = copy_source->ln_Pred;
			struct Node *copy;
			while ((copy = RemHead(&copies)))
			{
				Insert(list, copy, after);
				after = copy;
				++bank->window.rows;
			}
		}
		return TRUE;
	}

	struct Node *after, *end = node->ln_Succ;
	if (title)
	{
		while (end->ln_Succ && !(((Cfg_Button *)end)->button.flags & BUTNF_TITLE))
			end = end->ln_Succ;
		if (action == BANK_UP)
		{
			after = node->ln_Pred;
			while (after->ln_Pred && !(((Cfg_Button *)after)->button.flags & BUTNF_TITLE))
				after = after->ln_Pred;
			if (!after->ln_Pred)
				return FALSE;
			after = after->ln_Pred;
		}
		else
		{
			if (!end->ln_Succ)
				return FALSE;
			after = end->ln_Succ;
			while (after->ln_Succ && !(((Cfg_Button *)after)->button.flags & BUTNF_TITLE))
				after = after->ln_Succ;
			after = after->ln_Pred;
		}
	}
	else
	{
		struct Node *neighbour = action == BANK_UP ? node->ln_Pred : node->ln_Succ;
		while (submenu && neighbour->ln_Pred && neighbour->ln_Pred->ln_Pred && neighbour->ln_Succ &&
			   !submenu_entry((Cfg_ButtonFunction *)neighbour))
			neighbour = action == BANK_UP ? neighbour->ln_Pred : neighbour->ln_Succ;
		if (!neighbour->ln_Pred || !neighbour->ln_Succ || (submenu && !neighbour->ln_Pred->ln_Pred) ||
			(!hotkeys && !submenu && (((Cfg_Button *)neighbour)->button.flags & BUTNF_TITLE)))
			return FALSE;
		after = action == BANK_UP ? neighbour->ln_Pred : neighbour;
	}

	while (node != end)
	{
		struct Node *next = node->ln_Succ;
		Remove(node);
		Insert(list, node, after);
		after = node;
		node = next;
	}
	return TRUE;
}

static int choose_bank_path(IPCData *ipc, const char *title, const char *initial, char *path, size_t capacity)
{
	const char *const buttons[] = {"_Cancel", "C_ontinue"};
	struct DialogField field = {
		.page = "", .label = "_File", .kind = DIALOG_FIELD_FILE, .maximum = capacity - 1, .text = initial};
	struct DialogForm form = {.title = title,
							  .buttons = buttons,
							  .fields = &field,
							  .field_count = 1,
							  .button_count = 2,
							  .default_button = 1,
							  .cancel_button = 0};
	char *const values[] = {path};
	const size_t capacities[] = {capacity};
	return linux_dialog_ipc_form(ipc, &form, values, capacities);
}

BOOL config_native_bank(IPCData *ipc,
						Cfg_ButtonBank *original,
						char *path,
						const char *title,
						BOOL hotkeys,
						IPTR *result)
{
	Cfg_ButtonBank *bank = original ? CopyButtonBank(original) : (path && path[0] ? OpenButtonBank(path) : NULL);
	// Restore goes back to a copy made now: the bank of the GUI that came in
	// may be freed meanwhile (a new environment, another change of the bank)
	Cfg_ButtonBank *restore = (bank && original) ? CopyButtonBank(original) : NULL;
	if (!bank && !original)
	{
		bank = NewButtonBank(0, 0);
		if (bank)
		{
			strlcpy(bank->window.name, title, sizeof(bank->window.name));
			bank->window.columns = 1;
		}
	}
	if (!bank)
		return FALSE;
	if (!bank->path[0] && path)
		strlcpy(bank->path, path, sizeof(bank->path));
	BOOL shown = FALSE, changed = FALSE, interrupted = FALSE;
	int selected = 0, retries = 0;
	*result = 0;
	while (!interrupted)
	{
		struct BankRow row = {0};
		int action;
		if (!choose_bank_row(ipc, bank, title, hotkeys, &selected, &action, &row))
			break;
		// A helper that did not show the list in time (a slow start) gets
		// two more tries before the edits are given up
		if (action == -1 && shown && ++retries < 3)
			continue;
		retries = 0;
		shown |= action >= 0 || action == LINUX_DIALOG_INTERRUPTED;
		if (action <= 0)
			break;
		if (action == BANK_OPEN || action == BANK_RESTORE)
		{
			Cfg_ButtonBank *replacement = NULL;
			if (action == BANK_RESTORE && restore)
				replacement = CopyButtonBank(restore);
			else if (action == BANK_OPEN)
			{
				char filename[256];
				int open = choose_bank_path(ipc, "Open Bank", bank->path, filename, sizeof(filename));
				interrupted = open == LINUX_DIALOG_INTERRUPTED;
				if (open == 1)
				{
					replacement = OpenButtonBank(filename);
					if (!replacement)
						interrupted =
							native_message(ipc, title, "The bank could not be opened.") == LINUX_DIALOG_INTERRUPTED;
				}
			}
			if (replacement)
			{
				CloseButtonBank(bank);
				bank = replacement;
				selected = 0;
				changed = FALSE;
			}
			continue;
		}
		if (action == BANK_USE || action == BANK_SAVE || action == BANK_SAVE_AS)
		{
			char destination[256];
			strlcpy(destination, bank->path, sizeof(destination));
			if (action == BANK_SAVE_AS || (action == BANK_SAVE && !destination[0]))
			{
				int save = choose_bank_path(ipc, "Save Bank As", bank->path, destination, sizeof(destination));
				interrupted = save == LINUX_DIALOG_INTERRUPTED;
				if (save != 1)
					continue;
			}
			if (action != BANK_USE && SaveButtonBank(bank, destination))
			{
				interrupted = native_message(ipc, title, "The bank could not be saved.") == LINUX_DIALOG_INTERRUPTED;
				continue;
			}
			if (changed && action == BANK_USE)
				bank->window.flags |= BTNWF_CHANGED;
			if (path)
				strcpy(path, bank->path);
			*result = (IPTR)bank;
			if (restore)
				CloseButtonBank(restore);
			return TRUE;
		}
		if (action == BANK_ADD || (action == BANK_EDIT && row.button))
			changed |= set_bank_entry(ipc, bank, row, hotkeys, action == BANK_ADD, &interrupted);
		else if (row.button)
			changed |= change_bank_row(bank, row, action, hotkeys);
	}
	CloseButtonBank(bank);
	if (restore)
		CloseButtonBank(restore);
	return shown;
}
