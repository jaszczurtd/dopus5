/*

Directory Opus 5
AxRT (Linux) port: the console of the CLI, where Eliza talks

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * One text view in the role of the console window of the CLI ("DOpus 5
 * CLI", a CON: window on the Amiga): what DOpus wrote and the lines already
 * entered are read-only, and the user types at the end. The mark "input"
 * is where the line being typed starts; text from DOpus goes in before it,
 * so a line typed ahead of an answer stays the line being typed.
 */

#include <stdio.h>
#include <string.h>
#include "linux_dialog_console.h"
#include "linux_filechooser_protocol.h"

static GtkTextView *console_view;
static GtkTextBuffer *console_text;
static GtkTextMark *console_input;
static GtkTextTag *console_written;

static void console_show_end(void)
{
	gtk_text_view_scroll_mark_onscreen(console_view, gtk_text_buffer_get_insert(console_text));
}

/* Read-only text before the line being typed. The mark has left gravity,
   so that the user types after it; the text from DOpus moves it on. */
static void console_insert(const char *text)
{
	GtkTextIter at;
	gtk_text_buffer_get_iter_at_mark(console_text, &at, console_input);
	gtk_text_buffer_insert_with_tags(console_text, &at, text, -1, console_written, NULL);
	gtk_text_buffer_move_mark(console_text, console_input, &at);
	console_show_end();
}

/* Return sends the line being typed; other keys with the cursor in the old
   text type at the end, as in a console */
static gboolean console_key(GtkWidget *widget, GdkEventKey *event, gpointer unused)
{
	GtkTextIter start, end;

	(void)widget;
	(void)unused;
	gtk_text_buffer_get_iter_at_mark(console_text, &start, console_input);
	gtk_text_buffer_get_end_iter(console_text, &end);
	if (event->keyval == GDK_KEY_Escape)
		return TRUE; /* a console does not close on Escape */
	if (event->keyval != GDK_KEY_Return && event->keyval != GDK_KEY_KP_Enter && event->keyval != GDK_KEY_ISO_Enter)
	{
		GtkTextIter cursor;
		gtk_text_buffer_get_iter_at_mark(console_text, &cursor, gtk_text_buffer_get_insert(console_text));
		if (gtk_text_iter_compare(&cursor, &start) < 0 && gdk_keyval_to_unicode(event->keyval) >= ' ' &&
			!(event->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)))
			gtk_text_buffer_place_cursor(console_text, &end);
		return FALSE;
	}

	/* The line, in one line (a pasted text may have several), and as in the
	   CLI at most CONSOLE_LINE_MAX bytes, cut at a character */
	char *line = gtk_text_buffer_get_text(console_text, &start, &end, FALSE);
	for (char *c = line; *c; ++c)
		if (*c == '\n' || *c == '\r')
			*c = ' ';
	if (strlen(line) > CONSOLE_LINE_MAX)
	{
		char *cut = line + CONSOLE_LINE_MAX;
		while (cut > line && (*cut & 0xc0) == 0x80)
			--cut;
		*cut = 0;
	}

	/* The entered line stays as it is, read-only */
	gtk_text_buffer_insert(console_text, &end, "\n", 1);
	gtk_text_buffer_get_iter_at_mark(console_text, &start, console_input);
	gtk_text_buffer_get_end_iter(console_text, &end);
	gtk_text_buffer_apply_tag(console_text, console_written, &start, &end);
	gtk_text_buffer_move_mark(console_text, console_input, &end);
	gtk_text_buffer_place_cursor(console_text, &end);
	console_show_end();

	char hex[2 * CONSOLE_LINE_MAX + 1];
	chooser_encode(hex, line);
	g_free(line);
	printf("line %s\n", hex);
	fflush(stdout);
	return TRUE;
}

GtkWidget *dialog_console_build(const char *title, const char *text)
{
	GtkWidget *dialog = gtk_dialog_new();
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_role(GTK_WINDOW(dialog), "dopus-cli");
	/* a window of its own, as the CON: window was, not a dialog */
	gtk_window_set_type_hint(GTK_WINDOW(dialog), GDK_WINDOW_TYPE_HINT_NORMAL);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 640, 320);

	GtkWidget *view = gtk_text_view_new();
	console_view = GTK_TEXT_VIEW(view);
	gtk_text_view_set_monospace(console_view, TRUE);
	gtk_text_view_set_wrap_mode(console_view, GTK_WRAP_CHAR);
	gtk_text_view_set_left_margin(console_view, 4);
	gtk_text_view_set_right_margin(console_view, 4);
	console_text = gtk_text_view_get_buffer(console_view);
	console_written = gtk_text_buffer_create_tag(console_text, NULL, "editable", FALSE, NULL);

	GtkTextIter end;
	gtk_text_buffer_get_end_iter(console_text, &end);
	gtk_text_buffer_insert_with_tags(console_text, &end, text, -1, console_written, NULL);
	gtk_text_buffer_get_end_iter(console_text, &end);
	console_input = gtk_text_buffer_create_mark(console_text, "input", &end, TRUE);
	gtk_text_buffer_place_cursor(console_text, &end);
	g_signal_connect(view, "key-press-event", G_CALLBACK(console_key), NULL);

	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_container_add(GTK_CONTAINER(scroll), view);
	GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
	gtk_container_set_border_width(GTK_CONTAINER(content), 0);
	gtk_box_pack_start(GTK_BOX(content), scroll, TRUE, TRUE, 0);
	gtk_window_set_focus(GTK_WINDOW(dialog), view);
	return dialog;
}

void dialog_console_write(const char *hex, char *(*utf8)(const char *))
{
	char decoded[CHOOSER_PATH_BYTES];

	if (!console_text || !chooser_decode(decoded, hex, sizeof(decoded)))
		return;
	char *text = utf8(decoded);
	console_insert(text);
	g_free(text);
}
