/* Directory Opus 5, AxRT (Linux) port. */
#include "dopus.h"
#include <dopus/linux_frames.h>
#include "linux_launch.h"
#include "linux_panels.h"
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"
#include "../Library/linux_filechooser_protocol.h"

static DialogHost *open_panel(const char *title,
							  const struct IBox *box,
							  int kind,
							  int columns,
							  int flags,
							  int font_pixels)
{
	char program[512], fonts[4];
	struct DialogPanel request = {
		.title = title,
		.kind = kind,
		.columns = columns,
		.flags = flags,
		.font_pixels = font_pixels,
		.left = box->Left,
		.top = box->Top,
		.width = box->Width,
		.height = box->Height,
		.latin2 = GetVar("dopus/LinuxFonts", fonts, sizeof(fonts), GVF_GLOBAL_ONLY) > 0 && fonts[0] == '1',
	};
	return linux_dialog_program(program, sizeof(program)) ? dialoghost_panel(program, &request) : NULL;
}

static void panel_geometry(struct IBox *box, const char *line)
{
	int left, top, width, height;

	if (sscanf(line, "%d %d %d %d", &left, &top, &width, &height) == 4 && left >= -32768 && left <= 32767 &&
		top >= -32768 && top <= 32767 && width > 0 && width <= 32767 && height > 0 && height <= 32767)
		*box = (struct IBox){left, top, width, height};
}

static Cfg_Button *bank_item(Buttons *buttons, int at)
{
	Cfg_Button *button;
	for (button = (Cfg_Button *)buttons->bank->buttons.lh_Head; button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
		if (at-- == 0)
			return button;
	return NULL;
}

static unsigned int bank_pen_rgb(struct ColorMap *map, UBYTE pen, unsigned int fallback)
{
	ULONG rgb[3];
	UWORD screen_pen = buttons_screen_pen(pen);

	if (!map || screen_pen >= map->Count)
		return fallback;
	GetRGB32(map, screen_pen, 1, rgb);
	return ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
}

static BOOL send_bank(Buttons *buttons, struct Screen *screen)
{
	Cfg_ButtonBank *bank = buttons->bank;
	struct ColorMap *map = screen ? screen->ViewPort.ColorMap : NULL;
	struct DialogPanelItem *items;
	int count = 0, index = 0;
	BOOL result = FALSE;

	GetSemaphore(&bank->lock, SEMF_SHARED, 0);
	for (Cfg_Button *button = (Cfg_Button *)bank->buttons.lh_Head; button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
		++count;
	items = calloc(count ? count : 1, sizeof(*items));
	if (items)
	{
		for (Cfg_Button *button = (Cfg_Button *)bank->buttons.lh_Head; button->node.ln_Succ;
			 button = (Cfg_Button *)button->node.ln_Succ, ++index)
		{
			Cfg_ButtonFunction *function = button_find_function(button, button->current, NULL);
			if (!function)
				function = button_find_function(button, FTYPE_RIGHT_BUTTON, NULL);
			if (!function)
				function = button_find_function(button, FTYPE_MID_BUTTON, NULL);
			if (!function)
				continue;
			items[index].foreground = bank_pen_rgb(map, button->button.fpen, 0x000000);
			items[index].background = bank_pen_rgb(map, button->button.bpen, 0xb0b0b0);
			items[index].button_colours = TRUE;
			items[index].label = function->label;
			if ((button->button.flags & BUTNF_GRAPHIC) && function->label)
			{
				char host[CHOOSER_PATH_BYTES];

				items[index].label = function->node.ln_Name;
				if (linux_host_path(function->label, host, sizeof(host)))
					items[index].file = strdup(host);
				items[index].icon = "application-x-executable";
			}
		}
		result = dialoghost_panel_items(buttons->native_window, items, count, 0);
		for (int i = 0; i < count; ++i)
			free((char *)items[i].file);
		free(items);
	}
	FreeSemaphore(&bank->lock);
	return result;
}

BOOL linux_bank_open(Buttons *buttons, struct Screen *screen)
{
	if (!linux_frames_on() || buttons->native_edit || buttons->flags & BUTTONF_TOOLBAR)
		return FALSE;

	struct IBox position = buttons->pos;
	if (screen && (buttons->flags & BUTTONF_UNDERMOUSE))
	{
		position.Left = screen->MouseX - (position.Width >> 1);
		position.Top = screen->MouseY - (position.Height >> 1);
	}
	buttons->native_timer = AllocTimer(UNIT_VBLANK, 0);
	if (!buttons->native_timer)
		return FALSE;
	buttons->native_window =
		open_panel(buttons->bank->window.name,
				   &position,
				   DIALOG_PANEL_BANK,
				   buttons->bank->window.columns,
				   (buttons->bank->window.flags & BTNWF_BORDERLESS) ? DIALOG_PANEL_FLAT_BUTTONS : 0,
				   buttons->font ? buttons->font->tf_YSize : buttons->bank->window.font_size);
	if (!buttons->native_window || !send_bank(buttons, screen ? screen : GUI->screen_pointer))
	{
		linux_bank_close(buttons);
		return FALSE;
	}
	buttons->pos = position;
	buttons->flags &= ~BUTTONF_UNDERMOUSE;
	StartTimer(buttons->native_timer, 0, 40000);
	return TRUE;
}

void linux_bank_geometry(Buttons *buttons)
{
	/* Geometry is updated by the bank task before it dispatches a panel
	   command. Callers saving or snapshotting use the same stored box. */
	if (buttons->native_window)
		buttons->bank->window.pos = buttons->pos;
}

void linux_bank_close(Buttons *buttons)
{
	dialoghost_stop(buttons->native_window);
	buttons->native_window = NULL;
	FreeTimer(buttons->native_timer);
	buttons->native_timer = NULL;
	FreeArgArray(buttons->native_drop);
	buttons->native_drop = NULL;
}

/* The bank after a change in its editor: its title and items again, or with
   reopen the panel opened again (columns, font and style of the buttons are
   the panel's own); not buttons_close(), which sends the editor away */
void linux_bank_update(Buttons *buttons, BOOL reopen)
{
	if (!buttons->native_window)
		return;
	if (reopen)
	{
		linux_bank_close(buttons);
		buttons_open(buttons, GUI->screen_pointer, BUTOPENF_REMAP);
		return;
	}
	dialoghost_panel_title(buttons->native_window, buttons->bank->window.name);
	send_bank(buttons, GUI->screen_pointer);
}

void linux_bank_restore(Buttons *buttons, BOOL visible)
{
	buttons->native_edit = FALSE;
	buttons->native_edit_pending = FALSE;
	if (visible)
	{
		// Release the editing window's remapped images before showing GTK.
		buttons_close(buttons, 0);
		buttons_open(buttons, GUI->screen_pointer, BUTOPENF_REMAP);
	}
}

static BOOL panel_dos_path(const char *host, char path[256])
{
	if (!chooser_path_fits(host, DIALOG_PANEL_PATH_BYTES, FALSE))
		return FALSE;
	lsprintf(path, "ROOT:%s", host + 1);
	return TRUE;
}

static void bank_drop_add(Buttons *buttons, int field, const char *host)
{
	char path[DIALOG_PANEL_PATH_BYTES];
	int at = field / DIALOG_DROP_STRIDE;

	if (field < 0 || !panel_dos_path(host, path))
		return;
	if (!buttons->native_drop)
	{
		/* Preserve the parent of the dropped name, including for links. */
		size_t length = (char *)FilePart(path) - path;
		memcpy(buttons->native_drop_dir, path, length);
		buttons->native_drop_dir[length] = 0;
		buttons->native_drop = NewArgArray();
		buttons->native_drop_at = at;
	}
	if (buttons->native_drop && at == buttons->native_drop_at)
	{
		struct ArgArrayEntry *entry = NewArgArrayEntry(buttons->native_drop, path);
		if (entry)
		{
			if (field & DIALOG_DROP_DIR)
				entry->ae_Flags |= AEF_DIR;
			if (field & DIALOG_DROP_LINK)
				entry->ae_Flags |= AEF_LINK;
			++buttons->native_drop->aa_Count;
		}
	}
}

static void bank_drop_run(Buttons *buttons)
{
	struct ArgArray *array = buttons->native_drop;
	buttons->native_drop = NULL;
	if (!array)
		return;

	Cfg_ButtonBank *bank = buttons->bank;
	GetSemaphore(&bank->lock, SEMF_SHARED, 0);
	Cfg_Button *button = bank_item(buttons, buttons->native_drop_at);
	Cfg_Function *function = button && array->aa_Count ? button_valid(button, button->current) : NULL;
	if (function)
		function_launch(
			FUNCTION_RUN_FUNCTION_EXTERNAL, function, 0, 0, 0, 0, buttons->native_drop_dir, NULL, array, 0, buttons);
	else
		FreeArgArray(array);
	FreeSemaphore(&bank->lock);
}

BOOL linux_bank_poll(Buttons *buttons)
{
	char line[CHOOSER_PATH_BYTES];
	int event, value;

	if (!buttons->native_window || !CheckTimer(buttons->native_timer))
		return FALSE;
	StartTimer(buttons->native_timer, 0, 40000);
	for (int i = 0; i < 128 && buttons->native_window; ++i)
	{
		event = dialoghost_read(buttons->native_window, 0, &value, line, sizeof(line));
		switch (event)
		{
		case DIALOGHOST_NONE:
			return FALSE;
		case DIALOGHOST_GEOMETRY:
			panel_geometry(&buttons->pos, line);
			break;
		case DIALOGHOST_GONE:
			linux_bank_close(buttons);
			buttons->native_edit = TRUE;
			return !buttons_open(buttons, GUI->screen_pointer, BUTOPENF_REMAP);
		case DIALOGHOST_FIELD:
			bank_drop_add(buttons, value, line);
			break;
		case DIALOGHOST_BUTTON:
			if (value >= 0 && buttons->editor)
			{
				// In the editor: the button chosen is selected and edited
				short columns = buttons->bank->window.columns > 0 ? buttons->bank->window.columns : 1;
				short col = (value / 4) % columns, row = (value / 4) / columns;
				buttons->editor_sel_col = col;
				buttons->editor_sel_row = row;
				IPC_Command(buttons->editor, BUTTONEDIT_SELECT_BUTTON, col, (APTR)(IPTR)row, 0, 0);
				IPC_Command(buttons->editor, BUTTONEDIT_EDIT_BUTTON, col, (APTR)(IPTR)row, 0, 0);
			}
			else if (value >= 0)
			{
				static const short types[] = {
					FTYPE_LEFT_BUTTON, FTYPE_RIGHT_BUTTON, FTYPE_MID_BUTTON, FTYPE_LEFT_BUTTON};
				Cfg_ButtonBank *bank = buttons->bank;
				GetSemaphore(&bank->lock, SEMF_SHARED, 0);
				Cfg_Button *button = bank_item(buttons, value / 4);
				short which = types[value % 4];
				if (button && value % 4 == DIALOG_PANEL_PRIMARY)
					which = button->current;
				BOOL valid = button && button_valid(button, which);
				if (valid)
					buttons_run_button(buttons, button, which);
				FreeSemaphore(&bank->lock);
				if (valid && bank->window.flags & BTNWF_AUTO_CLOSE)
					return buttons_check_change(buttons, TRUE);
				if (valid && bank->window.flags & BTNWF_AUTO_ICONIFY)
					buttons_do_function(buttons, MENU_ICONIFY_BUTTONS);
			}
			break;
		case DIALOGHOST_CODE:
			switch (value)
			{
			case DIALOG_PANEL_DROP:
				bank_drop_run(buttons);
				break;
			case DIALOG_PANEL_CLOSE:
				return buttons_check_change(buttons, TRUE);
			case DIALOG_PANEL_SAVE:
				buttons_do_function(buttons, MENU_SAVE_BUTTONS);
				break;
			case DIALOG_PANEL_SAVE_AS:
				buttons_do_function(buttons, MENU_SAVEAS_BUTTONS);
				break;
			case DIALOG_PANEL_ICONIFY:
				buttons_do_function(buttons, MENU_ICONIFY_BUTTONS);
				break;
			case DIALOG_PANEL_OPEN:
				buttons_new_bank(buttons, MENU_OPEN_BUTTONS_LOCAL, NULL);
				return FALSE;
			case DIALOG_PANEL_EDIT:
				buttons_edit_bank(buttons, -1, -1, NULL, NULL, TRUE);
				break;
			}
			break;
		}
	}
	return FALSE;
}

static BackdropObject *group_item(GroupData *group, int index)
{
	for (BackdropObject *object = (BackdropObject *)group->info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
		if (object->icon && index-- == 0)
			return object;
	return NULL;
}

static BOOL send_group(GroupData *group)
{
	struct DialogPanelItem *items;
	int count = 0, index = 0;
	BOOL result = FALSE;

	lock_listlock(&group->info->objects, FALSE);
	for (BackdropObject *object = (BackdropObject *)group->info->objects.list.lh_Head; object->node.ln_Succ;
		 object = (BackdropObject *)object->node.ln_Succ)
		count += object->icon != NULL;
	items = calloc(count ? count : 1, sizeof(*items));
	if (items)
	{
		for (BackdropObject *object = (BackdropObject *)group->info->objects.list.lh_Head; object->node.ln_Succ;
			 object = (BackdropObject *)object->node.ln_Succ)
		{
			if (!object->icon)
				continue;
			items[index].label = object->device_name;
			switch (object->icon->do_Type)
			{
			case WBDRAWER:
			case WBDISK:
				items[index].icon = "folder";
				break;
			case WBTOOL:
				items[index].icon = "application-x-executable";
				break;
			default:
				items[index].icon = "text-x-generic";
				break;
			}
			++index;
		}
		group->native_revision = (group->native_revision + 1) % DIALOG_PANEL_REVISION_LIMIT;
		result = dialoghost_panel_items(group->native_window, items, count, group->native_revision);
		free(items);
	}
	unlock_listlock(&group->info->objects);
	return result;
}

BOOL linux_group_open(GroupData *group)
{
	if (!linux_frames_on() || group->native_edit)
		return FALSE;
	group->native_window = open_panel(group->name, &group->dimensions, DIALOG_PANEL_GROUP, 0, FALSE, 0);
	if (!group->native_window)
		return FALSE;
	if (!send_group(group))
	{
		linux_group_close(group);
		return FALSE;
	}
	StartTimer(group->timer, 0, 40000);
	return TRUE;
}

void linux_group_close(GroupData *group)
{
	if (group->native_window)
	{
		StopTimer(group->timer);
		dialoghost_stop(group->native_window);
		group->native_window = NULL;
	}
}

void linux_group_changed(GroupData *group)
{
	if (group->native_window)
		group->native_dirty = TRUE;
}

static void group_snapshot(GroupData *group)
{
	char name[80];
	lsprintf(name, "DOpus5:Groups/%s", group->name);
	struct DiskObject *icon = GetDiskObject(name);
	if (icon)
	{
		BOOL saved = FALSE;
		if (icon->do_DrawerData)
		{
			*((struct IBox *)&icon->do_DrawerData->dd_NewWindow.LeftEdge) = group->dimensions;
			saved = WriteIcon(name, icon);
		}
		FreeDiskObject(icon);
		if (saved)
			return;
	}
	DisplayBeep(group->screen);
}

BOOL linux_group_poll(GroupData *group)
{
	char line[CHOOSER_PATH_BYTES];

	if (!group->native_window || !CheckTimer(group->timer))
		return FALSE;
	StartTimer(group->timer, 0, 40000);
	for (int i = 0; i < 128 && group->native_window; ++i)
	{
		int value;
		int event = dialoghost_read(group->native_window, 0, &value, line, sizeof(line));
		if (event == DIALOGHOST_NONE)
			break;
		switch (event)
		{
		case DIALOGHOST_GEOMETRY:
			panel_geometry(&group->dimensions, line);
			break;
		case DIALOGHOST_GONE:
			linux_group_close(group);
			group->native_edit = TRUE;
			return !backdrop_show_group(group);
		case DIALOGHOST_PATH: {
			char path[256];
			if (panel_dos_path(line, path))
			{
				lock_listlock(&group->info->objects, TRUE);
				backdrop_group_add_object(group->name, group->info, path, -1, -1);
				unlock_listlock(&group->info->objects);
				linux_group_changed(group);
			}
			break;
		}
		case DIALOGHOST_BUTTON:
			if (value >= 0 && value / 4U / DIALOG_PANEL_ITEM_LIMIT == group->native_revision)
			{
				BackdropObject *object = group_item(group, value / 4U % DIALOG_PANEL_ITEM_LIMIT);
				if (object && !group->native_dirty)
				{
					if (value % 4 == DIALOG_PANEL_SELECT)
						object->state = 1;
					else
						backdrop_object_open(group->info, object, 0, TRUE, 0, NULL);
				}
			}
			break;
		case DIALOGHOST_CODE:
			switch (value)
			{
			case DIALOG_PANEL_CLOSE:
				return TRUE;
			case DIALOG_PANEL_SNAPSHOT:
				group_snapshot(group);
				break;
			case DIALOG_PANEL_RESET_SELECTION:
				for (BackdropObject *obj = (BackdropObject *)group->info->objects.list.lh_Head; obj->node.ln_Succ;
					 obj = (BackdropObject *)obj->node.ln_Succ)
					obj->state = 0;
				break;
			case DIALOG_PANEL_REMOVE:
				backdrop_remove_group_objects(group, NULL);
				linux_group_changed(group);
				break;
			case DIALOG_PANEL_REFRESH:
				backdrop_free_list(group->info);
				backdrop_read_group_objects(group);
				linux_group_changed(group);
				break;
			case DIALOG_PANEL_EDIT:
				linux_group_close(group);
				group->native_edit = TRUE;
				return !backdrop_show_group(group);
			}
			break;
		}
	}
	if (group->native_dirty && group->native_window)
	{
		if (!send_group(group))
		{
			linux_group_close(group);
			group->native_edit = TRUE;
			return !backdrop_show_group(group);
		}
		group->native_dirty = FALSE;
	}
	return FALSE;
}
