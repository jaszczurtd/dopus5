/*
Directory Opus 5
AxRT (Linux) port: Information for Workbench icons

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#include "icon.h"
#include "icon_amiga_linux.h"
#include "icon_info_host.h"
#include "icon_metadata_host.h"
#include "../../Library/linux_dialog_tooltypes.h"
#include "../../Library/linux_dialog.h"
#include <dopus/linux_mounts.h>
#include <dopus/linux_frames.h>

struct IconEditor
{
	struct DiskObject *icon;
	struct DialogField fields[ICONFORM_COUNT];
	struct IconMetadata change;
	char name[ICONHOST_PATH], file[ICONHOST_PATH], host[ICONHOST_PATH], path[ICONHOST_PATH];
	char title[512], program[512], value[ICONHOST_PATH], number[3][64], date[40];
	UBYTE *images[2];
	BOOL found, comment_changed;
	ULONG protection;
	char comment[80], tool[256];
	char **tools;
	int count, received;
};

static const char *caption(int id)
{
	return GetString(locale, id);
}

static void check_field(struct DialogField *field, const char *label, BOOL active, BOOL editable)
{
	*field = (struct DialogField){.page = "",
								  .label = label,
								  .kind = DIALOG_FIELD_CHECK,
								  .maximum = 1,
								  .number = active != 0,
								  .text_options = editable ? 0 : DIALOG_TEXT_READ_ONLY};
}

static void protection_fields(struct IconEditor *edit, icon_data *data)
{
	struct DialogField *fields = edit->fields;
	ULONG flags = GetIconFlags(edit->icon);
	BOOL border = (flags & ICONF_BORDER_ON) || !(GetLibraryFlags() & LIBDF_BORDERS_OFF);
	BOOL can_set_flags = !iconhost_is_png(edit->host);
	check_field(fields + ICONFORM_BORDER, "Icon _border", !(flags & ICONF_BORDER_OFF) && border, can_set_flags);
	check_field(fields + ICONFORM_LABEL, "Icon _label", !(flags & ICONF_NO_LABEL), can_set_flags);
	edit->protection = data->fib.fib_Protection;
	for (int bit = 0; bit < 6; ++bit)
	{
		BOOL set = (edit->protection & protect_lookup[bit]) != 0;
		check_field(fields + ICONFORM_SCRIPT + bit, caption(MSG_ICON_SCRIPT + bit), bit < 2 ? set : !set, edit->found);
	}
}

static void file_fields(struct IconEditor *edit, icon_data *data)
{
	struct DialogField *fields = edit->fields;
	if (data->icon_type == WBTOOL || data->icon_type == WBPROJECT)
	{
		if (edit->found)
		{
			UQUAD size = GETFIBSIZE(&data->fib);
			Itoa(data->fib.fib_NumBlocks, edit->number[0], data->decimal_sep);
			ItoaU64(&size, edit->number[1], sizeof(edit->number[1]), data->decimal_sep);
		}
		native_text(fields + ICONFORM_BLOCKS, caption(MSG_BLOCKS), edit->found ? edit->number[0] : "---");
		native_text(fields + ICONFORM_BYTES, caption(MSG_BYTES), edit->found ? edit->number[1] : "---");
		snprintf(edit->number[2],
				 sizeof(edit->number[2]),
				 "%lu",
				 (unsigned long)(edit->icon->do_StackSize ? edit->icon->do_StackSize : STACK_DEFAULT));
		fields[ICONFORM_STACK] = (struct DialogField){.page = "",
													  .label = caption(MSG_STACK),
													  .kind = DIALOG_FIELD_TEXT,
													  .maximum = 10,
													  .text = edit->number[2],
													  .text_options = DIALOG_TEXT_INTEGER};
	}
	snprintf(edit->date, sizeof(edit->date), "%s%s%s", data->datebuf, data->timebuf[0] ? " " : "", data->timebuf);
	native_text(fields + ICONFORM_DATE, caption(MSG_LAST_CHANGED), edit->date);
	native_text(fields + ICONFORM_LOCATION, caption(MSG_LOCATION), edit->path);
	fields[ICONFORM_COMMENT] = (struct DialogField){.page = "",
													.label = caption(MSG_COMMENT),
													.kind = DIALOG_FIELD_TEXT,
													.text = data->fib.fib_Comment,
													.maximum = sizeof(edit->comment) - 1,
													.text_options = edit->found ? 0 : DIALOG_TEXT_READ_ONLY};
}

static void disk_fields(struct IconEditor *edit, icon_data *data)
{
	const int names[] = {MSG_SIZE, MSG_USED, MSG_FREE};
	const UQUAD bytes = data->info.id_BytesPerBlock;
	UQUAD total = bytes * data->info.id_NumBlocks, used = bytes * data->info.id_NumBlocksUsed;
	UQUAD sizes[] = {total, used, total - used};
	for (int i = 0; i < 3; ++i)
	{
		BytesToString64(&sizes[i], edit->number[i], sizeof(edit->number[i]), 1, data->decimal_sep);
		native_text(edit->fields + ICONFORM_BLOCKS + i, caption(names[i]), edit->number[i]);
	}
	native_text(
		edit->fields + ICONFORM_FILESYSTEM, caption(MSG_FILE_SYSTEM), *data->linux_fstype ? data->linux_fstype : "---");
	native_text(edit->fields + ICONFORM_STATUS,
				caption(MSG_VOLUME_IS),
				caption(data->info.id_DiskState == ID_WRITE_PROTECTED ? MSG_WRITE_PROTECTED : MSG_READ_WRITE));
	if (data->linux_created[0])
		native_text(edit->fields + ICONFORM_DATE, caption(MSG_CREATED), data->linux_created);
}

// Native planar images use big-endian words, with a plane for each bit
// of the pen. The Workbench screen supplies the colours.
static unsigned int planar_pen(struct Image *image, unsigned int x, unsigned int y)
{
	unsigned int row = ((image->Width + 15) / 16) * 2;
	const UBYTE *p = (UBYTE *)image->ImageData + y * row + x / 8;
	unsigned int pen = 0;

	for (int plane = 0; plane < image->Depth; ++plane)
		if (p[plane * row * image->Height] & (0x80 >> (x & 7)))
			pen |= 1U << plane;
	return pen;
}

static BOOL valid_planar_image(const struct Image *image)
{
	return image && image->ImageData && image->Depth > 0 && image->Depth <= 8 && image->Width > 0 &&
		   image->Width <= DIALOG_IMAGE_MAX && image->Height > 0 && image->Height <= DIALOG_IMAGE_MAX;
}

static void planar_field(struct IconEditor *edit, struct Screen *screen, int selected)
{
	struct Image *image = selected ? edit->icon->do_Gadget.SelectRender : edit->icon->do_Gadget.GadgetRender;
	ULONG pens[256 * 3];
	if (!screen || !screen->ViewPort.ColorMap || !valid_planar_image(image))
		return;
	UBYTE *p = AllocVec(image->Width * image->Height * 4, MEMF_CLEAR);
	if (!p)
		return;
	edit->images[selected] = p;
	edit->fields[ICONFORM_IMAGE + selected] = (struct DialogField){.page = "",
																   .label = "Image",
																   .kind = DIALOG_FIELD_IMAGE,
																   .image = p,
																   .image_width = image->Width,
																   .image_height = image->Height};
	ULONG count = 1U << image->Depth;
	if (count > screen->ViewPort.ColorMap->Count)
		count = screen->ViewPort.ColorMap->Count;
	GetRGB32(screen->ViewPort.ColorMap, 0, count, pens);
	for (int y = 0; y < image->Height; ++y)
		for (int x = 0; x < image->Width; ++x, p += 4)
		{
			ULONG pen = planar_pen(image, x, y);
			if (pen >= count)
				continue;
			p[0] = 255;
			p[1] = pens[pen * 3] >> 24;
			p[2] = pens[pen * 3 + 1] >> 24;
			p[3] = pens[pen * 3 + 2] >> 24;
		}
}

static void icon_fields(struct IconEditor *edit, icon_data *data)
{
	struct DialogField *fields = edit->fields;
	const char *const *tools = (const char *const *)edit->icon->do_ToolTypes;
	int count = 0, label = 0;
	BOOL modern = FALSE;

	for (int i = 0; i < ICONFORM_COUNT; ++i)
		native_text(&fields[i], "", "");
	for (int i = 0; i < 2; ++i)
	{
		ULONG *argb;
		if (icon_form_image(edit->icon, i, fields + ICONFORM_IMAGE + i, &edit->images[i], &argb))
			modern = TRUE;
		else
			planar_field(edit, data->screen, i);
	}
	if (data->icon_type == WBDISK)
		disk_fields(edit, data);
	else
		file_fields(edit, data);
	protection_fields(edit, data);
	if (data->icon_type == WBPROJECT || data->icon_type == WBDISK)
		fields[ICONFORM_DEFAULT] =
			(struct DialogField){.page = "",
								 .label = caption(MSG_DEFAULT_TOOL),
								 .kind = DIALOG_FIELD_FILE,
								 .maximum = sizeof(edit->tool) - 1,
								 .text = edit->icon->do_DefaultTool ? (char *)edit->icon->do_DefaultTool : ""};

	// icon.library may return an empty string in place of the NewIcons marker.
	while (tools && tools[count] && !icon_tool_is_image(tools[count]))
		++count;
	if (count && !*tools[count - 1])
		--count;
	fields[ICONFORM_TOOLS] = (struct DialogField){.page = "",
												  .label = caption(MSG_TOOLTYPES),
												  .kind = DIALOG_FIELD_TOOLTYPES,
												  .choices = tools,
												  .choice_count = count,
												  .maximum = 255};
	while (icon_type_labels[label] && icon_type_labels[label] != data->icon_type)
		label += 2;
	snprintf(edit->title,
			 sizeof(edit->title),
			 "%s : %s (%s)",
			 caption(modern ? MSG_ICON_NEWICON : MSG_ICON_OLDICON),
			 data->object_name,
			 caption(icon_type_labels[label] ? icon_type_labels[label + 1] : MSG_UNKNOWN));
}

static BOOL change_field(struct IconEditor *edit, int index, const char *value)
{
	struct IconMetadata *change = &edit->change;
	if (index >= ICONFORM_SCRIPT && index <= ICONFORM_DELETE)
	{
		int bit = index - ICONFORM_SCRIPT;
		if ((atoi(value) != 0) == (bit < 2))
			edit->protection |= protect_lookup[bit];
		else
			edit->protection &= ~protect_lookup[bit];
		return TRUE;
	}
	switch (index)
	{
	case ICONFORM_STACK:
		change->stack = atoi(value);
		change->set_stack = TRUE;
		break;
	case ICONFORM_DEFAULT:
		if (strlen(value) >= sizeof(edit->tool))
			return FALSE;
		change->default_tool = strcpy(edit->tool, value);
		break;
	case ICONFORM_COMMENT:
		if (strlen(value) >= sizeof(edit->comment))
			return FALSE;
		strcpy(edit->comment, value);
		edit->comment_changed = TRUE;
		break;
	case ICONFORM_BORDER:
		change->mask |= ICONF_BORDER_OFF | ICONF_BORDER_ON;
		change->flags |= atoi(value) ? ICONF_BORDER_ON : ICONF_BORDER_OFF;
		break;
	case ICONFORM_LABEL:
		change->mask |= ICONF_NO_LABEL;
		if (!atoi(value))
			change->flags |= ICONF_NO_LABEL;
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

static BOOL read_tool(struct IconEditor *edit, int event)
{
	if (event == DIALOGHOST_ITEMS && !edit->tools)
	{
		edit->count = atoi(edit->value);
		if (edit->count < 0 || edit->count > 65535)
			return FALSE;
		edit->tools = AllocVec((edit->count + 1) * sizeof(*edit->tools), MEMF_CLEAR);
		edit->change.tools = (const char *const *)edit->tools;
		return edit->tools != NULL;
	}
	if (event != DIALOGHOST_ITEM || edit->received >= edit->count || icon_tool_is_image(edit->value))
		return FALSE;
	char *text = AllocVec(strlen(edit->value) + 1, MEMF_ANY);
	if (!text)
		return FALSE;
	edit->tools[edit->received++] = strcpy(text, edit->value);
	return TRUE;
}

// The original PNG chunks belong to icon.library. Restore all borrowed
// pointers before freeing its DiskObject.
static BOOL save_png(struct IconEditor *edit)
{
	struct DiskObject *icon = edit->icon;
	STRPTR *tools = icon->do_ToolTypes;
	STRPTR tool = icon->do_DefaultTool;
	BOOL ok;

	if (edit->change.set_stack)
		icon->do_StackSize = edit->change.stack;
	if (edit->change.default_tool)
		icon->do_DefaultTool = edit->tool;
	if (edit->tools)
		icon->do_ToolTypes = (STRPTR *)edit->tools;
	ok = PutDiskObject(edit->name, icon);
	icon->do_ToolTypes = tools;
	icon->do_DefaultTool = tool;
	return ok;
}

static BOOL save_editor(struct IconEditor *edit, icon_data *data)
{
	struct IconMetadata *change = &edit->change;
	if (change->mask || change->set_stack || change->tools || change->default_tool)
	{
		int result = iconhost_write_metadata(edit->host, change, edit->value, sizeof(edit->value));
		if (!result)
			return FALSE;
		if (result < 0 && !save_png(edit))
			goto failed;
		SendNotifyMsg(DN_WRITE_ICON, 0, 0, FALSE, edit->name, NULL);
	}
	if (edit->found && edit->comment_changed && !SetComment(edit->name, edit->comment))
		goto failed;
	if (edit->found && edit->protection != data->fib.fib_Protection && !SetProtection(edit->name, edit->protection))
		goto failed;
	return TRUE;

failed:
	Fault(IoErr(), edit->name, edit->value, sizeof(edit->value));
	return FALSE;
}

// The list is only sent when it changed. Save requires all its rows.
static int edit_loop(struct IconEditor *edit, icon_data *data, DialogHost *dialog)
{
	BOOL shown = FALSE;
	int idle = 0;
	while (dialog && (shown || idle < LINUX_DIALOG_SHOW_POLLS))
	{
		int index;
		if (native_ipc(dialog, data) != LINUX_DIALOG_CONTINUE)
			return 0;
		int event = dialoghost_read(dialog, 50, &index, edit->value, sizeof(edit->value));
		switch (event)
		{
		case DIALOGHOST_SHOWN:
			shown = TRUE;
			break;
		case DIALOGHOST_NONE:
			++idle;
			break;
		case DIALOGHOST_FIELD:
			if (!change_field(edit, index, edit->value))
				return 0;
			break;
		case DIALOGHOST_BUTTON:
			return index == 0 && edit->received == edit->count ? 2 : 1;
		case DIALOGHOST_GONE:
			return shown ? 0 : -1;
		default:
			if (index != ICONFORM_TOOLS || !read_tool(edit, event))
				return 0;
		}
	}
	return -1;
}

static int show_editor(struct IconEditor *edit, icon_data *data, BOOL next)
{
	const char *buttons[] = {
		caption(MSG_ICON_SAVE), caption(next ? MSG_ICON_NEXT : MSG_ICON_CANCEL), caption(MSG_ICON_CANCEL)};
	struct DialogForm form = {.title = edit->title,
							  .buttons = buttons,
							  .fields = edit->fields,
							  .field_count = ICONFORM_COUNT,
							  .button_count = next ? 3 : 2,
							  .default_button = 0,
							  .cancel_button = next ? 2 : 1,
							  .changes_only = TRUE,
							  .latin2 = linux_fonts_on()};
	DialogHost *dialog = dialoghost_form(edit->program, &form);
	int result = edit_loop(edit, data, dialog);
	if (dialog)
		dialoghost_stop(dialog);
	if (result == 2 && !save_editor(edit, data))
	{
		native_message(data, edit->program, edit->title, edit->value, form.latin2);
		result = 0;
	}
	return result;
}

static BOOL load_icon(struct IconEditor *edit, icon_data *data, const char *name)
{
	size_t length = strlen(name);
	if (!length || length + 6 > sizeof(edit->file) || !linux_dialog_program(edit->program, sizeof(edit->program)))
		return FALSE;
	strcpy(edit->name, name);
	if (length > 5 && !stricmp(name + length - 5, ".info"))
	{
		edit->name[length - 5] = 0;
		strcpy(edit->file, name);
	}
	else
		strcat(strcpy(edit->file, name), ".info");
	if (!linux_mount_object_path(
			edit->file, edit->path, sizeof(edit->path), edit->host, sizeof(edit->host), linux_mount_to_host) ||
		!(edit->icon = GetDiskObject(edit->name)))
		return FALSE;
	data->icon_type = edit->icon->do_Type;
	memset(&data->fib, 0, sizeof(data->fib));
	memset(&data->info, 0, sizeof(data->info));
	// A disk reads information from its volume. The icon path stays intact.
	strcpy(edit->value, edit->name);
	edit->found = icon_read_object(data, edit->value);
	if (edit->found && !stricmp(name, edit->name))
		strcpy(edit->path, name);
	return TRUE;
}

short icon_info_amiga(icon_data *data, const char *name, BOOL next)
{
	struct IconEditor *edit = AllocVec(sizeof(*edit), MEMF_CLEAR);
	int result = -1;
	if (!edit)
		return -1;
	if (load_icon(edit, data, name))
	{
		icon_fields(edit, data);
		result = show_editor(edit, data, next);
		FreeDiskObject(edit->icon);
	}
	for (int i = 0; i < 2; ++i)
		FreeVec(edit->images[i]);
	for (int i = 0; i < edit->received; ++i)
		FreeVec(edit->tools[i]);
	FreeVec(edit->tools);
	FreeVec(edit);
	return result;
}
