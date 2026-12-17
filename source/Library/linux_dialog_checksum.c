/*

Directory Opus 5
AxRT (Linux) port: the Checksums window of dopus-dialog (--checksum)

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <gtk/gtk.h>
#include <string.h>
#include "linux_checksum_host.h"
#include "linux_dialog_checksum.h"

enum { COL_NAME, COL_SUM, COL_MATCH, COLUMNS };

typedef struct
{
	char *name;
	ChecksumSet sums;
	int error;	// errno of the reading, -1 while not read
} SumFile;

typedef struct
{
	GtkWidget *window, *kind, *status, *compare, *result, *copy;
	GtkListStore *store;
	SumFile *files;
	int count, done;
	volatile gint cancel;
} SumWindow;

// A file read: from the thread to the window
typedef struct
{
	SumWindow *window;
	int index, error;
	ChecksumSet sums;
} SumResult;

static int chosen_kind(SumWindow *w)
{
	int kind = gtk_combo_box_get_active(GTK_COMBO_BOX(w->kind));
	return (kind < 0 || kind >= CHECKSUM_KINDS) ? CHECKSUM_SHA256 : kind;
}

// The Checksum column of a row: the sum of the chosen kind, or how it stands
static void show_row(SumWindow *w, int index)
{
	GtkTreeIter iter;
	SumFile *f = &w->files[index];
	char *text;

	if (!gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(w->store), &iter, NULL, index))
		return;
	if (f->error < 0)
		text = g_strdup("...");
	else if (f->error)
		text = g_strdup_printf("(%s)", g_strerror(f->error));
	else
		text = g_strdup(f->sums.sum[chosen_kind(w)]);
	gtk_list_store_set(w->store, &iter, COL_SUM, text, -1);
	g_free(text);
}

// Compare: the kind of the pasted sum chooses Algorithm; the files that have
// it get a mark
static void compare_sums(SumWindow *w)
{
	const char *text = gtk_entry_get_text(GTK_ENTRY(w->compare));
	char *trimmed = g_strstrip(g_strdup(text)), *wanted = g_ascii_strdown(trimmed, -1);
	int kind = checksum_kind_of(text), matches = 0, first = -1, i;
	GtkTreeIter iter;
	char *result;

	if (kind >= 0 && kind != chosen_kind(w))
		gtk_combo_box_set_active(GTK_COMBO_BOX(w->kind), kind);
	for (i = 0; i < w->count; i++)
	{
		gboolean same = kind >= 0 && w->files[i].error == 0 && !strcmp(w->files[i].sums.sum[kind], wanted);
		if (same && matches++ == 0)
			first = i;
		if (gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(w->store), &iter, NULL, i))
			gtk_list_store_set(w->store, &iter, COL_MATCH, same ? "✔" : "", -1);
	}
	if (!*wanted)
		result = g_strdup("");
	else if (kind < 0)
		result = g_strdup("This is no MD5, SHA-1, SHA-256 or SHA-512 sum.");
	else if (matches == 1)
		result = g_strdup_printf("%s matches (%s).", w->files[first].name, checksum_kind_name(kind));
	else if (matches)
		result = g_strdup_printf("%d files match (%s).", matches, checksum_kind_name(kind));
	else
		result = g_strdup_printf(
			"No file %s this %s sum.", (w->done < w->count) ? "read so far has" : "has", checksum_kind_name(kind));
	gtk_label_set_text(GTK_LABEL(w->result), result);
	g_free(result);
	g_free(wanted);
	g_free(trimmed);
}

static void kind_changed(GtkComboBox *combo, gpointer data)
{
	SumWindow *w = data;
	int i;

	(void)combo;
	for (i = 0; i < w->count; i++)
		show_row(w, i);
}

static void compare_changed(GtkEditable *entry, gpointer data)
{
	(void)entry;
	compare_sums(data);
}

// Copy: the sums of the chosen kind in the format of sha256sum
static void copy_sums(GtkButton *button, gpointer data)
{
	SumWindow *w = data;
	GString *list = g_string_new(0);
	int kind = chosen_kind(w), copied = 0, i;
	char *status;

	(void)button;
	for (i = 0; i < w->count; i++)
		if (w->files[i].error == 0)
		{
			char *line = checksum_line(w->files[i].sums.sum[kind], w->files[i].name);
			g_string_append(list, line);
			g_free(line);
			copied++;
		}
	gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), list->str, (gint)list->len);
	status = g_strdup_printf("Copied %d %s sum%s for %s -c.",
							 copied,
							 checksum_kind_name(kind),
							 copied == 1 ? "" : "s",
							 checksum_kind_program(kind));
	gtk_label_set_text(GTK_LABEL(w->status), status);
	g_free(status);
	g_string_free(list, TRUE);
}

static gboolean file_read(gpointer data)
{
	SumResult *r = data;
	SumWindow *w = r->window;
	char *status;

	w->files[r->index].sums = r->sums;
	w->files[r->index].error = r->error;
	w->done++;
	show_row(w, r->index);
	if (w->done < w->count)
		status = g_strdup_printf("Read %d of %d files.", w->done, w->count);
	else
	{
		status = g_strdup_printf("Read %d file%s.", w->count, w->count == 1 ? "" : "s");
		gtk_widget_set_sensitive(w->copy, TRUE);
	}
	gtk_label_set_text(GTK_LABEL(w->status), status);
	g_free(status);
	compare_sums(w);
	g_free(r);
	return G_SOURCE_REMOVE;
}

static gpointer read_files(gpointer data)
{
	SumWindow *w = data;
	int i;

	for (i = 0; i < w->count && !g_atomic_int_get(&w->cancel); i++)
	{
		SumResult *r = g_new0(SumResult, 1);
		r->window = w;
		r->index = i;
		r->error = checksum_file(w->files[i].name, &r->sums, &w->cancel, NULL, NULL);
		g_idle_add(file_read, r);
	}
	return NULL;
}

// The window goes: a clipboard manager may keep the copied sums
static void closed(GtkWidget *window, gpointer data)
{
	(void)window;
	(void)data;
	gtk_clipboard_store(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
	gtk_main_quit();
}

static GtkWidget *labelled(GtkWidget *grid, int row, const char *text, GtkWidget *widget)
{
	GtkWidget *label = gtk_label_new_with_mnemonic(text);

	gtk_label_set_xalign(GTK_LABEL(label), 1.0f);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), widget);
	gtk_widget_set_hexpand(widget, TRUE);
	gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);
	return widget;
}

int dialog_checksum_run(int count, char **files)
{
	SumWindow w = {0};
	GtkWidget *box, *grid, *scroll, *view, *buttons, *close;
	GtkCellRenderer *mono;
	GThread *thread;
	char *title;
	int i;

	if (count < 1)
		return 1;
	w.count = count;
	w.files = g_new0(SumFile, count);
	w.store = gtk_list_store_new(COLUMNS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
	for (i = 0; i < count; i++)
	{
		GtkTreeIter iter;
		w.files[i].name = files[i];
		w.files[i].error = -1;
		gtk_list_store_append(w.store, &iter);
		gtk_list_store_set(w.store, &iter, COL_NAME, files[i], COL_SUM, "...", COL_MATCH, "", -1);
	}

	w.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	title = (count == 1) ? g_strdup_printf("Checksums: %s", files[0]) : g_strdup("Checksums");
	gtk_window_set_title(GTK_WINDOW(w.window), title);
	g_free(title);
	gtk_window_set_role(GTK_WINDOW(w.window), "dopus-checksum");
	gtk_window_set_default_size(GTK_WINDOW(w.window), 760, 320);
	g_signal_connect(w.window, "destroy", G_CALLBACK(closed), NULL);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 12);
	gtk_container_add(GTK_CONTAINER(w.window), box);

	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
	gtk_box_pack_start(GTK_BOX(box), grid, FALSE, FALSE, 0);
	w.kind = gtk_combo_box_text_new();
	for (i = 0; i < CHECKSUM_KINDS; i++)
		gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w.kind), checksum_kind_name(i));
	gtk_combo_box_set_active(GTK_COMBO_BOX(w.kind), CHECKSUM_SHA256);
	labelled(grid, 0, "_Algorithm", w.kind);
	w.compare = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(w.compare), "Paste a sum to find the file that has it");
	labelled(grid, 1, "C_ompare", w.compare);
	w.result = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(w.result), 0.0f);
	gtk_label_set_selectable(GTK_LABEL(w.result), TRUE);
	gtk_grid_attach(GTK_GRID(grid), w.result, 1, 2, 1, 1);

	scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
	view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(w.store));
	gtk_tree_view_insert_column_with_attributes(
		GTK_TREE_VIEW(view), -1, "", gtk_cell_renderer_text_new(), "text", COL_MATCH, NULL);
	gtk_tree_view_insert_column_with_attributes(
		GTK_TREE_VIEW(view), -1, "Name", gtk_cell_renderer_text_new(), "text", COL_NAME, NULL);
	mono = gtk_cell_renderer_text_new();
	g_object_set(mono, "family", "Monospace", NULL);
	gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(view), -1, "Checksum", mono, "text", COL_SUM, NULL);
	gtk_container_add(GTK_CONTAINER(scroll), view);

	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_pack_start(GTK_BOX(box), buttons, FALSE, FALSE, 0);
	w.status = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(w.status), 0.0f);
	gtk_box_pack_start(GTK_BOX(buttons), w.status, TRUE, TRUE, 0);
	w.copy = gtk_button_new_with_mnemonic("_Copy");
	gtk_widget_set_sensitive(w.copy, FALSE);
	gtk_box_pack_start(GTK_BOX(buttons), w.copy, FALSE, FALSE, 0);
	close = gtk_button_new_with_mnemonic("C_lose");
	gtk_box_pack_start(GTK_BOX(buttons), close, FALSE, FALSE, 0);

	g_signal_connect(w.kind, "changed", G_CALLBACK(kind_changed), &w);
	g_signal_connect(w.compare, "changed", G_CALLBACK(compare_changed), &w);
	g_signal_connect(w.copy, "clicked", G_CALLBACK(copy_sums), &w);
	g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_widget_destroy), w.window);

	gtk_widget_show_all(w.window);
	thread = g_thread_new("checksum", read_files, &w);
	gtk_main();

	// Closed: the thread stops after its current block
	g_atomic_int_set(&w.cancel, 1);
	g_thread_join(thread);
	return 0;
}
