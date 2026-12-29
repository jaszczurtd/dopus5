/*

Directory Opus 5
AxRT (Linux) port: dopus-dialog, layout of the Workbench icon editor

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_DIALOG_ICON_H
#define DOPUS_LINUX_DIALOG_ICON_H

#include <gtk/gtk.h>
#include "linux_dialog_host.h"

struct FormField
{
	char *page, *label, *text;
	int kind, minimum, maximum, number, require_toggle;
	int unless_field, unless_choice;
	int pen_field, custom; /* colour field with a pen: its number field, its own colour */
	unsigned int text_options;
	GPtrArray *choices;
	GPtrArray *defaults;	/* place list: the rows of its Defaults button */
	GPtrArray *reserved;	/* place list: names only for their own entry ("NAME:") */
	char *font_description; /* font field: the font it started with (Pango) */
	GtkWidget *input, *container, *browse, *entry, *dir_entry;
	GtkWidget *caption; /* the label before the input */
	GtkWidget *grid;   /* the grid of its page and its row there, shared by */
	int row;		   /* the fields of a row with a pen or beside a check box */
	GtkWidget *beside; /* beside a check box: the box of its label and input */
	/* DIALOG_TEXT_DISK_LABEL: the device file of the file system, and its
	   object of UDisks2 when UDisks2 can change its name */
	char *device, *disk_object;
	GdkPixbuf *image;	  /* DIALOG_FIELD_IMAGE */
	int action_fields[2]; /* DIALOG_FIELD_BUTTON: the fields whose values go with a click */
};

/* A form shared with the generic reply code in linux_dialog_helper.c. */
GtkWidget *dialog_icon_window(const char *title, struct FormField *fields, char *(*utf8)(const char *));
gboolean dialog_icon_stack_valid(struct FormField *field);
gboolean dialog_icon_valid(const struct FormField *fields, unsigned int count);

/* Attach the buttons, list and entry. As for path lists, column 1 of the
   returned view's model holds the bytes for DOpus, column 0 their display. */
GtkWidget *dialog_tooltypes(GtkGrid *grid,
							int row,
							GPtrArray *choices,
							const char *label,
							int maximum,
							char *(*to_utf8)(const char *));

/* Before Save, drop empty edits and focus the first invalid entry, if any. */
gboolean dialog_tooltypes_commit(GtkWidget *view);

#endif
