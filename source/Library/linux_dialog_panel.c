/* Directory Opus 5, AxRT (Linux) port. */
#include "linux_dialog_panel.h"
#include "linux_filechooser_protocol.h"
#include <stdio.h>
#include <string.h>

enum { GROUP_IMAGE, GROUP_LABEL, GROUP_COLUMNS };

typedef struct
{
	GtkWidget *window, *content, *icon_view, *grid, *menu;
	GtkListStore *model;
	unsigned int count, revision;
	int kind, columns;
	char *icon, *file;
} Panel;

static void panel_geometry(Panel *p)
{
	int left, top, width, height;

	gtk_window_get_position(GTK_WINDOW(p->window), &left, &top);
	gtk_window_get_size(GTK_WINDOW(p->window), &width, &height);
	printf("geometry %d %d %d %d\n", left, top, width, height);
}

static void panel_code(Panel *p, int code)
{
	panel_geometry(p);
	printf("code %d\n", code);
	fflush(stdout);
}

static gboolean panel_close(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	(void)widget;
	(void)event;
	panel_code(data, DIALOG_PANEL_CLOSE);
	return TRUE;
}

static gboolean panel_key(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
	(void)widget;
	if (event->keyval == GDK_KEY_Escape || (event->keyval == GDK_KEY_w && event->state & GDK_CONTROL_MASK))
	{
		panel_code(data, DIALOG_PANEL_CLOSE);
		return TRUE;
	}
	return FALSE;
}

static gboolean panel_configure(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	(void)widget;
	(void)event;
	panel_geometry(data);
	fflush(stdout);
	return FALSE;
}

static void panel_button(Panel *p, unsigned int index, int button)
{
	printf("button %u\n", 4 * (p->revision * DIALOG_PANEL_ITEM_LIMIT + index) + button);
	fflush(stdout);
}

static void bank_primary(GtkButton *widget, gpointer data)
{
	Panel *p = g_object_get_data(G_OBJECT(widget), "panel");
	panel_button(p, GPOINTER_TO_INT(data), DIALOG_PANEL_PRIMARY);
}

static gboolean bank_mouse(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	int index = GPOINTER_TO_INT(data);
	Panel *p = g_object_get_data(G_OBJECT(widget), "panel");
	if (event->button == 3 && (event->state & GDK_SHIFT_MASK))
		gtk_menu_popup_at_pointer(GTK_MENU(p->menu), (GdkEvent *)event);
	else if (event->button == 2 || event->button == 3)
		panel_button(p, index, event->button == 2 ? DIALOG_PANEL_MIDDLE : DIALOG_PANEL_SECONDARY);
	else
		return FALSE;
	return TRUE;
}

static void group_activate(GtkIconView *view, GtkTreePath *path, gpointer data)
{
	(void)view;
	panel_button(data, gtk_tree_path_get_indices(path)[0], DIALOG_PANEL_PRIMARY);
}

static void group_selection(Panel *p)
{
	printf("code %d\n", DIALOG_PANEL_RESET_SELECTION);
	GList *selected = gtk_icon_view_get_selected_items(GTK_ICON_VIEW(p->icon_view));
	for (GList *row = selected; row; row = row->next)
		panel_button(p, gtk_tree_path_get_indices(row->data)[0], DIALOG_PANEL_SELECT);
	g_list_free_full(selected, (GDestroyNotify)gtk_tree_path_free);
}

static void group_remove_response(GtkDialog *question, int response, gpointer data)
{
	Panel *p = data;
	if (response == GTK_RESPONSE_ACCEPT)
	{
		group_selection(p);
		panel_code(p, DIALOG_PANEL_REMOVE);
	}
	gtk_widget_destroy(GTK_WIDGET(question));
}

static void panel_menu_action(GtkMenuItem *item, gpointer data)
{
	Panel *p = data;
	int code = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "action"));

	if (p->kind == DIALOG_PANEL_GROUP && code == DIALOG_PANEL_SELECT_ALL)
		gtk_icon_view_select_all(GTK_ICON_VIEW(p->icon_view));
	else
	{
		if (p->kind == DIALOG_PANEL_GROUP && code == DIALOG_PANEL_REMOVE)
		{
			GList *selected = gtk_icon_view_get_selected_items(GTK_ICON_VIEW(p->icon_view));
			if (!selected)
				return;
			g_list_free_full(selected, (GDestroyNotify)gtk_tree_path_free);
			GtkWidget *question = gtk_message_dialog_new(GTK_WINDOW(p->window),
														 GTK_DIALOG_MODAL,
														 GTK_MESSAGE_QUESTION,
														 GTK_BUTTONS_CANCEL,
														 "Remove the selected shortcuts from this group?");
			gtk_dialog_add_button(GTK_DIALOG(question), "_Remove", GTK_RESPONSE_ACCEPT);
			gtk_window_set_destroy_with_parent(GTK_WINDOW(question), TRUE);
			g_signal_connect(question, "response", G_CALLBACK(group_remove_response), p);
			gtk_widget_show(question);
			return;
		}
		panel_code(p, code);
	}
}

static void panel_menu_item(Panel *p, const char *label, int action)
{
	GtkWidget *item = gtk_menu_item_new_with_mnemonic(label);
	g_object_set_data(G_OBJECT(item), "action", GINT_TO_POINTER(action));
	g_signal_connect(item, "activate", G_CALLBACK(panel_menu_action), p);
	gtk_menu_shell_append(GTK_MENU_SHELL(p->menu), item);
}

static gboolean group_menu(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	Panel *p = data;
	if (event->button != 3)
		return FALSE;
	GtkTreePath *path = gtk_icon_view_get_path_at_pos(GTK_ICON_VIEW(widget), event->x, event->y);
	if (path)
	{
		if (!gtk_icon_view_path_is_selected(GTK_ICON_VIEW(widget), path))
		{
			gtk_icon_view_unselect_all(GTK_ICON_VIEW(widget));
			gtk_icon_view_select_path(GTK_ICON_VIEW(widget), path);
		}
		gtk_tree_path_free(path);
	}
	gtk_menu_popup_at_pointer(GTK_MENU(p->menu), (GdkEvent *)event);
	return TRUE;
}

static void panel_drop(GtkWidget *widget,
					   GdkDragContext *context,
					   int x,
					   int y,
					   GtkSelectionData *selection,
					   unsigned int info,
					   unsigned int time,
					   gpointer data)
{
	Panel *p = data;
	(void)x;
	(void)y;
	(void)info;
	char **uris = gtk_selection_data_get_uris(selection);
	gboolean accepted = FALSE;
	for (char **uri = uris; uri && *uri; ++uri)
	{
		char *machine = NULL;
		char *path = g_filename_from_uri(*uri, &machine, NULL);
		if (path && (!machine || !strcmp(machine, "localhost")) && strlen(path) < CHOOSER_PATH_BYTES)
		{
			char encoded[CHOOSER_PATH_HEX];
			chooser_encode(encoded, path);
			if (p->kind == DIALOG_PANEL_GROUP)
				printf("path %s\n", encoded);
			else
				printf("field %u %s\n", GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(widget), "index")), encoded);
			accepted = TRUE;
		}
		g_free(path);
		g_free(machine);
	}
	if (accepted && p->kind == DIALOG_PANEL_BANK)
		panel_code(p, DIALOG_PANEL_DROP);
	fflush(stdout);
	g_strfreev(uris);
	gtk_drag_finish(context, accepted, FALSE, time);
}

static void panel_drop_target(GtkWidget *widget, Panel *p)
{
	gtk_drag_dest_set(widget, GTK_DEST_DEFAULT_ALL, NULL, 0, GDK_ACTION_COPY);
	gtk_drag_dest_add_uri_targets(widget);
	g_signal_connect(widget, "drag-data-received", G_CALLBACK(panel_drop), p);
}

static void panel_free(gpointer data)
{
	Panel *p = data;
	g_clear_object(&p->model);
	g_free(p->icon);
	g_free(p->file);
	g_free(p);
}

static void panel_destroy_child(GtkWidget *child, gpointer data)
{
	(void)data;
	gtk_widget_destroy(child);
}

GtkWidget *dialog_panel_build(const struct DialogPanel *request)
{
	Panel *p = g_new0(Panel, 1);
	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkWidget *header = gtk_menu_button_new();

	p->kind = request->kind;
	p->columns = CLAMP(request->columns, 1, 128);
	p->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(p->window), request->title);
	gtk_window_set_default_size(GTK_WINDOW(p->window), MAX(request->width, 100), MAX(request->height, 36));
	gtk_window_set_decorated(GTK_WINDOW(p->window), !request->borderless);
	gtk_window_set_role(GTK_WINDOW(p->window),
						request->kind == DIALOG_PANEL_GROUP ? "dopus-icon-group" : "dopus-button-bank");
	if (request->left >= 0 && request->top >= 0)
		gtk_window_move(GTK_WINDOW(p->window), request->left, request->top);
	g_object_set_data_full(G_OBJECT(p->window), "panel", p, panel_free);
	g_signal_connect(p->window, "delete-event", G_CALLBACK(panel_close), p);
	g_signal_connect(p->window, "key-press-event", G_CALLBACK(panel_key), p);
	g_signal_connect(p->window, "configure-event", G_CALLBACK(panel_configure), p);
	gtk_container_add(GTK_CONTAINER(p->window), root);
	p->menu = gtk_menu_new();
	gtk_menu_button_set_popup(GTK_MENU_BUTTON(header), p->menu);
	gtk_widget_set_halign(header, GTK_ALIGN_END);
	gtk_widget_set_tooltip_text(header, "Actions");
	gtk_box_pack_start(GTK_BOX(root), header, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);

	if (request->kind == DIALOG_PANEL_GROUP)
	{
		p->model = gtk_list_store_new(GROUP_COLUMNS, GDK_TYPE_PIXBUF, G_TYPE_STRING);
		p->icon_view = gtk_icon_view_new_with_model(GTK_TREE_MODEL(p->model));
		gtk_icon_view_set_pixbuf_column(GTK_ICON_VIEW(p->icon_view), GROUP_IMAGE);
		gtk_icon_view_set_text_column(GTK_ICON_VIEW(p->icon_view), GROUP_LABEL);
		gtk_icon_view_set_item_width(GTK_ICON_VIEW(p->icon_view), 100);
		gtk_icon_view_set_selection_mode(GTK_ICON_VIEW(p->icon_view), GTK_SELECTION_MULTIPLE);
		g_signal_connect(p->icon_view, "item-activated", G_CALLBACK(group_activate), p);
		g_signal_connect(p->icon_view, "button-press-event", G_CALLBACK(group_menu), p);
		panel_drop_target(p->icon_view, p);
		p->content = p->icon_view;
		panel_menu_item(p, "Select _All", DIALOG_PANEL_SELECT_ALL);
		panel_menu_item(p, "_Remove Shortcuts", DIALOG_PANEL_REMOVE);
		panel_menu_item(p, "_Snapshot Window", DIALOG_PANEL_SNAPSHOT);
		panel_menu_item(p, "_Refresh", DIALOG_PANEL_REFRESH);
		panel_menu_item(p, "_Arrange Icons...", DIALOG_PANEL_EDIT);
	}
	else
	{
		p->grid = gtk_grid_new();
		gtk_grid_set_row_homogeneous(GTK_GRID(p->grid), TRUE);
		gtk_grid_set_column_homogeneous(GTK_GRID(p->grid), TRUE);
		p->content = p->grid;
		panel_menu_item(p, "_Edit Bank...", DIALOG_PANEL_EDIT);
		panel_menu_item(p, "_Open Bank...", DIALOG_PANEL_OPEN);
		panel_menu_item(p, "_Save", DIALOG_PANEL_SAVE);
		panel_menu_item(p, "Save _As...", DIALOG_PANEL_SAVE_AS);
		panel_menu_item(p, "_Iconify", DIALOG_PANEL_ICONIFY);
	}
	panel_menu_item(p, "_Close", DIALOG_PANEL_CLOSE);
	gtk_widget_show_all(p->menu);
	gtk_container_add(GTK_CONTAINER(scroll), p->content);
	return p->window;
}

void dialog_panel_update(GtkWidget *window, const char *line, char *(*utf8)(const char *))
{
	Panel *p = g_object_get_data(G_OBJECT(window), "panel");

	if (g_str_has_prefix(line, "panel-clear "))
	{
		p->revision = g_ascii_strtoull(line + strlen("panel-clear "), NULL, 10);
		if (p->model)
			gtk_list_store_clear(p->model);
		else
			gtk_container_foreach(GTK_CONTAINER(p->grid), panel_destroy_child, NULL);
		p->count = 0;
	}
	else if (!strcmp(line, "panel-ready"))
		gtk_widget_show_all(window);
	else if (g_str_has_prefix(line, "panel-title "))
	{
		char *title = utf8(line + strlen("panel-title "));
		gtk_window_set_title(GTK_WINDOW(window), title);
		g_free(title);
	}
	else if (g_str_has_prefix(line, "panel-icon "))
	{
		g_free(p->icon);
		p->icon = g_strdup(line + strlen("panel-icon "));
	}
	else if (g_str_has_prefix(line, "panel-file "))
	{
		char path[CHOOSER_PATH_BYTES];
		g_free(p->file);
		p->file = chooser_decode(path, line + strlen("panel-file "), sizeof(path)) ? g_strdup(path) : NULL;
	}
	else if (g_str_has_prefix(line, "panel-item "))
	{
		char *label = utf8(line + strlen("panel-item "));
		GdkPixbuf *pixbuf = p->file ? gdk_pixbuf_new_from_file_at_scale(p->file, 48, 48, TRUE, NULL) : NULL;
		if (!pixbuf && p->icon && *p->icon)
			pixbuf =
				gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), p->icon, 48, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
		if (p->model)
		{
			GtkTreeIter row;
			gtk_list_store_insert_with_values(p->model, &row, -1, GROUP_IMAGE, pixbuf, GROUP_LABEL, label, -1);
		}
		else
		{
			GtkWidget *button = gtk_button_new_with_label(label);
			if (pixbuf)
			{
				gtk_button_set_image(GTK_BUTTON(button), gtk_image_new_from_pixbuf(pixbuf));
				gtk_button_set_always_show_image(GTK_BUTTON(button), TRUE);
			}
			g_object_set_data(G_OBJECT(button), "panel", p);
			g_object_set_data(G_OBJECT(button), "index", GUINT_TO_POINTER(p->count));
			g_signal_connect(button, "clicked", G_CALLBACK(bank_primary), GINT_TO_POINTER(p->count));
			g_signal_connect(button, "button-press-event", G_CALLBACK(bank_mouse), GINT_TO_POINTER(p->count));
			panel_drop_target(button, p);
			gtk_widget_set_hexpand(button, TRUE);
			gtk_widget_set_vexpand(button, TRUE);
			gtk_grid_attach(GTK_GRID(p->grid), button, p->count % p->columns, p->count / p->columns, 1, 1);
		}
		++p->count;
		g_free(label);
		g_clear_pointer(&p->file, g_free);
		g_clear_object(&pixbuf);
	}
}
