/*

Directory Opus 5
AxRT (Linux) port: Information for a Workbench icon in dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <string.h>
#include "linux_dialog_icon.h"

typedef char *(*Convert)(const char *);

/* Empty text fields take the places of rows absent for this icon type. */
static gboolean icon_field_kind(unsigned int i, int kind)
{
	switch (i)
	{
	case ICONFORM_IMAGE:
	case ICONFORM_SELECTED:
		return kind == DIALOG_FIELD_IMAGE || kind == DIALOG_FIELD_TEXT;
	case ICONFORM_DEFAULT:
		return kind == DIALOG_FIELD_FILE || kind == DIALOG_FIELD_TEXT;
	case ICONFORM_TOOLS:
		return kind == DIALOG_FIELD_TOOLTYPES;
	default:
		if (i >= ICONFORM_BORDER && i <= ICONFORM_DELETE)
			return kind == DIALOG_FIELD_CHECK;
		return kind == DIALOG_FIELD_TEXT;
	}
}

gboolean dialog_icon_valid(const struct FormField *fields, unsigned int count)
{
	for (unsigned int i = 0; i < count; ++i)
		if (fields[i].kind == DIALOG_FIELD_TOOLTYPES)
		{
			if (count != ICONFORM_COUNT || i != ICONFORM_TOOLS)
				return FALSE;
			for (unsigned int j = 0; j < count; ++j)
				if (!icon_field_kind(j, fields[j].kind))
					return FALSE;
		}
	return TRUE;
}

static GtkWidget *icon_label(const char *text, Convert utf8)
{
	char *caption = utf8(text);
	GtkWidget *label = gtk_label_new_with_mnemonic(caption);
	gtk_widget_set_halign(label, GTK_ALIGN_END);
	g_free(caption);
	return label;
}

static GtkWidget *icon_check(struct FormField *field, Convert utf8)
{
	char *caption = utf8(field->label);
	field->input = gtk_check_button_new_with_mnemonic(caption);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(field->input), field->number != 0);
	gtk_widget_set_sensitive(field->input, !(field->text_options & DIALOG_TEXT_READ_ONLY));
	g_free(caption);
	return field->input;
}

static gboolean preview_click(GtkWidget *widget, GdkEventButton *button, gpointer data)
{
	struct FormField *fields = data;
	(void)widget;
	if (button->button == 3)
		gtk_popover_popup(GTK_POPOVER(fields[ICONFORM_BORDER].container));
	else if (button->button == 1 && fields[ICONFORM_SELECTED].image)
	{
		GtkImage *image = GTK_IMAGE(fields[ICONFORM_IMAGE].input);
		gboolean selected = gtk_image_get_pixbuf(image) == fields[ICONFORM_SELECTED].image;
		gtk_image_set_from_pixbuf(image, fields[selected ? ICONFORM_IMAGE : ICONFORM_SELECTED].image);
	}
	return TRUE;
}

static GtkWidget *icon_preview(struct FormField *fields, Convert utf8)
{
	GtkWidget *frame = gtk_frame_new(NULL);
	GtkWidget *area = gtk_event_box_new();
	GtkWidget *menu = gtk_popover_new(area);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	GdkPixbuf *normal = fields[ICONFORM_IMAGE].image;
	GtkWidget *image = normal ? gtk_image_new_from_pixbuf(normal)
							  : gtk_image_new_from_icon_name("image-missing", GTK_ICON_SIZE_DIALOG);

	gtk_container_set_border_width(GTK_CONTAINER(box), 8);
	gtk_container_add(GTK_CONTAINER(box), icon_check(fields + ICONFORM_BORDER, utf8));
	gtk_container_add(GTK_CONTAINER(box), icon_check(fields + ICONFORM_LABEL, utf8));
	if (fields[ICONFORM_BORDER].text_options & DIALOG_TEXT_READ_ONLY)
		gtk_widget_set_tooltip_text(box, "PNG icons cannot store the border or label settings.");
	gtk_container_add(GTK_CONTAINER(menu), box);
	gtk_widget_show_all(box);
	fields[ICONFORM_BORDER].container = menu;
	fields[ICONFORM_IMAGE].input = image;
	gtk_container_add(GTK_CONTAINER(area), image);
	gtk_container_add(GTK_CONTAINER(frame), area);
	gtk_widget_set_size_request(frame, 160, 110);
	gtk_widget_set_hexpand(frame, TRUE);
	gtk_widget_set_tooltip_text(area,
								fields[ICONFORM_SELECTED].image
									? "Click to switch images. Right-click for the icon border and label."
									: "Right-click for the icon border and label.");
	g_signal_connect(area, "button-press-event", G_CALLBACK(preview_click), fields);
	return frame;
}

static GtkWidget *icon_value(struct FormField *field, Convert utf8)
{
	char *value = utf8(field->text);
	GtkWidget *label = gtk_label_new(value);
	gtk_label_set_selectable(GTK_LABEL(label), TRUE);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	g_free(value);
	return label;
}

gboolean dialog_icon_stack_valid(struct FormField *field)
{
	if (!(field->text_options & DIALOG_TEXT_INTEGER))
		return TRUE;
	GtkEntry *entry = GTK_ENTRY(field->input);
	const char *text = gtk_entry_get_text(entry);
	if (*text && !text[strspn(text, "0123456789")])
		return TRUE;
	gtk_entry_set_icon_from_icon_name(entry, GTK_ENTRY_ICON_SECONDARY, "dialog-error-symbolic");
	gtk_entry_set_icon_tooltip_text(entry, GTK_ENTRY_ICON_SECONDARY, "Enter a stack size in bytes.");
	gtk_widget_grab_focus(field->input);
	return FALSE;
}

static GtkWidget *icon_numbers(struct FormField *fields, Convert utf8)
{
	GtkWidget *numbers = gtk_grid_new();
	gtk_widget_set_valign(numbers, GTK_ALIGN_CENTER);
	gtk_grid_set_row_spacing(GTK_GRID(numbers), 6);
	gtk_grid_set_column_spacing(GTK_GRID(numbers), 6);
	for (int i = ICONFORM_BLOCKS; i <= ICONFORM_FILESYSTEM; ++i)
	{
		struct FormField *field = fields + i;
		if (!field->label[0])
			continue;
		GtkWidget *label = icon_label(field->label, utf8);
		if (i == ICONFORM_STACK && (field->text_options & DIALOG_TEXT_INTEGER))
		{
			field->input = gtk_entry_new();
			GtkEntry *entry = GTK_ENTRY(field->input);
			gtk_entry_set_width_chars(entry, 8);
			gtk_entry_set_max_length(entry, 10);
			gtk_entry_set_input_purpose(entry, GTK_INPUT_PURPOSE_DIGITS);
			gtk_entry_set_text(entry, field->text);
			gtk_entry_set_activates_default(entry, TRUE);
		}
		else
			field->input = icon_value(field, utf8);
		gtk_label_set_mnemonic_widget(GTK_LABEL(label), field->input);
		gtk_grid_attach(GTK_GRID(numbers), label, 0, i, 1, 1);
		gtk_grid_attach(GTK_GRID(numbers), field->input, 1, i, 1, 1);
	}
	return numbers;
}

static GtkWidget *icon_protection(struct FormField *fields, Convert utf8)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	struct FormField *status = fields + ICONFORM_STATUS;
	gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
	if (*status->label)
	{
		gtk_container_add(GTK_CONTAINER(box), icon_label(status->label, utf8));
		gtk_container_add(GTK_CONTAINER(box), icon_value(status, utf8));
	}
	for (int i = ICONFORM_SCRIPT; i <= ICONFORM_DELETE; ++i)
	{
		GtkWidget *check = icon_check(fields + i, utf8);
		gtk_widget_set_no_show_all(check, *status->label != 0);
		gtk_container_add(GTK_CONTAINER(box), check);
	}
	return box;
}

static GtkWidget *icon_entry(struct FormField *field, Convert utf8)
{
	char *text = utf8(field->text);
	GtkWidget *entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(entry), field->maximum);
	gtk_entry_set_text(GTK_ENTRY(entry), text);
	gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
	gtk_editable_set_editable(GTK_EDITABLE(entry), !(field->text_options & DIALOG_TEXT_READ_ONLY));
	gtk_widget_set_hexpand(entry, TRUE);
	g_free(text);
	return entry;
}

static void icon_line(GtkGrid *grid, int row, struct FormField *field, int index, Convert utf8)
{
	GtkWidget *label = icon_label(field->label, utf8);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	field->input = index == ICONFORM_DATE ? icon_value(field, utf8) : icon_entry(field, utf8);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), field->input);
	gtk_grid_attach(grid, label, 0, row, 1, 1);
	gtk_container_add(GTK_CONTAINER(box), field->input);
	if (index == ICONFORM_COMMENT && (field->text_options & DIALOG_TEXT_READ_ONLY))
		gtk_widget_set_sensitive(field->input, FALSE);
	if (index == ICONFORM_DEFAULT)
	{
		field->browse = gtk_button_new_from_icon_name("document-open-symbolic", GTK_ICON_SIZE_BUTTON);
		gtk_widget_set_tooltip_text(field->browse, "Choose the default tool");
		gtk_container_add(GTK_CONTAINER(box), field->browse);
	}
	gtk_grid_attach(grid, box, 1, row, 2, 1);
}

GtkWidget *dialog_icon_window(const char *title, struct FormField *fields, Convert utf8)
{
	GtkWidget *window = gtk_dialog_new();
	GtkWidget *grid = gtk_grid_new();
	GtkWidget *stack = gtk_stack_new();
	int row = 1;
	gtk_window_set_title(GTK_WINDOW(window), title);
	gtk_window_set_default_size(GTK_WINDOW(window), 520, -1);
	gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_stack_add_named(GTK_STACK(stack), grid, "icon");
	gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(window))), stack, TRUE, TRUE, 0);
	for (int i = 0; i < ICONFORM_COUNT; ++i)
		fields[i].container = grid;

	gtk_grid_attach(GTK_GRID(grid), icon_numbers(fields, utf8), 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), icon_preview(fields, utf8), 1, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), icon_protection(fields, utf8), 2, 0, 1, 1);
	for (int i = ICONFORM_DATE; i <= ICONFORM_DEFAULT; ++i)
		if (*fields[i].label)
			icon_line(GTK_GRID(grid), row++, fields + i, i, utf8);

	struct FormField *tools = fields + ICONFORM_TOOLS;
	char *caption = utf8(tools->label);
	tools->input = dialog_tooltypes(GTK_GRID(grid), row, tools->choices, caption, tools->maximum, utf8);
	g_free(caption);
	return window;
}
