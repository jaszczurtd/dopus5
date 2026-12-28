/* Directory Opus 5, AxRT (Linux) port. */
#include "linux_dialog_panel.h"
#include "linux_dialog_lister.h"
#include "linux_filechooser_protocol.h"
#include <gdk/gdkx.h>
#include <X11/extensions/shape.h>
#include <stdio.h>
#include <string.h>

enum { GROUP_IMAGE, GROUP_LABEL, GROUP_COLUMNS };

typedef struct
{
	GtkWidget *window, *content, *icon_view, *grid, *menu, *scroll, *header;
	GtkListStore *model;
	unsigned int count, revision, foreground, background;
	guint shape_idle;
	int kind, columns, font_pixels;
	gboolean button_colours, flat_buttons, fitted;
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
	Panel *p = data;
	if (p->kind == DIALOG_PANEL_BANK &&
		(event->keyval == GDK_KEY_Menu || (event->keyval == GDK_KEY_F10 && event->state & GDK_SHIFT_MASK)))
	{
		GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(widget));
		gtk_menu_popup_at_widget(GTK_MENU(p->menu),
								 focus ? focus : widget,
								 GDK_GRAVITY_SOUTH_WEST,
								 GDK_GRAVITY_NORTH_WEST,
								 (GdkEvent *)event);
		return TRUE;
	}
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
	if (event->button == 1 && (event->state & GDK_MOD1_MASK))
		gtk_window_begin_move_drag(GTK_WINDOW(p->window), event->button, event->x_root, event->y_root, event->time);
	else if (event->button == 3 && (event->state & GDK_SHIFT_MASK))
		gtk_menu_popup_at_pointer(GTK_MENU(p->menu), (GdkEvent *)event);
	else if (event->button == 2 || event->button == 3)
		panel_button(p, index, event->button == 2 ? DIALOG_PANEL_MIDDLE : DIALOG_PANEL_SECONDARY);
	else
		return FALSE;
	return TRUE;
}

static gboolean bank_grip_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	Panel *p = data;
	(void)widget;
	if (event->button == 1)
		gtk_window_begin_move_drag(GTK_WINDOW(p->window), event->button, event->x_root, event->y_root, event->time);
	else if (event->button == 3)
		gtk_menu_popup_at_pointer(GTK_MENU(p->menu), (GdkEvent *)event);
	else
		return FALSE;
	return TRUE;
}

static void bank_grip_cursor(GtkWidget *widget, gpointer data)
{
	(void)data;
	GdkCursor *cursor = gdk_cursor_new_for_display(gtk_widget_get_display(widget), GDK_FLEUR);
	gdk_window_set_cursor(gtk_widget_get_window(widget), cursor);
	g_object_unref(cursor);
}

static gboolean bank_grip_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
	int width = gtk_widget_get_allocated_width(widget), height = gtk_widget_get_allocated_height(widget);
	int length = MIN(32, width - 4), x = (width - length) / 2, y = (height - 5) / 2;
	(void)data;
	gtk_render_background(gtk_widget_get_style_context(widget), cr, 0, 0, width, height);
	for (int i = 0; i < 2; ++i)
	{
		cairo_set_source_rgba(cr, 0, 0, 0, 0.50);
		cairo_rectangle(cr, x, y + 3 * i, length, 1);
		cairo_fill(cr);
		cairo_set_source_rgba(cr, 1, 1, 1, 0.85);
		cairo_rectangle(cr, x, y + 3 * i + 1, length, 1);
		cairo_fill(cr);
	}
	return FALSE;
}

static void bank_edit_clicked(GtkButton *widget, gpointer data)
{
	(void)widget;
	panel_code(data, DIALOG_PANEL_EDIT);
}

static GtkWidget *bank_header(Panel *p)
{
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *grip = gtk_drawing_area_new();
	GtkWidget *edit = gtk_button_new();
	GtkWidget *image = gtk_image_new_from_icon_name("document-edit-symbolic", GTK_ICON_SIZE_MENU);
	GtkCssProvider *style = gtk_css_provider_new();
	gtk_css_provider_load_from_data(
		style,
		"* { background-color: @theme_bg_color; }"
		"button { min-width: 0; min-height: 0; padding: 0 3px; margin: 0; border-radius: 0; }",
		-1,
		NULL);
	gtk_style_context_add_provider(
		gtk_widget_get_style_context(grip), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	gtk_style_context_add_provider(
		gtk_widget_get_style_context(edit), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(style);
	gtk_widget_set_size_request(grip, 24, 16);
	gtk_widget_add_events(grip, GDK_BUTTON_PRESS_MASK);
	gtk_widget_set_tooltip_text(grip, "Drag to move this bank. Right-click for actions.");
	g_signal_connect(grip, "draw", G_CALLBACK(bank_grip_draw), NULL);
	g_signal_connect(grip, "realize", G_CALLBACK(bank_grip_cursor), NULL);
	g_signal_connect(grip, "button-press-event", G_CALLBACK(bank_grip_press), p);
	gtk_image_set_pixel_size(GTK_IMAGE(image), 12);
	gtk_container_add(GTK_CONTAINER(edit), image);
	gtk_widget_set_tooltip_text(edit, "Edit this button bank");
	atk_object_set_name(gtk_widget_get_accessible(edit), "Edit this button bank");
	g_signal_connect(edit, "clicked", G_CALLBACK(bank_edit_clicked), p);
	gtk_box_pack_start(GTK_BOX(bar), grip, TRUE, TRUE, 0);
	gtk_box_pack_end(GTK_BOX(bar), edit, FALSE, FALSE, 0);
	return bar;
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
	gboolean accepted = uris && uris[0];
	char *parent = NULL;
	for (char **uri = uris; uri && *uri; ++uri)
	{
		char *machine = NULL;
		char *path = g_filename_from_uri(*uri, &machine, NULL);
		accepted = path && (!machine || !strcmp(machine, "localhost")) &&
				   chooser_path_fits(path, DIALOG_PANEL_PATH_BYTES, FALSE);
		g_free(machine);
		if (accepted && p->kind == DIALOG_PANEL_BANK)
		{
			size_t len = strlen(path);
			while (len > 1 && path[len - 1] == '/')
				path[--len] = 0;
			char *folder = g_path_get_dirname(path);
			/* A bank runs all leaf names in one source directory. */
			accepted = len > 1 && (!parent || !strcmp(parent, folder)) &&
					   g_file_test(path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK);
			g_free(parent);
			parent = folder;
		}
		if (!accepted)
		{
			g_free(path);
			break;
		}
		g_free(*uri);
		*uri = path;
	}
	g_free(parent);
	for (char **path = uris; accepted && *path; ++path)
	{
		char encoded[2 * DIALOG_PANEL_PATH_BYTES + 1];
		chooser_encode(encoded, *path);
		if (p->kind == DIALOG_PANEL_GROUP)
			printf("path %s\n", encoded);
		else
		{
			unsigned int field = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(widget), "index")) * DIALOG_DROP_STRIDE;
			if (g_file_test(*path, G_FILE_TEST_IS_DIR))
				field |= DIALOG_DROP_DIR;
			if (g_file_test(*path, G_FILE_TEST_IS_SYMLINK))
				field |= DIALOG_DROP_LINK;
			printf("field %u %s\n", field, encoded);
		}
	}
	if (accepted && p->kind == DIALOG_PANEL_BANK)
		panel_code(p, DIALOG_PANEL_DROP);
	fflush(stdout);
	g_strfreev(uris);
	gtk_drag_finish(context, accepted, FALSE, time);
}

static void panel_drop_target(GtkWidget *widget, Panel *p)
{
	gtk_drag_dest_set(widget, GTK_DEST_DEFAULT_MOTION | GTK_DEST_DEFAULT_HIGHLIGHT, NULL, 0, GDK_ACTION_COPY);
	gtk_drag_dest_add_uri_targets(widget);
	g_signal_connect(widget, "drag-drop", G_CALLBACK(dialog_request_drop), NULL);
	g_signal_connect(widget, "drag-data-received", G_CALLBACK(panel_drop), p);
}

static void panel_free(gpointer data)
{
	Panel *p = data;
	if (p->shape_idle)
		g_source_remove(p->shape_idle);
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

static gboolean bank_widget_rect(Panel *p, GtkWidget *widget, GdkRectangle *rect)
{
	if (!gtk_widget_get_mapped(widget) ||
		!gtk_widget_translate_coordinates(widget, p->window, 0, 0, &rect->x, &rect->y))
		return FALSE;
	rect->width = gtk_widget_get_allocated_width(widget);
	rect->height = gtk_widget_get_allocated_height(widget);
	return TRUE;
}

static void bank_shape_add(Panel *p, cairo_region_t *region, GtkWidget *widget, const GdkRectangle *clip)
{
	GdkRectangle rect;
	if (bank_widget_rect(p, widget, &rect) && (!clip || gdk_rectangle_intersect(&rect, clip, &rect)))
		cairo_region_union_rectangle(region, &rect);
}

/* Shaping the X window leaves the desktop visible and clickable between
   cells, with or without a compositor. Clip buttons to the visible area. */
static gboolean bank_shape(gpointer data)
{
	Panel *p = data;
	GdkWindow *window = gtk_widget_get_window(p->window);
	p->shape_idle = 0;
	if (!GDK_IS_X11_WINDOW(window))
		return G_SOURCE_REMOVE;

	cairo_region_t *region = cairo_region_create();
	GtkScrolledWindow *scroll = GTK_SCROLLED_WINDOW(p->scroll);
	GdkRectangle clip;
	if (bank_widget_rect(p, gtk_bin_get_child(GTK_BIN(p->scroll)), &clip))
	{
		GList *buttons = gtk_container_get_children(GTK_CONTAINER(p->grid));
		for (GList *row = buttons; row; row = row->next)
			if (GTK_IS_BUTTON(row->data))
				bank_shape_add(p, region, row->data, &clip);
		g_list_free(buttons);
	}
	bank_shape_add(p, region, gtk_scrolled_window_get_hscrollbar(scroll), NULL);
	bank_shape_add(p, region, gtk_scrolled_window_get_vscrollbar(scroll), NULL);
	bank_shape_add(p, region, p->header, NULL);
	// Set the bounding shape on the toplevel X window. The GDK shape of a
	// client-decorated window can be replaced when GTK lays out its frame.
	int count = cairo_region_num_rectangles(region);
	int scale = gdk_window_get_scale_factor(window);
	XRectangle *rects = g_new(XRectangle, count);
	for (int i = 0; i < count; ++i)
	{
		cairo_rectangle_int_t rect;
		cairo_region_get_rectangle(region, i, &rect);
		rects[i] = (XRectangle){rect.x * scale, rect.y * scale, rect.width * scale, rect.height * scale};
	}
	Display *display = GDK_WINDOW_XDISPLAY(window);
	XShapeCombineRectangles(display, GDK_WINDOW_XID(window), ShapeBounding, 0, 0, rects, count, ShapeSet, YXBanded);
	XFlush(display);
	g_free(rects);
	cairo_region_destroy(region);
	return G_SOURCE_REMOVE;
}

static void bank_queue_shape(Panel *p)
{
	if (!p->shape_idle)
		p->shape_idle = g_idle_add(bank_shape, p);
}

static void bank_size_allocate(GtkWidget *widget, GtkAllocation *allocation, gpointer data)
{
	(void)widget;
	(void)allocation;
	bank_queue_shape(data);
}

static void bank_scroll(GtkAdjustment *adjustment, gpointer data)
{
	(void)adjustment;
	bank_queue_shape(data);
}

static void bank_style(GtkWidget *button, Panel *p)
{
	GtkCssProvider *provider = gtk_css_provider_new();
	char css[768];
	snprintf(css,
			 sizeof(css),
			 "button { color: #%06x; background-color: #%06x; background-image: none; "
			 "font-size: %dpx; min-height: 0; %s "
			 "border-radius: 0; box-shadow: none; text-shadow: none; transition: none; } "
			 "button:hover { background-color: shade(#%06x, 1.15); } "
			 "button:active { background-color: shade(#%06x, 0.85); "
			 "border-color: rgba(0,0,0,0.65) rgba(255,255,255,0.75) rgba(255,255,255,0.75) rgba(0,0,0,0.65); }",
			 p->foreground,
			 p->background,
			 p->font_pixels,
			 p->flat_buttons
				 ? "border: none; padding: 1px 4px;"
				 : "padding: 0 3px; border: 1px solid; "
				   "border-color: rgba(255,255,255,0.75) rgba(0,0,0,0.65) rgba(0,0,0,0.65) rgba(255,255,255,0.75);",
			 p->background,
			 p->background);
	gtk_css_provider_load_from_data(provider, css, -1, NULL);
	gtk_style_context_add_provider(
		gtk_widget_get_style_context(button), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(provider);
}

static void bank_fit(Panel *p)
{
	GtkWindow *window = GTK_WINDOW(p->window);
	GdkDisplay *display = gtk_widget_get_display(p->window);
	GdkRectangle workarea;
	GtkRequisition grid, header;
	int x, y, width, height;

	gtk_window_get_position(window, &x, &y);
	GdkMonitor *monitor = gdk_display_get_monitor_at_point(display, x, y);
	if (!monitor)
		return;

	gdk_monitor_get_workarea(monitor, &workarea);
	gtk_widget_show_all(p->grid);
	gtk_widget_get_preferred_size(p->grid, NULL, &grid);
	gtk_widget_get_preferred_size(p->header, NULL, &header);
	gboolean fits = MAX(grid.width, header.width) <= workarea.width && grid.height + header.height <= workarea.height;
	GtkPolicyType policy = fits ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC;
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(p->scroll), policy, policy);

	gboolean mapped = gtk_widget_get_mapped(p->window);
	if (mapped)
		gtk_window_get_size(window, &width, &height);
	else
		gtk_window_get_default_size(window, &width, &height);

	int wanted_width = MIN(MAX(width, MAX(grid.width, header.width)), workarea.width);
	int wanted_height = MIN(MAX(height, grid.height + header.height), workarea.height);

	if (!fits)
		wanted_width = width;
	if (!mapped)
		gtk_window_set_default_size(window, wanted_width, wanted_height);
	else if (fits && (wanted_width > width || wanted_height > height))
		gtk_window_resize(window, wanted_width, wanted_height);

	// A saved position near an edge must leave the entire bank accessible.
	if (fits && (!p->fitted || wanted_width > width || wanted_height > height))
	{
		int left = CLAMP(x, workarea.x, workarea.x + workarea.width - wanted_width);
		int top = CLAMP(y, workarea.y, workarea.y + workarea.height - wanted_height);
		if (left != x || top != y)
			gtk_window_move(window, left, top);
	}
	p->fitted = fits;
}

GtkWidget *dialog_panel_build(const struct DialogPanel *request)
{
	if (request->kind == DIALOG_PANEL_LISTER)
		return dialog_lister_build(request);

	Panel *p = g_new0(Panel, 1);
	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	p->kind = request->kind;
	p->scroll = scroll;
	p->flat_buttons = (request->flags & DIALOG_PANEL_FLAT_BUTTONS) != 0;
	p->columns = CLAMP(request->columns, 1, 128);
	p->font_pixels = CLAMP(request->font_pixels, 8, 96);
	p->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	if (request->kind == DIALOG_PANEL_BANK)
	{
		// Tell the compositor that the frame has its own alpha channel.
		// An RGB toplevel can get a rectangular shadow over its empty cells.
		GdkVisual *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(p->window));
		if (visual)
			gtk_widget_set_visual(p->window, visual);
		gtk_widget_set_app_paintable(p->window, TRUE);
		gtk_window_set_skip_taskbar_hint(GTK_WINDOW(p->window), TRUE);
	}
	gtk_window_set_title(GTK_WINDOW(p->window), request->title);
	gtk_window_set_default_size(GTK_WINDOW(p->window), MAX(request->width, 100), MAX(request->height, 36));
	gtk_window_set_decorated(GTK_WINDOW(p->window),
							 request->kind == DIALOG_PANEL_GROUP && !(request->flags & DIALOG_PANEL_NO_FRAME));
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

	if (request->kind == DIALOG_PANEL_GROUP)
	{
		p->header = gtk_menu_button_new();
		gtk_menu_button_set_popup(GTK_MENU_BUTTON(p->header), p->menu);
		gtk_widget_set_halign(p->header, GTK_ALIGN_END);
		gtk_widget_set_tooltip_text(p->header, "Actions");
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
		p->header = bank_header(p);
		gtk_menu_attach_to_widget(GTK_MENU(p->menu), p->window, NULL);
		p->grid = gtk_grid_new();
		gtk_grid_set_row_homogeneous(GTK_GRID(p->grid), TRUE);
		gtk_grid_set_column_homogeneous(GTK_GRID(p->grid), TRUE);
		p->content = p->grid;
		gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scroll), FALSE);
		g_signal_connect(scroll, "size-allocate", G_CALLBACK(bank_size_allocate), p);
		g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroll)),
						 "value-changed",
						 G_CALLBACK(bank_scroll),
						 p);
		g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll)),
						 "value-changed",
						 G_CALLBACK(bank_scroll),
						 p);
		panel_menu_item(p, "_Edit Bank...", DIALOG_PANEL_EDIT);
		panel_menu_item(p, "_Open Bank...", DIALOG_PANEL_OPEN);
		panel_menu_item(p, "_Save", DIALOG_PANEL_SAVE);
		panel_menu_item(p, "Save _As...", DIALOG_PANEL_SAVE_AS);
		panel_menu_item(p, "_Iconify", DIALOG_PANEL_ICONIFY);
	}
	panel_menu_item(p, "_Close", DIALOG_PANEL_CLOSE);
	gtk_widget_show_all(p->menu);
	gtk_box_pack_start(GTK_BOX(root), p->header, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(scroll), p->content);
	return p->window;
}

static void panel_update(Panel *p, GtkWidget *window, const char *line, char *(*utf8)(const char *))
{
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
	{
		if (!p->model)
		{
			gtk_widget_show_all(p->header);
			bank_fit(p);
			bank_queue_shape(p);
		}
		gtk_widget_show_all(window);
	}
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
	else if (g_str_has_prefix(line, "panel-colours "))
		p->button_colours = sscanf(line + strlen("panel-colours "), "%6x %6x", &p->foreground, &p->background) == 2;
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
			gboolean present = p->button_colours || *label || pixbuf;
			GtkWidget *button = present ? gtk_button_new_with_label(label) : gtk_drawing_area_new();
			if (present)
			{
				if (pixbuf)
				{
					gtk_button_set_image(GTK_BUTTON(button), gtk_image_new_from_pixbuf(pixbuf));
					gtk_button_set_always_show_image(GTK_BUTTON(button), TRUE);
				}
				if (p->button_colours)
					bank_style(button, p);
				g_object_set_data(G_OBJECT(button), "panel", p);
				g_object_set_data(G_OBJECT(button), "index", GUINT_TO_POINTER(p->count));
				g_signal_connect(button, "clicked", G_CALLBACK(bank_primary), GINT_TO_POINTER(p->count));
				g_signal_connect(button, "button-press-event", G_CALLBACK(bank_mouse), GINT_TO_POINTER(p->count));
				panel_drop_target(button, p);
			}
			gtk_widget_set_hexpand(button, TRUE);
			gtk_widget_set_vexpand(button, TRUE);
			gtk_grid_attach(GTK_GRID(p->grid), button, p->count % p->columns, p->count / p->columns, 1, 1);
		}
		++p->count;
		p->button_colours = FALSE;
		g_free(label);
		g_clear_pointer(&p->file, g_free);
		g_clear_object(&pixbuf);
	}
}

void dialog_panel_update(GtkWidget *window, const char *line, char *(*utf8)(const char *))
{
	Panel *p = g_object_get_data(G_OBJECT(window), "panel");

	if (p)
		panel_update(p, window, line, utf8);
	else
		dialog_lister_update(window, line);
}
