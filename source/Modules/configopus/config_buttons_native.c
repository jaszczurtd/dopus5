/*

Directory Opus 5
AxRT (Linux) port: the Button Bank Editor and the Button Editor in GTK

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/* With the dialog helper, the Button Bank Editor and the Button Editor are
   GTK forms instead of Intuition windows. L_Config_Buttons() keeps its loop,
   in which the banks, the button editors and the main process talk to it as
   before; the form of the bank editor is read here between their messages,
   without waiting (linux_dialog_form_read()). A bank in GTK stays in GTK
   while it is edited: a button chosen in it is selected here and opens in
   the Button Editor. The Button Editor process shows its forms one after
   another (each button of a form ends it) and keeps its function editors
   as the window does. */

#include "config_lib.h"
#include "config_buttons.h"
#include "config_native.h"

#define ANSWER_SIZE 512
#define FORM_POLL_MICROS 50000

// The forms of the bank editor
enum { MODE_BUTTONS, MODE_SETTINGS };

// The buttons of the form of a bank's buttons
enum {
	BANK_CANCEL,
	BANK_USE,
	BANK_SAVE,
	BANK_EDIT,
	BANK_SETTINGS,
	BANK_ADD_COLUMN,
	BANK_INSERT_COLUMN,
	BANK_DELETE_COLUMN,
	BANK_ADD_ROW,
	BANK_INSERT_ROW,
	BANK_DELETE_ROW,
	BANK_COPY,
	BANK_CUT,
	BANK_PASTE,
	BANK_ERASE,
	BANK_BUTTONS
};

// The settings of a bank, the fields of its settings form
enum {
	SETTING_NAME,
	SETTING_FONT,
	SETTING_PICTURE,
	SETTING_BORDER,
	SETTING_DRAG,
	SETTING_BORDERLESS,
	SETTING_SIMPLE,
	SETTING_DOGEARS,
	SETTING_CLOSE,
	SETTING_ICONIFY,
	SETTING_POPUP,
	SETTINGS
};
enum { SETTINGS_CANCEL, SETTINGS_APPLY };

// The drag bar's choices, in the order of _buttons_dragbar_labels
#define DRAG_FLAGS (BTNWF_HORIZ | BTNWF_VERT | BTNWF_NONE | BTNWF_RIGHT_BELOW)
static const ULONG drag_flags[] =
	{0, BTNWF_HORIZ, BTNWF_VERT, BTNWF_HORIZ | BTNWF_RIGHT_BELOW, BTNWF_VERT | BTNWF_RIGHT_BELOW, BTNWF_NONE};
#define DRAG_CHOICES ((int)(sizeof(drag_flags) / sizeof(*drag_flags)))

struct ButtonsNative
{
	TimerHandle *timer;	 // wakes the loop to read the form
	DialogHost *dialog;	 // the form that is up, or NULL
	struct DialogFormRead read;
	int mode;			// MODE_*
	bank_node *bank;	// the bank of the form
	BOOL hidden;		// DOpus is hidden
	int selection;		// the row of the list of buttons
	BOOL edit_pending;	// Edit: the button's editor once the form is up again
	short edit_col, edit_row;
	int settings[SETTINGS];	 // the setting of each field of the settings form
	char answers[SETTINGS][ANSWER_SIZE];
	char title[96];
	char font[CONFIG_NATIVE_FONT_TEXT(sizeof(((CFG_BTNW *)0)->font_name))];
	char font_directory[DOPUS_PATH_SIZE], work[DOPUS_PATH_SIZE];
};

static void stop_form(struct ButtonsNative *native)
{
	dialoghost_stop(native->dialog);
	native->dialog = NULL;
}

static int drag_choice(ULONG flags)
{
	for (int choice = DRAG_CHOICES - 1; choice > 0; --choice)
		if ((flags & DRAG_FLAGS) == drag_flags[choice])
			return choice;
	return 0;
}

static ULONG with_flag(ULONG flags, ULONG flag, BOOL on)
{
	return on ? flags | flag : flags & ~flag;
}

// What a button shows for a function: a text button its label (else its
// name), an image button its name (else the image's file)
static const char *shown_label(Cfg_Button *button, Cfg_ButtonFunction *func)
{
	if (!func)
		return NULL;
	if (!(button->button.flags & BUTNF_GRAPHIC))
		return func->label && *func->label ? func->label : func->node.ln_Name;
	if (func->node.ln_Name && *func->node.ln_Name)
		return func->node.ln_Name;
	return func->label ? (const char *)FilePart(func->label) : NULL;
}

// The row of the list for a button: where it is and its label
static char *button_row(Cfg_Button *button, int index, int columns)
{
	const char *label = shown_label(
		button, (Cfg_ButtonFunction *)FindFunctionType((struct List *)&button->function_list, FTYPE_LEFT_BUTTON));
	size_t size = 48 + (label ? strlen(label) : 0);
	char *row;

	if ((row = malloc(size)))
		snprintf(row, size, "Row %d, column %d   %s", index / columns + 1, index % columns + 1, label ? label : "");
	return row;
}

static void free_rows(char **rows, int count)
{
	for (int i = 0; i < count; ++i)
		free(rows[i]);
	free(rows);
}

// The rows of the list of a bank's buttons (NULL without memory)
static char **bank_rows(Cfg_ButtonBank *bank, int *count)
{
	int columns = bank->window.columns > 0 ? bank->window.columns : 1, index = 0;
	char **rows;

	GetSemaphore(&bank->lock, SEMF_SHARED, 0);
	*count = Att_NodeCount((Att_List *)&bank->buttons);
	if ((rows = calloc(*count ? *count : 1, sizeof(*rows))))
	{
		for (Cfg_Button *button = (Cfg_Button *)bank->buttons.lh_Head; button->node.ln_Succ;
			 button = (Cfg_Button *)button->node.ln_Succ, ++index)
			if (!(rows[index] = button_row(button, index, columns)))
				break;

		// A list has a row; without buttons it says so
		if (!*count && (rows[0] = strdup("(No buttons)")))
			*count = index = 1;
		if (index < *count || !*count)
		{
			free_rows(rows, index);
			rows = NULL;
		}
	}
	FreeSemaphore(&bank->lock);
	return rows;
}

// The row of the button selected in the editor, if there is one
static void selection_from_editor(config_buttons_data *data, struct ButtonsNative *native)
{
	if (data->bank_node && data->select_col >= 0 && data->select_row >= 0)
		native->selection = data->select_row * data->bank_node->bank->window.columns + data->select_col;
}

static BOOL buttons_form(config_buttons_data *data, struct ButtonsNative *native)
{
	static const char *const labels[BANK_BUTTONS] = {"_Cancel",
													 "_Use",
													 "_Save",
													 "_Edit...",
													 "Ban_k settings...",
													 "Add co_lumn",
													 "I_nsert column",
													 "_Delete column",
													 "Add _row",
													 "Insert ro_w",
													 "Delete r_ow",
													 "Cop_y",
													 "Cu_t",
													 "_Paste",
													 "Er_ase"};
	Cfg_ButtonBank *bank = data->bank_node->bank;
	unsigned int inactive = 0;
	int count;
	char **rows = bank_rows(bank, &count);

	if (!rows)
		return FALSE;
	if (native->selection < 0 || native->selection >= count)
		native->selection = native->selection < 0 ? 0 : count - 1;

	// What the bank cannot do now
	if (bank->window.columns < 2)
		inactive |= 1U << BANK_DELETE_COLUMN;
	if (data->bank_node->toolbar)
		inactive |= (1U << BANK_ADD_ROW) | (1U << BANK_INSERT_ROW) | (1U << BANK_DELETE_ROW);
	else if (bank->window.rows < 2)
		inactive |= 1U << BANK_DELETE_ROW;
	if (IsListEmpty(&data->clip_list))
		inactive |= 1U << BANK_PASTE;

	snprintf(native->title, sizeof(native->title), "%s: %s", GetString(locale, MSG_BUTTONS_TITLE), bank->window.name);
	struct DialogField field = {.page = "",
								.label = "_Buttons",
								.kind = DIALOG_FIELD_LIST,
								.minimum = 0,
								.maximum = count - 1,
								.number = native->selection,
								.choices = (const char *const *)rows};
	struct DialogForm form = {.title = native->title,
							  .buttons = labels,
							  .fields = &field,
							  .field_count = 1,
							  .button_count = BANK_BUTTONS,
							  .default_button = BANK_EDIT,
							  .cancel_button = BANK_CANCEL,
							  .inactive_buttons = inactive};
	native->dialog = linux_dialog_form_start(&form, &native->read);
	free_rows(rows, count);
	return native->dialog != NULL;
}

static BOOL settings_form(config_buttons_data *data, struct ButtonsNative *native)
{
	static const char *const labels[] = {"_Cancel", "A_pply"};
	Cfg_ButtonBank *bank = data->bank_node->bank;
	ULONG flags = bank->window.flags;
	BOOL toolbar = data->bank_node->toolbar;
	const char *page = GetString(locale, MSG_BUTTONS_BANK_EDITING), *drags[DRAG_CHOICES];
	struct DialogField fields[SETTINGS];
	int count = 0;

	for (int choice = 0; choice < DRAG_CHOICES; ++choice)
		drags[choice] = GetString(locale, _buttons_dragbar_labels[choice]);

#define SETTING(which, ...)                                              \
	do                                                                   \
	{                                                                    \
		fields[count] = (struct DialogField){.page = page, __VA_ARGS__}; \
		native->settings[count++] = which;                               \
	} while (0)
#define CHECK(which, message, on) \
	SETTING(which, .label = GetString(locale, message), .kind = DIALOG_FIELD_CHECK, .maximum = 1, .number = (on) != 0)

	SETTING(SETTING_NAME,
			.label = GetString(locale, MSG_BUTTONS_NAME),
			.kind = DIALOG_FIELD_TEXT,
			.maximum = sizeof(bank->window.name) - 1,
			.text = bank->window.name);
	if (!(flags & BTNWF_GFX))
	{
		config_native_font_text(native->font, sizeof(native->font), bank->window.font_name, bank->window.font_size);
		SETTING(SETTING_FONT,
				.label = GetString(locale, MSG_BUTTONS_FONT),
				.kind = DIALOG_FIELD_FONT,
				.maximum = sizeof(native->font) - 1,
				.text = native->font);
	}
	SETTING(SETTING_PICTURE,
			.label = GetString(locale, MSG_BUTTONS_BACKPIC),
			.kind = DIALOG_FIELD_FILE,
			.maximum = sizeof(bank->backpic) - 1,
			.text = bank->backpic);

	// A toolbar has the window of its lister
	if (!toolbar)
	{
		int border = count + 1;

		CHECK(SETTING_BORDER, MSG_BUTTONS_BANK_BORDER, !(flags & BTNWF_NO_BORDER));
		SETTING(SETTING_DRAG,
				.label = "_Drag bar",
				.kind = DIALOG_FIELD_COMBO,
				.maximum = DRAG_CHOICES - 1,
				.number = drag_choice(flags),
				.choices = drags,
				.require_toggle = -border);
	}
	CHECK(SETTING_BORDERLESS, MSG_BUTTONS_BORDERLESS, flags & BTNWF_BORDERLESS);
	if (!toolbar)
	{
		CHECK(SETTING_SIMPLE, MSG_BUTTONS_SIMPLE_REFRESH, !(flags & BTNWF_SMART_REFRESH));
		CHECK(SETTING_DOGEARS, MSG_BUTTONS_NO_DOGEARS, flags & BTNWF_NO_DOGEARS);
		CHECK(SETTING_CLOSE, MSG_BUTTONS_AUTO_CLOSE, flags & BTNWF_AUTO_CLOSE);
		CHECK(SETTING_ICONIFY, MSG_BUTTONS_AUTO_ICONIFY, flags & BTNWF_AUTO_ICONIFY);
		CHECK(SETTING_POPUP, MSG_BUTTONS_ACTIVE_POPUPS, flags & BTNWF_ACTIVE_POPUP);
	}
#undef CHECK
#undef SETTING

	snprintf(native->title, sizeof(native->title), "Bank Settings: %s", bank->window.name);
	struct DialogForm form = {
		.title = native->title,
		.buttons = labels,
		.fields = fields,
		.field_count = count,
		.button_count = 2,
		.default_button = SETTINGS_APPLY,
		.cancel_button = SETTINGS_CANCEL,
		.font_directory = config_native_font_directory(
			native->font_directory, sizeof(native->font_directory), native->work, sizeof(native->work)),
	};
	native->dialog = linux_dialog_form_start(&form, &native->read);
	return native->dialog != NULL;
}

// The settings form's answers into the bank, which shows them
static void apply_settings(config_buttons_data *data, struct ButtonsNative *native, long *ret)
{
	bank_node *node = data->bank_node;
	Cfg_ButtonBank *bank = node->bank;
	ULONG old = bank->window.flags, flags = old, refresh = 0;
	BOOL title = FALSE, reopen = FALSE;
	char font[sizeof(bank->window.font_name)];
	unsigned int size;

	GetSemaphore(&bank->lock, SEMF_EXCLUSIVE, 0);
	for (int i = 0; i < native->read.fields; ++i)
	{
		char *answer = native->answers[i];
		BOOL on = atoi(answer) != 0;

		switch (native->settings[i])
		{
		case SETTING_NAME:
			if (strlen(answer) < sizeof(bank->window.name) && strcmp(answer, bank->window.name))
			{
				strcpy(bank->window.name, answer);
				title = TRUE;
			}
			break;
		case SETTING_FONT:
			// The field as it was shown changes nothing
			if (strcmp(answer, native->font) && config_native_font_read(answer, font, sizeof(font), &size) &&
				(strcmp(font, bank->window.font_name) || size != bank->window.font_size))
			{
				strcpy(bank->window.font_name, font);
				bank->window.font_size = (UBYTE)size;
				refresh |= BUTREFRESH_FONT;
			}
			break;
		case SETTING_PICTURE:
			if (strlen(answer) < sizeof(bank->backpic) && strcmp(answer, bank->backpic))
			{
				strcpy(bank->backpic, answer);
				reopen = TRUE;
			}
			break;
		case SETTING_BORDER:
			flags = with_flag(flags, BTNWF_NO_BORDER, !on);
			break;
		case SETTING_DRAG: {
			int choice = atoi(answer);
			if (choice >= 0 && choice < DRAG_CHOICES)
				flags = (flags & ~DRAG_FLAGS) | drag_flags[choice];
			break;
		}
		case SETTING_BORDERLESS:
			flags = with_flag(flags, BTNWF_BORDERLESS, on);
			break;
		case SETTING_SIMPLE:
			flags = with_flag(flags, BTNWF_SMART_REFRESH, !on);
			break;
		case SETTING_DOGEARS:
			flags = with_flag(flags, BTNWF_NO_DOGEARS, on);
			break;
		case SETTING_CLOSE:
			flags = with_flag(flags, BTNWF_AUTO_CLOSE, on);
			break;
		case SETTING_ICONIFY:
			flags = with_flag(flags, BTNWF_AUTO_ICONIFY, on);
			break;
		case SETTING_POPUP:
			flags = with_flag(flags, BTNWF_ACTIVE_POPUP, on);
			break;
		}
	}

	// Auto close and auto iconify exclude each other: the one turned on now stays
	if ((flags & BTNWF_AUTO_CLOSE) && (flags & BTNWF_AUTO_ICONIFY))
		flags &= (old & BTNWF_AUTO_CLOSE) ? ~BTNWF_AUTO_CLOSE : ~BTNWF_AUTO_ICONIFY;
	bank->window.flags = flags;
	FreeSemaphore(&bank->lock);

	// The bank shows them as its window did for each gadget
	if ((old ^ flags) & (BTNWF_NO_BORDER | BTNWF_BORDERLESS | BTNWF_SMART_REFRESH))
		reopen = TRUE;
	if ((old ^ flags) & DRAG_FLAGS)
		refresh |= BUTREFRESH_RESIZE;
	if (reopen)
		IPC_Command(node->button_ipc, BUTTONEDIT_REOPEN, 0, 0, 0, REPLY_NO_PORT);
	else if (refresh || title)
		_config_buttons_refresh(data, node, refresh);
	if ((old ^ flags) & BTNWF_NO_DOGEARS)
		IPC_Command(node->button_ipc, BUTTONEDIT_REDRAW, 0, 0, 0, 0);
	if (title || refresh || reopen || old != flags)
	{
		*ret = CONFIG_CHANGE_BUTTONS;
		data->change = 1;
	}
}

// The newest button of the clipboard in place of a button of the bank
static BOOL paste_button(config_buttons_data *data, short col, short row)
{
	Cfg_Button *button;

	if (IsListEmpty(&data->clip_list) || !(button = _config_buttons_get_button(data, col, row)))
		return FALSE;
	_config_buttons_fake_return(data, button, (Cfg_Button *)data->clip_list.lh_TailPred);
	return TRUE;
}

// A button of the form of a bank's buttons; TRUE when the editor ends
static BOOL bank_action(config_buttons_data *data,
						struct ButtonsNative *native,
						int action,
						short *undo_flag,
						short *save_flag,
						long *ret)
{
	bank_node *node = data->bank_node;
	short columns, col = 0, row = 0;
	BOOL changed = FALSE;
	int index;

	if (action == BANK_USE)
		return TRUE;
	if (action == BANK_SAVE)
	{
		*save_flag = 1;
		return TRUE;
	}
	if (action < BANK_EDIT)
	{
		*undo_flag = 1;
		return TRUE;
	}

	// The bank went meanwhile, or this is the notice without one
	if (!node || node != native->bank)
		return FALSE;

	// The button selected in the list is the editor's selection; adding
	// and the settings need none
	columns = node->bank->window.columns > 0 ? node->bank->window.columns : 1;
	index = atoi(native->answers[0]);
	if (index >= 0 && index < columns * node->bank->window.rows)
	{
		native->selection = index;
		col = index % columns;
		row = index / columns;
		data->select_col = col;
		data->select_row = row;
		IPC_Command(node->button_ipc, BUTTONEDIT_SET_SELECTION, col, (APTR)(IPTR)row, 0, REPLY_NO_PORT);
		_config_buttons_flash(data, 1);
	}
	else if (action != BANK_SETTINGS && action != BANK_ADD_COLUMN && action != BANK_ADD_ROW)
		return FALSE;

	switch (action)
	{
	case BANK_EDIT:
		native->edit_pending = TRUE;
		native->edit_col = col;
		native->edit_row = row;
		break;
	case BANK_SETTINGS:
		native->mode = MODE_SETTINGS;
		break;
	case BANK_ADD_COLUMN:
		changed = _config_buttons_columns_add(data, -1);
		break;
	case BANK_INSERT_COLUMN:
		changed = _config_buttons_columns_add(data, col);
		break;
	case BANK_DELETE_COLUMN:
		changed = columns > 1 && _config_buttons_delete_column(data, col);
		break;
	case BANK_ADD_ROW:
		changed = !node->toolbar && _config_buttons_rows_add(data, -1);
		break;
	case BANK_INSERT_ROW:
		changed = !node->toolbar && _config_buttons_rows_add(data, row);
		break;
	case BANK_DELETE_ROW:
		changed = !node->toolbar && node->bank->window.rows > 1 && _config_buttons_delete_row(data, row);
		break;
	case BANK_COPY:
		_config_buttons_clip_selected(data, GAD_BUTTONS_COPY);
		break;
	case BANK_CUT:
	case BANK_ERASE:
		_config_buttons_clip_selected(data, action == BANK_CUT ? GAD_BUTTONS_CUT : GAD_BUTTONS_ERASE);
		changed = TRUE;
		break;
	case BANK_PASTE:
		changed = paste_button(data, col, row);
		break;
	}
	if (changed)
	{
		*ret = CONFIG_CHANGE_BUTTONS;
		data->change = 1;
	}
	selection_from_editor(data, native);
	return FALSE;
}

// The next form: of the bank now edited, or the notice that there is none
static BOOL open_form(config_buttons_data *data, struct ButtonsNative *native)
{
	native->bank = data->bank_node;
	if (native->bank)
		return native->mode == MODE_SETTINGS ? settings_form(data, native) : buttons_form(data, native);

	static const char *const labels[] = {"_Cancel", "_Use", "_Save"};
	struct DialogForm form = {.title = GetString(locale, MSG_BUTTONS_TITLE),
							  .message =
								  "No button bank is being edited.\n"
								  "Choose Edit in the menu of a button bank to edit it here.",
							  .buttons = labels,
							  .button_count = 3,
							  .default_button = BANK_USE,
							  .cancel_button = BANK_CANCEL};
	native->mode = MODE_BUTTONS;
	native->dialog = linux_dialog_form_start(&form, &native->read);
	return native->dialog != NULL;
}

BOOL config_buttons_native_start(config_buttons_data *data)
{
	char program[512];
	struct ButtonsNative *native;

	if (!linux_dialog_program(program, sizeof(program)) || !(native = AllocVec(sizeof(*native), MEMF_CLEAR)))
		return FALSE;
	if (!(native->timer = AllocTimer(UNIT_VBLANK, 0)))
	{
		FreeVec(native);
		return FALSE;
	}
	data->native = native;
	return TRUE;
}

void config_buttons_native_end(config_buttons_data *data)
{
	struct ButtonsNative *native = data->native;

	if (!native)
		return;
	stop_form(native);
	FreeTimer(native->timer);
	FreeVec(native);
	data->native = NULL;
}

ULONG config_buttons_native_signals(config_buttons_data *data)
{
	struct ButtonsNative *native = data->native;

	if (!native || !native->dialog)
		return 0;
	if (CheckTimer(native->timer) || !TimerActive(native->timer))
		StartTimer(native->timer, 0, FORM_POLL_MICROS);
	return 1UL << native->timer->port->mp_SigBit;
}

void config_buttons_native_show(config_buttons_data *data, BOOL show)
{
	struct ButtonsNative *native = data->native;

	if (!native)
		return;
	native->hidden = !show;
	if (native->dialog)
	{
		if (show)
			dialoghost_activate(native->dialog);
		else
			dialoghost_hide(native->dialog);
	}

	// The button editors of the banks as well
	for (bank_node *bank = (bank_node *)data->bank_list.lh_Head; bank->node.ln_Succ;
		 bank = (bank_node *)bank->node.ln_Succ)
		IPC_ListCommand(&bank->proc_list, show ? IPC_SHOW : IPC_HIDE, 0, 0, 0);
}

void config_buttons_native_activate(config_buttons_data *data)
{
	if (data->native && data->native->dialog)
		dialoghost_activate(data->native->dialog);
}

void config_buttons_native_changed(config_buttons_data *data)
{
	struct ButtonsNative *native = data->native;
	int count;
	char **rows;

	if (!native)
		return;
	selection_from_editor(data, native);

	// Another bank: its own form
	if (native->bank != data->bank_node)
	{
		stop_form(native);
		native->mode = MODE_BUTTONS;
		native->edit_pending = FALSE;
		return;
	}
	if (!native->dialog)
		return;

	// The same bank: its buttons and the selection in the list that is up
	if (native->mode != MODE_BUTTONS || !native->bank || !(rows = bank_rows(native->bank->bank, &count)))
		return;
	for (int i = 0; i < count; ++i)
		dialoghost_list_append(native->dialog, rows[i], i == 0);
	if (native->selection < count)
		dialoghost_list_select(native->dialog, native->selection);
	free_rows(rows, count);
}

BOOL config_buttons_native_turn(config_buttons_data *data, short *undo_flag, short *save_flag, long *ret)
{
	struct ButtonsNative *native = data->native;

	if (!native)
		return FALSE;
	if (native->dialog)
	{
		char *values[SETTINGS];
		size_t capacities[SETTINGS];

		for (int i = 0; i < SETTINGS; ++i)
		{
			values[i] = native->answers[i];
			capacities[i] = sizeof(native->answers[i]);
		}
		int answer = linux_dialog_form_read(native->dialog, &native->read, values, capacities, 0);

		if (answer == LINUX_DIALOG_CONTINUE)
		{
			// The Button Editor after the form of the bank is up again, so
			// that it comes on top of it
			if (native->edit_pending && native->read.shown)
			{
				native->edit_pending = FALSE;
				if (native->bank && native->bank == data->bank_node)
					_config_buttons_edit_button(data, native->edit_col, native->edit_row);
			}
			return FALSE;
		}
		stop_form(native);

		// Settings go back to the buttons of the bank
		if (native->mode == MODE_SETTINGS)
		{
			if (answer == SETTINGS_APPLY && native->bank && native->bank == data->bank_node)
				apply_settings(data, native, ret);
			native->mode = MODE_BUTTONS;
		}
		else if (bank_action(data, native, answer, undo_flag, save_flag, ret))
			return TRUE;
	}

	// The next form; without the helper the editor ends as when it is closed
	if (!native->hidden && !native->dialog && !open_form(data, native))
	{
		*undo_flag = 1;
		return TRUE;
	}
	return FALSE;
}

/* The Button Editor */

enum {
	EDITOR_CANCEL,
	EDITOR_USE,
	EDITOR_EDIT,
	EDITOR_FUNCTION,
	EDITOR_ADD,
	EDITOR_REMOVE,
	EDITOR_COLOURS,
	EDITOR_BUTTONS
};
enum { LABEL_CANCEL, LABEL_APPLY, LABEL_FUNCTION };
enum { COLOURS_CANCEL, COLOURS_APPLY };

struct EditorPoll
{
	ButtonEdData *data;
	IPCData *ipc;
	int quit;  // IPC_QUIT that keeps the edits (1) or not (-1)
};

// The process's messages while a form is up (dialog), or after the last
static int poll_button_editor(DialogHost *dialog, void *arg)
{
	struct EditorPoll *poll = arg;
	ButtonEdData *data = poll->data;
	IPCMessage *msg;
	int result = LINUX_DIALOG_CONTINUE;

	while ((msg = (IPCMessage *)GetMsg(poll->ipc->command_port)))
	{
		switch (msg->command)
		{
		case IPC_QUIT:
		case IPC_ABORT:
			poll->quit = msg->command == IPC_QUIT && msg->flags ? 1 : -1;
			result = LINUX_DIALOG_INTERRUPTED;
			break;
		case IPC_HIDE:
			IPC_ListCommand(&data->proc_list, IPC_HIDE, 0, 0, 0);
			if (dialog)
				dialoghost_hide(dialog);
			break;
		case IPC_SHOW:
			IPC_ListCommand(&data->proc_list, IPC_SHOW, 0, 0, 0);
			if (dialog)
				dialoghost_activate(dialog);
			break;
		case IPC_ACTIVATE:
			if (dialog)
				dialoghost_activate(dialog);
			break;
		case IPC_GOODBYE:
			buttoned_editor_gone(data, (IPCData *)msg->data);
			break;
		case FUNCTIONEDIT_RETURN:
			if (_button_editor_receive_edit(data, (FunctionReturn *)msg->data))
				data->change = 1;
			break;

		// A button from the clipboard has no place to land in the form
		case BUTTONEDIT_CLIP_BUTTON:
			FreeButton((Cfg_Button *)msg->data);
			break;
		}
		IPC_Reply(msg);
	}
	return result;
}

static int editor_run(struct EditorPoll *poll, struct DialogForm *form, char *const values[], const size_t capacities[])
{
	return linux_dialog_form_loop(form, values, capacities, poll_button_editor, poll);
}

// The functions of the button: Left, Right, Middle and the more of its list
static char **function_rows(ButtonEdData *data, int *count)
{
	Att_Node *node;
	int index = 0;
	char **rows;

	*count = Att_NodeCount(data->func_list);
	if (!(rows = calloc(*count ? *count : 1, sizeof(*rows))))
		return NULL;
	for (node = (Att_Node *)data->func_list->list.lh_Head; node->node.ln_Succ;
		 node = (Att_Node *)node->node.ln_Succ, ++index)
	{
		const char *label =
			node->data <= FTYPE_MID_BUTTON ? shown_label(data->button, buttoned_find_function(data, index)) : NULL;
		size_t size = strlen(node->node.ln_Name ? node->node.ln_Name : "") + (label ? strlen(label) : 0) + 4;
		if (!(rows[index] = malloc(size)))
		{
			free_rows(rows, index);
			return NULL;
		}
		snprintf(rows[index],
				 size,
				 "%s%s%s",
				 node->node.ln_Name ? node->node.ln_Name : "",
				 label && *label ? ":  " : "",
				 label ? label : "");
	}
	return rows;
}

static int editor_form(ButtonEdData *data, struct EditorPoll *poll, int *selected)
{
	static const char *const labels[EDITOR_BUTTONS] = {
		"_Cancel", "_Use", "_Edit...", "Edit _function...", "_Add", "_Remove", "C_olours..."};
	unsigned int inactive = 0;
	char answer[16];
	char *const values[] = {answer};
	const size_t capacities[] = {sizeof(answer)};
	int count, result;
	char **rows = function_rows(data, &count);

	if (!rows)
		return -1;
	if (data->startup->flags & BUTTONEDF_NO_ADD)
		inactive |= 1U << EDITOR_ADD;
	if (data->startup->palette_data.flags & PBF_NO_EDIT)
		inactive |= 1U << EDITOR_COLOURS;
	struct DialogField field = {.page = "",
								.label = "Fu_nctions",
								.kind = DIALOG_FIELD_LIST,
								.minimum = 0,
								.maximum = count - 1,
								.number = data->which < count ? data->which : 0,
								.choices = (const char *const *)rows};
	struct DialogForm form = {.title = GetString(locale, MSG_BUTTONED_TITLE),
							  .buttons = labels,
							  .fields = &field,
							  .field_count = 1,
							  .button_count = EDITOR_BUTTONS,
							  .default_button = EDITOR_EDIT,
							  .cancel_button = EDITOR_CANCEL,
							  .inactive_buttons = inactive};
	result = editor_run(poll, &form, values, capacities);
	// Closing the window can return Cancel without any field values.
	if (result > EDITOR_USE)
		*selected = atoi(answer);
	free_rows(rows, count);
	return result;
}

// The name and the label (or image) of the function edited, as the window
// keeps them: a blank name takes the label, a text button's blank label the name
static void set_label(ButtonEdData *data, char *name, char *label)
{
	BOOL graphic = (data->button->button.flags & BUTNF_GRAPHIC) != 0;
	Cfg_ButtonFunction *func;
	Att_Node *node;

	if (!(func = buttoned_find_function(data, data->which)))
	{
		if (!(func = NewButtonFunction(0, data->which)))
			return;
		AddTail((struct List *)&data->button->function_list, (struct Node *)func);
	}
	if (!*name)
		name = label;
	if (!*label && !graphic)
		label = name;
	buttoned_copy_string(data, name, &func->node.ln_Name);
	buttoned_copy_string(data, label, &func->label);
	if (graphic)
	{
		CloseImage(func->image);
		func->image = func->label ? OpenImage(func->label, 0) : NULL;
	}
	if (func->function.func_type == FTYPE_LIST && (node = Att_FindNode(data->func_list, data->which)))
		Att_ChangeNodeName(node, func->node.ln_Name ? func->node.ln_Name : "");
	data->change = 1;
}

static int label_form(ButtonEdData *data, struct EditorPoll *poll)
{
	static const char *const labels[] = {"_Cancel", "_Apply", "Edit _function..."};
	BOOL graphic = (data->button->button.flags & BUTNF_GRAPHIC) != 0;
	Cfg_ButtonFunction *func = buttoned_find_function(data, data->which);
	Att_Node *node = Att_FindNode(data->func_list, data->which);
	char name[256], label[256];
	char *const values[] = {name, label};
	const size_t capacities[] = {sizeof(name), sizeof(label)};
	struct DialogField fields[] = {
		{.page = "",
		 .label = GetString(locale, MSG_BUTTONED_NAME),
		 .kind = DIALOG_FIELD_TEXT,
		 .maximum = sizeof(name) - 1,
		 .text = func && func->node.ln_Name ? func->node.ln_Name : ""},
		{.page = "",
		 .label = GetString(locale, graphic ? MSG_BUTTONED_IMAGE : MSG_BUTTONED_LABEL),
		 .kind = graphic ? DIALOG_FIELD_FILE : DIALOG_FIELD_TEXT,
		 .maximum = sizeof(label) - 1,
		 .text = func && func->label ? func->label : ""},
	};
	struct DialogForm form = {.title = node && node->node.ln_Name ? node->node.ln_Name : "",
							  .buttons = labels,
							  .fields = fields,
							  .field_count = 2,
							  .button_count = 3,
							  .default_button = LABEL_APPLY,
							  .cancel_button = LABEL_CANCEL};
	int result = editor_run(poll, &form, values, capacities);

	if (result == LABEL_APPLY || result == LABEL_FUNCTION)
		set_label(data, name, label);
	return result;
}

// Pens as the palette gadgets number them: 4-7 are the screen's last four
static int pen_index(int pen)
{
	return pen >= 252 ? pen - 248 : pen >= 4 ? pen + 4 : pen;
}

static int pen_value(int index)
{
	return index >= 4 && index < 8 ? index + 248 : index > 7 ? index - 4 : index;
}

static int colours_form(ButtonEdData *data, struct EditorPoll *poll)
{
	static const char *const labels[] = {"_Cancel", "_Apply"};
	int last = 7 + data->startup->palette_data.screen_data.pen_count, count = 0, result;
	int pens[2] = {pen_index(data->button->button.fpen), pen_index(data->button->button.bpen)};
	char answers[2][16];
	char *const values[] = {answers[0], answers[1]};
	const size_t capacities[] = {sizeof(answers[0]), sizeof(answers[1])};
	struct DialogField fields[2];
	BOOL foreground = !(data->startup->palette_data.flags & PBF_NO_FG);

	for (int i = 0; i < 2; ++i)
	{
		if (pens[i] > last)
			pens[i] = last;
		if (!i && !foreground)
			continue;
		fields[count++] =
			(struct DialogField){.page = "",
								 .label = GetString(locale, i ? MSG_PALETTE_BACKGROUND : MSG_PALETTE_FOREGROUND),
								 .kind = DIALOG_FIELD_NUMBER,
								 .minimum = 0,
								 .maximum = last,
								 .number = pens[i]};
	}
	struct DialogForm form = {.title = GetString(locale, MSG_BUTTONED_PALETTE),
							  .buttons = labels,
							  .fields = fields,
							  .field_count = count,
							  .button_count = 2,
							  .default_button = COLOURS_APPLY,
							  .cancel_button = COLOURS_CANCEL};
	if ((result = editor_run(poll, &form, values, capacities)) == COLOURS_APPLY)
	{
		int answer = 0;
		if (foreground)
			data->button->button.fpen = pen_value(atoi(answers[answer++]));
		data->button->button.bpen = pen_value(atoi(answers[answer]));
		data->change = 1;
	}
	return result;
}

// The function editors end with the button editor: their edits come back
// when it keeps its own
static void wait_function_editors(ButtonEdData *data, IPCData *ipc, BOOL success)
{
	struct EditorPoll poll = {data, ipc, 0};

	if (IsListLockEmpty(&data->proc_list))
		return;
	IPC_ListQuit(&data->proc_list, 0, success, FALSE);
	while (!IsListLockEmpty(&data->proc_list))
	{
		poll_button_editor(NULL, &poll);
		Delay(1);
	}
	poll_button_editor(NULL, &poll);
}

int button_editor_native(ButtonEdData *data, IPCData *ipc)
{
	struct EditorPoll poll = {data, ipc, 0};
	BOOL shown = FALSE, success = FALSE;

	for (;;)
	{
		int selected = -1, action = editor_form(data, &poll, &selected);

		// Without the dialog helper the window edits the button
		if (action == -1 && !shown)
			return -1;
		shown = TRUE;
		if (action < 0 || action == EDITOR_CANCEL || action == EDITOR_USE)
		{
			success = action == EDITOR_USE || (action == LINUX_DIALOG_INTERRUPTED && poll.quit > 0);
			break;
		}
		if (selected >= 0 && selected < Att_NodeCount(data->func_list))
			data->which = selected;
		if (action == EDITOR_EDIT || action == EDITOR_COLOURS)
		{
			int answer = action == EDITOR_EDIT ? label_form(data, &poll) : colours_form(data, &poll);

			if (answer == LINUX_DIALOG_INTERRUPTED)
			{
				success = poll.quit > 0;
				break;
			}
			if (action == EDITOR_EDIT && answer == LABEL_FUNCTION)
				action = EDITOR_FUNCTION;
		}
		if (action == EDITOR_FUNCTION)
			_button_editor_edit_function(data);
		else if (action == EDITOR_ADD && !(data->startup->flags & BUTTONEDF_NO_ADD))
			buttoned_add_function(data);
		else if (action == EDITOR_REMOVE)
			buttoned_del_function(data);
	}
	wait_function_editors(data, ipc, success);
	return success;
}
