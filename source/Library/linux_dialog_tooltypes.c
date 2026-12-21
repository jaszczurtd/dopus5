/*

Directory Opus 5
AxRT (Linux) port: Tool Types of an Amiga icon in dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include "linux_dialog_icon.h"
#include "linux_dialog_tooltypes.h"

enum { DISPLAY, RAW, EDITED };

struct ToolTypes
{
	GtkTreeView *view;
	GtkListStore *store;
	GtkTreeSelection *selection;
	GtkEntry *entry;
	GtkWidget *remove;
	char *(*to_utf8)(const char *);
	int maximum;
	gboolean loading, creating;
};

static gboolean tool_error(struct ToolTypes *tools, const char *text)
{
	const char *error = NULL;
	if (text && icon_tool_is_image(text))
		error = "This name is reserved for NewIcons image data.";
	else if (text && strlen(text) > (size_t)tools->maximum)
		error = "This tool type is too long.";
	gtk_entry_set_icon_from_icon_name(tools->entry, GTK_ENTRY_ICON_SECONDARY, error ? "dialog-error-symbolic" : NULL);
	if (error)
		gtk_entry_set_icon_tooltip_text(tools->entry, GTK_ENTRY_ICON_SECONDARY, error);
	return error != NULL;
}

static void select_row(struct ToolTypes *tools, GtkTreeIter *iter)
{
	GtkTreePath *path = gtk_tree_model_get_path(GTK_TREE_MODEL(tools->store), iter);
	gtk_tree_view_set_cursor(tools->view, path, NULL, FALSE);
	gtk_tree_path_free(path);
	gtk_widget_grab_focus(GTK_WIDGET(tools->entry));
}

/* Editing updates the model immediately, also when the next action is Save
   or a drag. Selecting an existing line must keep its original encoding. */
static void edit_row(GtkEntry *entry, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeIter iter;
	const char *text = gtk_entry_get_text(entry);

	if (tools->loading || !gtk_tree_selection_get_selected(tools->selection, NULL, &iter))
		return;
	gtk_list_store_set(tools->store, &iter, DISPLAY, text, RAW, text, EDITED, TRUE, -1);
	tool_error(tools, text);
}

static void selection_changed(GtkTreeSelection *selection, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeIter iter;
	gboolean selected = gtk_tree_selection_get_selected(selection, NULL, &iter);
	gboolean edited = FALSE;
	char *text = NULL, *raw = NULL;

	tools->creating = FALSE;
	if (selected)
		gtk_tree_model_get(GTK_TREE_MODEL(tools->store), &iter, DISPLAY, &text, RAW, &raw, EDITED, &edited, -1);
	tools->loading = TRUE;
	gtk_entry_set_text(tools->entry, text ? text : "");
	tools->loading = FALSE;
	gtk_widget_set_sensitive(GTK_WIDGET(tools->entry), selected);
	gtk_widget_set_sensitive(tools->remove, selected);
	tool_error(tools, edited ? raw : NULL);
	g_free(raw);
	g_free(text);
}

/* A click starts editing. Keep the focus in the list for keyboard
   navigation, with Tab for the entry. */
static gboolean click_row(GtkWidget *view, GdkEventButton *event, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreePath *path;

	(void)view;
	if (event->button == GDK_BUTTON_PRIMARY &&
		gtk_tree_view_get_path_at_pos(tools->view, event->x, event->y, &path, NULL, NULL, NULL))
	{
		if (gtk_tree_selection_path_is_selected(tools->selection, path))
			gtk_widget_grab_focus(GTK_WIDGET(tools->entry));
		gtk_tree_path_free(path);
	}
	return FALSE;
}

gboolean dialog_tooltypes_commit(GtkWidget *view)
{
	struct ToolTypes *tools = g_object_get_data(G_OBJECT(view), "tooltypes");
	GtkTreeModel *model = GTK_TREE_MODEL(tools->store);
	GtkTreeIter iter;
	gboolean valid = gtk_tree_model_get_iter_first(model, &iter);

	while (valid)
	{
		gboolean edited;
		char *raw;

		gtk_tree_model_get(model, &iter, RAW, &raw, EDITED, &edited, -1);
		gboolean empty = !*raw;
		if (edited && tool_error(tools, raw))
		{
			select_row(tools, &iter);
			g_free(raw);
			return FALSE;
		}
		g_free(raw);
		if (edited && empty)
			valid = gtk_list_store_remove(tools->store, &iter);
		else
			valid = gtk_tree_model_iter_next(model, &iter);
	}
	return TRUE;
}

static void new_row(GtkButton *button, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeIter iter, before;
	int position = -1;

	(void)button;
	if (!dialog_tooltypes_commit(GTK_WIDGET(tools->view)))
		return;
	if (!tools->creating && gtk_tree_selection_get_selected(tools->selection, NULL, &before))
	{
		GtkTreePath *path = gtk_tree_model_get_path(GTK_TREE_MODEL(tools->store), &before);
		position = gtk_tree_path_get_indices(path)[0];
		gtk_tree_path_free(path);
	}
	gtk_list_store_insert_with_values(tools->store, &iter, position, DISPLAY, "", RAW, "", EDITED, TRUE, -1);
	select_row(tools, &iter);
	tools->creating = TRUE;
}

// GTK normally animates a mnemonic button before its click. The user
// can already be typing the new entry during that delay.
static gboolean new_mnemonic(GtkWidget *button, gboolean cycling, gpointer data)
{
	(void)cycling;
	new_row(GTK_BUTTON(button), data);
	return TRUE;
}

static void remove_row(GtkButton *button, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeIter iter;

	(void)button;
	if (gtk_tree_selection_get_selected(tools->selection, NULL, &iter) && gtk_list_store_remove(tools->store, &iter))
		select_row(tools, &iter);
}

static void end_edit(GtkEntry *entry, gpointer data)
{
	struct ToolTypes *tools = data;

	(void)entry;
	if (dialog_tooltypes_commit(GTK_WIDGET(tools->view)))
		gtk_tree_selection_unselect_all(tools->selection);
}

/* Double-clicking a name enables or disables it. Keep non-UTF-8 bytes
   inside the parentheses, even when they expand for display. */
static void toggle_row(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *column, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeModel *model = gtk_tree_view_get_model(view);
	GtkTreeIter iter;
	char *raw;

	(void)column;
	if (!gtk_tree_model_get_iter(model, &iter, path))
		return;
	gtk_tree_model_get(model, &iter, RAW, &raw, -1);
	gboolean enable = *raw == '(' && g_str_has_suffix(raw, ")");
	char *value = enable ? g_strndup(raw + 1, strlen(raw) - 2) : g_strconcat("(", raw, ")", NULL);
	char *shown = tools->to_utf8(value);
	gtk_list_store_set(tools->store, &iter, DISPLAY, shown, RAW, value, EDITED, TRUE, -1);
	selection_changed(tools->selection, tools);
	gtk_widget_grab_focus(GTK_WIDGET(tools->entry));
	g_free(shown);
	g_free(value);
	g_free(raw);
}

static int author_quote(const char *raw)
{
	if (*raw == '\xab' || *raw == '\xbb')
		return 1;
	return (!strncmp(raw, "«", 2) || !strncmp(raw, "»", 2)) ? 2 : 0;
}

/* As in icon.module, put the author first and ignore an opening
   parenthesis. Shift+Sort groups disabled lines at the end. */
static char *sort_key(GtkTreeModel *model, GtkTreeIter *iter, gboolean separate)
{
	char *text, *raw;
	char group[] = "1";
	gtk_tree_model_get(model, iter, DISPLAY, &text, RAW, &raw, -1);
	const char *name = text;
	if (*name == '(')
	{
		++name;
		if (separate)
			group[0] = '2';
	}
	else
	{
		const char *p = raw;
		int bytes;
		while (*name && (bytes = author_quote(p)))
		{
			group[0] = '0';
			p += bytes;
			name = g_utf8_next_char(name);
		}
	}
	char *folded = g_utf8_casefold(name, -1);
	char *key = g_strconcat(group, folded, NULL);
	g_free(folded);
	g_free(text);
	g_free(raw);
	return key;
}

static int compare_rows(GtkTreeModel *model, GtkTreeIter *a, GtkTreeIter *b, gpointer data)
{
	char *first = sort_key(model, a, GPOINTER_TO_INT(data));
	char *second = sort_key(model, b, GPOINTER_TO_INT(data));
	int result = strcmp(first, second);

	g_free(first);
	g_free(second);
	return result;
}

static void sort_rows(GtkButton *button, gpointer data)
{
	struct ToolTypes *tools = data;
	GtkTreeSortable *sort = GTK_TREE_SORTABLE(tools->store);
	GdkModifierType state = 0;

	(void)button;
	if (!dialog_tooltypes_commit(GTK_WIDGET(tools->view)))
		return;
	gtk_tree_selection_unselect_all(tools->selection);
	gtk_get_current_event_state(&state);
	gtk_tree_sortable_set_sort_func(sort, DISPLAY, compare_rows, GINT_TO_POINTER(state & GDK_SHIFT_MASK), NULL);
	gtk_tree_sortable_set_sort_column_id(sort, DISPLAY, GTK_SORT_ASCENDING);
	/* Leave the new order in place but let the user drag rows again. */
	gtk_tree_sortable_set_sort_column_id(sort, GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID, GTK_SORT_ASCENDING);
}

static GtkWidget *tool_buttons(struct ToolTypes *tools, const char *label)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
	GtkWidget *caption = gtk_label_new_with_mnemonic(label);
	GtkWidget *add = gtk_button_new_with_mnemonic("_New");
	GtkWidget *sort = gtk_button_new_with_mnemonic("S_ort");

	tools->remove = gtk_button_new_with_mnemonic("_Delete");
	gtk_widget_set_halign(box, GTK_ALIGN_END);
	gtk_widget_set_valign(box, GTK_ALIGN_START);
	gtk_label_set_mnemonic_widget(GTK_LABEL(caption), GTK_WIDGET(tools->view));
	gtk_container_add(GTK_CONTAINER(box), caption);
	gtk_container_add(GTK_CONTAINER(box), add);
	gtk_container_add(GTK_CONTAINER(box), tools->remove);
	gtk_container_add(GTK_CONTAINER(box), sort);
	gtk_widget_set_tooltip_text(sort, "Hold Shift to put disabled tool types last.");
	g_signal_connect(add, "clicked", G_CALLBACK(new_row), tools);
	g_signal_connect(add, "mnemonic-activate", G_CALLBACK(new_mnemonic), tools);
	g_signal_connect(tools->remove, "clicked", G_CALLBACK(remove_row), tools);
	g_signal_connect(sort, "clicked", G_CALLBACK(sort_rows), tools);
	return box;
}

GtkWidget *dialog_tooltypes(GtkGrid *grid,
							int row,
							GPtrArray *choices,
							const char *label,
							int maximum,
							char *(*to_utf8)(const char *))
{
	struct ToolTypes *tools = g_new0(struct ToolTypes, 1);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkCellRenderer *renderer = gtk_cell_renderer_text_new();

	tools->maximum = maximum;
	tools->to_utf8 = to_utf8;
	tools->store = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_BOOLEAN);
	for (guint i = 0; choices && i < choices->len; ++i)
	{
		const char *raw = g_ptr_array_index(choices, i);
		char *shown = to_utf8(raw);
		gtk_list_store_insert_with_values(tools->store, NULL, -1, DISPLAY, shown, RAW, raw, -1);
		g_free(shown);
	}
	tools->view = GTK_TREE_VIEW(gtk_tree_view_new_with_model(GTK_TREE_MODEL(tools->store)));
	g_object_unref(tools->store);
	g_object_set_data_full(G_OBJECT(tools->view), "tooltypes", tools, g_free);
	gtk_tree_view_insert_column_with_attributes(tools->view, -1, NULL, renderer, "text", DISPLAY, NULL);
	gtk_tree_view_set_headers_visible(tools->view, FALSE);
	gtk_tree_view_set_reorderable(tools->view, TRUE);
	gtk_tree_view_set_search_column(tools->view, DISPLAY);
	gtk_widget_set_tooltip_text(GTK_WIDGET(tools->view), "Double-click to enable or disable a tool type.");
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
	gtk_container_add(GTK_CONTAINER(scroll), GTK_WIDGET(tools->view));
	tools->entry = GTK_ENTRY(gtk_entry_new());
	gtk_entry_set_activates_default(tools->entry, FALSE);
	atk_object_set_name(gtk_widget_get_accessible(GTK_WIDGET(tools->entry)), "Edit tool type");
	gtk_grid_attach(grid, tool_buttons(tools, label), 0, row, 1, 1);
	gtk_grid_attach(grid, scroll, 1, row, 2, 1);
	gtk_grid_attach(grid, GTK_WIDGET(tools->entry), 1, row + 1, 2, 1);
	tools->selection = gtk_tree_view_get_selection(tools->view);
	selection_changed(tools->selection, tools);
	g_signal_connect(tools->selection, "changed", G_CALLBACK(selection_changed), tools);
	g_signal_connect(tools->view, "button-release-event", G_CALLBACK(click_row), tools);
	g_signal_connect(tools->view, "row-activated", G_CALLBACK(toggle_row), tools);
	g_signal_connect(tools->entry, "changed", G_CALLBACK(edit_row), tools);
	g_signal_connect(tools->entry, "activate", G_CALLBACK(end_edit), tools);
	return GTK_WIDGET(tools->view);
}
