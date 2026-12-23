/* Directory Opus 5, AxRT (Linux) port. */
#include "linux_dialog_viewer.h"
#include "linux_dialog_ilbm.h"
#include <gdk/gdkx.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
	GtkWidget *window, *view, *search_bar, *entry, *toolbar;
	GMappedFile *file;
	GdkPixbufAnimation *animation;
	GdkPixbufAnimationIter *frame;
	GtkTextTag *foreground[8], *background[8], *bold, *italic, *underline;
	char *text, *initial_search, *path;
	gsize offset, text_size;
	guint idle, tick;
	int fg, bg, style;
	int auto_width, auto_height;
	double scale, window_scale;
	GdkRectangle window_position;
	gboolean hex, ansi, next, fit, fullscreen;
} Viewer;

static void viewer_free(gpointer data)
{
	Viewer *v = data;

	if (v->idle)
		g_source_remove(v->idle);
	if (v->tick)
		g_source_remove(v->tick);
	g_clear_pointer(&v->file, g_mapped_file_unref);
	g_clear_object(&v->frame);
	g_clear_object(&v->animation);
	g_free(v->text);
	g_free(v->initial_search);
	g_free(v->path);
	g_free(v);
}

static void viewer_exit(int result)
{
	printf("code %d\n", result);
	fflush(stdout);
	gtk_main_quit();
}

static gboolean viewer_close(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	(void)widget;
	(void)event;
	(void)data;
	viewer_exit(LINUX_VIEWER_CLOSE);
	return TRUE;
}

static void viewer_next(GtkButton *button, gpointer data)
{
	(void)button;
	(void)data;
	viewer_exit(LINUX_VIEWER_NEXT);
}

static void viewer_find(Viewer *v, gboolean backward, gboolean restart)
{
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->view));
	GtkTextIter from, to, start, end;
	const char *query = gtk_entry_get_text(GTK_ENTRY(v->entry));

	if (!*query)
		return;
	if (!gtk_text_buffer_get_selection_bounds(buffer, &from, &to))
	{
		gtk_text_buffer_get_iter_at_mark(buffer, &from, gtk_text_buffer_get_insert(buffer));
		to = from;
	}
	GtkTextIter iter = backward ? from : restart ? from : to;
	gboolean found =
		backward ? gtk_text_iter_backward_search(&iter, query, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &start, &end, NULL)
				 : gtk_text_iter_forward_search(&iter, query, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &start, &end, NULL);
	if (!found)
	{
		if (backward)
			gtk_text_buffer_get_end_iter(buffer, &iter);
		else
			gtk_text_buffer_get_start_iter(buffer, &iter);
		found = backward
					? gtk_text_iter_backward_search(&iter, query, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &start, &end, NULL)
					: gtk_text_iter_forward_search(&iter, query, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &start, &end, NULL);
	}
	if (found)
	{
		gtk_text_buffer_select_range(buffer, &start, &end);
		gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(v->view), &start, 0.1, FALSE, 0, 0);
	}
	else
		gtk_widget_error_bell(v->entry);
}

static void viewer_find_next(GtkEntry *entry, gpointer data)
{
	(void)entry;
	viewer_find(data, FALSE, FALSE);
}

static void viewer_sgr(Viewer *v, const char *from, const char *end)
{
	while (from <= end)
	{
		int value = 0;
		while (from < end && g_ascii_isdigit(*from))
		{
			value = MIN(1000, value * 10 + *from - '0');
			++from;
		}
		if (value == 0)
		{
			v->fg = v->bg = -1;
			v->style = 0;
		}
		else if (value >= 30 && value <= 37)
			v->fg = value - 30;
		else if (value >= 40 && value <= 47)
			v->bg = value - 40;
		else if (value == 39)
			v->fg = -1;
		else if (value == 49)
			v->bg = -1;
		else if (value == 1 || value == 3 || value == 4)
			v->style |= 1 << value;
		else if (value == 22 || value == 23 || value == 24)
			v->style &= ~(1 << (value == 22 ? 1 : value - 20));
		if (from == end || *from++ != ';')
			break;
	}
}

static void viewer_text_run(Viewer *v, GtkTextBuffer *buffer, GtkTextIter *end, const char *text, gsize length)
{
	int offset = gtk_text_iter_get_offset(end);
	gtk_text_buffer_insert(buffer, end, text, length);
	if (v->ansi && (v->fg >= 0 || v->bg >= 0 || v->style))
	{
		GtkTextIter start;
		gtk_text_buffer_get_iter_at_offset(buffer, &start, offset);
		if (v->fg >= 0)
			gtk_text_buffer_apply_tag(buffer, v->foreground[v->fg], &start, end);
		if (v->bg >= 0)
			gtk_text_buffer_apply_tag(buffer, v->background[v->bg], &start, end);
		if (v->style & (1 << 1))
			gtk_text_buffer_apply_tag(buffer, v->bold, &start, end);
		if (v->style & (1 << 3))
			gtk_text_buffer_apply_tag(buffer, v->italic, &start, end);
		if (v->style & (1 << 4))
			gtk_text_buffer_apply_tag(buffer, v->underline, &start, end);
	}
}

static void viewer_text_chunk(Viewer *v, GtkTextBuffer *buffer, GtkTextIter *end, const char *limit)
{
	const char *cursor = v->text + v->offset, *run = cursor;
	const char *file_end = v->text + v->text_size;

	while (cursor < limit)
	{
		int escape = *cursor == '\x1b' ? 1 : *cursor == '\xc2' && cursor + 1 < file_end && cursor[1] == '\x9b' ? 2 : 0;
		if (!escape && *cursor != '\r')
		{
			++cursor;
			continue;
		}
		if (cursor > run)
			viewer_text_run(v, buffer, end, run, cursor - run);
		if (escape)
		{
			cursor += escape;
			if (escape == 1 && cursor < file_end && *cursor == '[')
				++cursor;
			const char *params = cursor;
			while (cursor < file_end && (*cursor == ';' || g_ascii_isdigit(*cursor)))
				++cursor;
			if (cursor < file_end && g_ascii_isalpha(*cursor))
			{
				if (*cursor == 'm' && v->ansi)
					viewer_sgr(v, params, cursor);
				++cursor;
			}
		}
		else
		{
			++cursor;
			if (cursor == file_end || *cursor != '\n')
				viewer_text_run(v, buffer, end, "\n", 1);
		}
		run = cursor;
	}
	if (cursor > run)
		viewer_text_run(v, buffer, end, run, cursor - run);
	v->offset = cursor - v->text;
}

static gboolean viewer_fill(gpointer data)
{
	Viewer *v = data;
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->view));
	GtkTextIter end;

	gtk_text_buffer_get_end_iter(buffer, &end);
	if (v->hex)
	{
		const unsigned char *bytes = (const unsigned char *)g_mapped_file_get_contents(v->file);
		gsize size = g_mapped_file_get_length(v->file);
		GString *lines = g_string_sized_new(32000);
		for (int line = 0; line < 384 && v->offset < size; ++line, v->offset += 16)
		{
			gsize count = MIN(16, size - v->offset);
			g_string_append_printf(lines, "%08" G_GSIZE_MODIFIER "x  ", v->offset);
			for (gsize i = 0; i < 16; ++i)
			{
				if (i < count)
					g_string_append_printf(lines, "%02x ", bytes[v->offset + i]);
				else
					g_string_append(lines, "   ");
			}
			g_string_append(lines, " |");
			for (gsize i = 0; i < count; ++i)
			{
				unsigned char c = bytes[v->offset + i];
				g_string_append_c(lines, c >= ' ' && c < 127 ? c : '.');
			}
			g_string_append(lines, "|\n");
		}
		gtk_text_buffer_insert(buffer, &end, lines->str, lines->len);
		g_string_free(lines, TRUE);
		if (v->offset < size)
			return G_SOURCE_CONTINUE;
	}
	else
	{
		gsize next = MIN(v->offset + 32768, v->text_size);
		while (next < v->text_size && ((unsigned char)v->text[next] & 0xc0) == 0x80)
			++next;
		viewer_text_chunk(v, buffer, &end, v->text + next);
		if (v->offset < v->text_size)
			return G_SOURCE_CONTINUE;
	}
	v->idle = 0;
	if (v->initial_search && *v->initial_search)
	{
		gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(v->search_bar), TRUE);
		gtk_entry_set_text(GTK_ENTRY(v->entry), v->initial_search);
		viewer_find(v, FALSE, TRUE);
		g_clear_pointer(&v->initial_search, g_free);
	}
	return G_SOURCE_REMOVE;
}

static void viewer_text_mode(Viewer *v, gboolean hex)
{
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->view));
	if (v->idle)
		g_source_remove(v->idle);
	v->hex = hex;
	v->offset = 0;
	v->fg = v->bg = -1;
	v->style = 0;
	gtk_text_buffer_set_text(buffer, "", 0);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(v->view), hex ? GTK_WRAP_NONE : GTK_WRAP_WORD_CHAR);
	v->idle = g_idle_add(viewer_fill, v);
}

static GdkPixbufAnimation *viewer_load_image(const char *path)
{
	GdkPixbufAnimation *animation = gdk_pixbuf_animation_new_from_file(path, NULL);
	if (animation)
		return animation;

	// GdkPixbuf has no built-in ILBM loader. Give a still image the same
	// playback and display path as the other formats.
	g_autoptr(GMappedFile) file = g_mapped_file_new(path, FALSE, NULL);
	if (!file)
		return NULL;
	g_autoptr(GdkPixbuf) image =
		dialog_ilbm_decode((const guint8 *)g_mapped_file_get_contents(file), g_mapped_file_get_length(file));
	if (!image)
		return NULL;
	GdkPixbufSimpleAnim *still =
		gdk_pixbuf_simple_anim_new(gdk_pixbuf_get_width(image), gdk_pixbuf_get_height(image), 1.);
	gdk_pixbuf_simple_anim_add_frame(still, image);
	return GDK_PIXBUF_ANIMATION(still);
}

// Scale is in device pixels. GTK allocations are in logical pixels.
static double viewer_image_scale(Viewer *v)
{
	if (!v->fit)
		return v->scale;
	double x = (double)gtk_widget_get_allocated_width(v->view) / gdk_pixbuf_animation_get_width(v->animation);
	double y = (double)gtk_widget_get_allocated_height(v->view) / gdk_pixbuf_animation_get_height(v->animation);
	return MIN(x, y) * gtk_widget_get_scale_factor(v->view);
}

static gboolean viewer_image_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
	Viewer *v = data;
	GdkPixbuf *pixbuf = gdk_pixbuf_animation_iter_get_pixbuf(v->frame);
	int width = gdk_pixbuf_get_width(pixbuf), height = gdk_pixbuf_get_height(pixbuf);
	int w = gtk_widget_get_allocated_width(widget), h = gtk_widget_get_allocated_height(widget);
	int density = gtk_widget_get_scale_factor(widget);
	double zoom = viewer_image_scale(v), scale = zoom / density;

	cairo_translate(cr,
					MAX(0., floor((w * density - width * zoom) / 2) / density),
					MAX(0., floor((h * density - height * zoom) / 2) / density));
	cairo_scale(cr, scale, scale);
	gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
	if (zoom >= 1.)
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	return FALSE;
}

static gboolean viewer_image_tick(gpointer data)
{
	Viewer *v = data;
	v->tick = 0;
	if (gdk_pixbuf_animation_iter_advance(v->frame, NULL))
		gtk_widget_queue_draw(v->view);
	int delay = gdk_pixbuf_animation_iter_get_delay_time(v->frame);
	if (delay >= 0)
		v->tick = g_timeout_add(MAX(16, delay), viewer_image_tick, v);
	return G_SOURCE_REMOVE;
}

static void viewer_scale(Viewer *v, double scale)
{
	int width = gdk_pixbuf_animation_get_width(v->animation), height = gdk_pixbuf_animation_get_height(v->animation);
	v->fit = scale == 0.;
	v->scale = v->fit ? 1. : CLAMP(scale, 1. / MAX(width, height), 64.);
	double logical = v->scale / gtk_widget_get_scale_factor(v->view);
	gtk_widget_set_size_request(v->view, v->fit ? -1 : ceil(width * logical), v->fit ? -1 : ceil(height * logical));
	gtk_widget_queue_draw(v->view);
}

static void viewer_picture_size(Viewer *v)
{
	// Leave room for the window frame on screens smaller than the picture.
	int width, height, tools;
	gtk_widget_get_size_request(v->view, &width, &height);
	gtk_widget_get_preferred_height(v->toolbar, &tools, NULL);
	GdkDisplay *display = gtk_widget_get_display(v->window);
	GdkWindow *window = gtk_widget_get_window(v->window);
	GdkMonitor *monitor =
		window ? gdk_display_get_monitor_at_window(display, window) : gdk_display_get_primary_monitor(display);
	if (monitor)
	{
		GdkRectangle work;
		gdk_monitor_get_workarea(monitor, &work);
		width = MIN(width, MAX(1, work.width - 24));
		height = MIN(height, MAX(1, work.height - tools - 64));
	}
	v->auto_width = width;
	v->auto_height = height + tools;
}

// Keep the entire picture in view on zoom until the user sizes the
// window. A custom window and fullscreen have a fixed viewport.
static void viewer_zoom(Viewer *v, double scale)
{
	GtkWindow *window = GTK_WINDOW(v->window);
	int width, height;
	gtk_window_get_size(window, &width, &height);
	gboolean resize = !v->fullscreen && !v->fit && !gtk_window_is_maximized(window) && width == v->auto_width &&
					  height == v->auto_height;
	viewer_scale(v, scale);
	if (resize)
	{
		viewer_picture_size(v);
		gtk_window_resize(window, v->auto_width, v->auto_height);
	}
}

// A bare X server has no window manager to honour a fullscreen request.
static void viewer_fullscreen(Viewer *v)
{
	GtkWindow *window = GTK_WINDOW(v->window);
	GdkScreen *screen = gtk_widget_get_screen(v->window);
	v->fullscreen = !v->fullscreen;
	gtk_widget_set_visible(v->toolbar, !v->fullscreen);
	if (v->fullscreen)
		v->window_scale = v->fit ? 0. : v->scale;
	viewer_scale(v, v->fullscreen ? 0. : v->window_scale);
	if (GDK_IS_X11_SCREEN(screen) &&
		!gdk_x11_screen_supports_net_wm_hint(screen, gdk_atom_intern_static_string("_NET_WM_STATE_FULLSCREEN")))
	{
		GdkRectangle area = v->window_position;
		if (v->fullscreen)
		{
			GdkDisplay *display = gtk_widget_get_display(v->window);
			GdkMonitor *monitor = gdk_display_get_monitor_at_window(display, gtk_widget_get_window(v->window));
			gtk_window_get_position(window, &v->window_position.x, &v->window_position.y);
			gtk_window_get_size(window, &v->window_position.width, &v->window_position.height);
			gdk_monitor_get_geometry(monitor, &area);
		}
		gtk_window_move(window, area.x, area.y);
		gtk_window_resize(window, area.width, area.height);
	}
	else if (v->fullscreen)
		gtk_window_fullscreen(window);
	else
		gtk_window_unfullscreen(window);
}

static gboolean viewer_image_key(Viewer *v, guint key)
{
	switch (key)
	{
	case GDK_KEY_plus:
	case GDK_KEY_equal:
	case GDK_KEY_KP_Add:
		viewer_zoom(v, viewer_image_scale(v) * 1.25);
		break;
	case GDK_KEY_minus:
	case GDK_KEY_KP_Subtract:
		viewer_zoom(v, viewer_image_scale(v) / 1.25);
		break;
	case GDK_KEY_1:
	case GDK_KEY_KP_1:
		viewer_zoom(v, 1.);
		break;
	case GDK_KEY_f:
		viewer_scale(v, 0.);
		break;
	case GDK_KEY_F11:
		viewer_fullscreen(v);
		break;
	case GDK_KEY_Page_Down:
		viewer_exit(LINUX_VIEWER_NEXT);
		break;
	case GDK_KEY_q:
		viewer_exit(LINUX_VIEWER_SELECT);
		break;
	case GDK_KEY_Delete:
		viewer_exit(LINUX_VIEWER_DELETE);
		break;
	default:
		return FALSE;
	}
	return TRUE;
}

static void viewer_image_click(GtkToolButton *button, gpointer data)
{
	viewer_image_key(data, GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "key")));
}

// Keep the mnemonics of the text buttons even when their tools are under
// the toolbar's overflow arrow.
static guint viewer_image_mnemonic(Viewer *v, guint key)
{
	if (key == GDK_KEY_i)
		return GDK_KEY_plus;
	if (key == GDK_KEY_o)
		return GDK_KEY_minus;
	if (key == (v->next ? GDK_KEY_n : GDK_KEY_d))
		return GDK_KEY_Page_Down;
	return key;
}

static void viewer_image_button(Viewer *v, const char *icon, const char *label, guint key)
{
	GtkToolItem *button = gtk_tool_button_new(NULL, label);
	gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(button), icon);
	gtk_tool_item_set_tooltip_text(button, label);
	g_object_set_data(G_OBJECT(button), "key", GUINT_TO_POINTER(key));
	g_signal_connect(button, "clicked", G_CALLBACK(viewer_image_click), v);
	gtk_toolbar_insert(GTK_TOOLBAR(v->toolbar), button, -1);
}

static void viewer_image_build(Viewer *v, GtkWidget *box)
{
	// The arrow takes the tools that do not fit beside a small picture.
	v->toolbar = gtk_toolbar_new();
	gtk_toolbar_set_style(GTK_TOOLBAR(v->toolbar), GTK_TOOLBAR_ICONS);
	gtk_toolbar_set_icon_size(GTK_TOOLBAR(v->toolbar), GTK_ICON_SIZE_SMALL_TOOLBAR);
	gtk_toolbar_set_show_arrow(GTK_TOOLBAR(v->toolbar), TRUE);
	gtk_box_pack_start(GTK_BOX(box), v->toolbar, FALSE, FALSE, 0);
	viewer_image_button(v, "zoom-in", "Zoom in (+)", GDK_KEY_plus);
	viewer_image_button(v, "zoom-out", "Zoom out (-)", GDK_KEY_minus);
	viewer_image_button(v, "zoom-original", "Actual size (1)", GDK_KEY_1);
	viewer_image_button(v, "zoom-fit-best", "Fit to window (F)", GDK_KEY_f);
	viewer_image_button(v, "view-fullscreen", "Fullscreen (F11)", GDK_KEY_F11);
	viewer_image_button(v, v->next ? "go-next" : "window-close", v->next ? "Next file" : "Done", GDK_KEY_Page_Down);
	gtk_widget_show_all(v->toolbar);

	v->view = gtk_drawing_area_new();
	g_signal_connect(v->view, "draw", G_CALLBACK(viewer_image_draw), v);
	viewer_scale(v, 1.);
	if (!gdk_pixbuf_animation_is_static_image(v->animation))
		viewer_image_tick(v);

	viewer_picture_size(v);
	gtk_window_set_default_size(GTK_WINDOW(v->window), v->auto_width, v->auto_height);
}

static void viewer_hex(GtkToggleButton *button, gpointer data)
{
	viewer_text_mode(data, gtk_toggle_button_get_active(button));
}

static char *viewer_contents(Viewer *v)
{
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->view));
	GtkTextIter start, end;
	gtk_text_buffer_get_bounds(buffer, &start, &end);
	return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
}

static void viewer_save_response(GtkDialog *dialog, int response, gpointer data)
{
	Viewer *v = data;
	if (response == GTK_RESPONSE_ACCEPT)
	{
		char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
		char *text = viewer_contents(v);
		GError *error = NULL;
		if (!g_file_set_contents(path, text, -1, &error))
		{
			GtkWidget *message = gtk_message_dialog_new(
				GTK_WINDOW(v->window), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", error->message);
			g_signal_connect_swapped(message, "response", G_CALLBACK(gtk_widget_destroy), message);
			gtk_widget_show(message);
			g_error_free(error);
		}
		g_free(path);
		g_free(text);
	}
	gtk_widget_destroy(GTK_WIDGET(dialog));
}

static void viewer_save(GtkButton *button, gpointer data)
{
	Viewer *v = data;
	(void)button;
	if (v->idle)
		return;
	GtkWidget *dialog = gtk_file_chooser_dialog_new("Save Text As",
													GTK_WINDOW(v->window),
													GTK_FILE_CHOOSER_ACTION_SAVE,
													"_Cancel",
													GTK_RESPONSE_CANCEL,
													"_Save",
													GTK_RESPONSE_ACCEPT,
													NULL);
	char *folder = g_path_get_dirname(v->path);
	char *name = g_filename_display_basename(v->path);
	gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), folder);
	gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), name);
	g_free(name);
	g_free(folder);
	gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
	gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	g_signal_connect(dialog, "response", G_CALLBACK(viewer_save_response), v);
	gtk_widget_show(dialog);
}

struct ViewerPrint
{
	char *text;
	PangoLayout *layout;
	int page_lines;
};

static void viewer_print_free(gpointer data)
{
	struct ViewerPrint *print = data;
	g_clear_object(&print->layout);
	g_free(print->text);
	g_free(print);
}

static void viewer_print_begin(GtkPrintOperation *operation, GtkPrintContext *context, gpointer data)
{
	struct ViewerPrint *print = data;
	PangoFontDescription *font = pango_font_description_from_string("Monospace 10");
	print->layout = gtk_print_context_create_pango_layout(context);
	pango_layout_set_font_description(print->layout, font);
	pango_font_description_free(font);
	pango_layout_set_width(print->layout, gtk_print_context_get_width(context) * PANGO_SCALE);
	pango_layout_set_wrap(print->layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_text(print->layout, print->text, -1);
	int lines = pango_layout_get_line_count(print->layout);
	print->page_lines = MAX(1, (int)gtk_print_context_get_height(context) / 15);
	gtk_print_operation_set_n_pages(operation, MAX(1, (lines + print->page_lines - 1) / print->page_lines));
}

static void viewer_print_page(GtkPrintOperation *operation, GtkPrintContext *context, int page, gpointer data)
{
	struct ViewerPrint *print = data;
	cairo_t *cr = gtk_print_context_get_cairo_context(context);
	(void)operation;
	for (int i = 0; i < print->page_lines; ++i)
	{
		PangoLayoutLine *line = pango_layout_get_line_readonly(print->layout, page * print->page_lines + i);
		if (!line)
			break;
		cairo_move_to(cr, 0, (i + 1) * 15 - 3);
		pango_cairo_show_layout_line(cr, line);
	}
}

static void viewer_print(GtkButton *button, gpointer data)
{
	Viewer *v = data;
	(void)button;
	if (v->idle)
		return;
	struct ViewerPrint *print = g_new0(struct ViewerPrint, 1);
	print->text = viewer_contents(v);
	GtkPrintOperation *operation = gtk_print_operation_new();
	g_object_set_data_full(G_OBJECT(operation), "viewer-print", print, viewer_print_free);
	gtk_print_operation_set_unit(operation, GTK_UNIT_POINTS);
	gtk_print_operation_set_allow_async(operation, TRUE);
	g_signal_connect(operation, "begin-print", G_CALLBACK(viewer_print_begin), print);
	g_signal_connect(operation, "draw-page", G_CALLBACK(viewer_print_page), print);
	gtk_print_operation_run(operation, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, GTK_WINDOW(v->window), NULL);
	g_object_unref(operation);
}

static gboolean viewer_key(GtkWidget *widget, GdkEventKey *key, gpointer data)
{
	Viewer *v = data;
	(void)widget;
	if (key->keyval == GDK_KEY_Escape)
	{
		if (v->fullscreen)
			viewer_fullscreen(v);
		else if (v->search_bar && gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(v->search_bar)))
			gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(v->search_bar), FALSE);
		else
			viewer_exit(LINUX_VIEWER_CLOSE);
		return TRUE;
	}
	if (v->animation)
		return viewer_image_key(v, key->state & GDK_MOD1_MASK ? viewer_image_mnemonic(v, key->keyval) : key->keyval);
	if (key->keyval == GDK_KEY_q && !(key->state & GDK_CONTROL_MASK) &&
		gtk_window_get_focus(GTK_WINDOW(v->window)) != v->entry)
	{
		viewer_exit(LINUX_VIEWER_CLOSE);
		return TRUE;
	}
	if (key->keyval == GDK_KEY_f && (key->state & GDK_CONTROL_MASK))
	{
		gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(v->search_bar), TRUE);
		return TRUE;
	}
	if (key->keyval == GDK_KEY_F3)
	{
		viewer_find(v, key->state & GDK_SHIFT_MASK, FALSE);
		return TRUE;
	}
	if (key->keyval == GDK_KEY_Page_Down && v->next && (key->state & GDK_CONTROL_MASK))
	{
		viewer_exit(LINUX_VIEWER_NEXT);
		return TRUE;
	}
	return FALSE;
}

static void viewer_add_button(GtkWidget *box, const char *label, GCallback callback, Viewer *v)
{
	GtkWidget *button = gtk_button_new_with_mnemonic(label);
	gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
	g_signal_connect(button, "clicked", callback, v);
}

static int viewer_smart_mode(const char *text)
{
	int sampled = 0, consecutive = 0, triples = 0;
	if (!text)
		return DIALOG_VIEW_HEX;
	/* Read's Smart mode looks for consecutive nonprinting characters in
	   the first 64 characters. Work on decoded text so UTF-8 bytes that
	   form a printable character do not trigger hex mode. */
	for (const char *p = text; *p && sampled < 64; p = g_utf8_next_char(p), ++sampled)
	{
		gunichar ch = g_utf8_get_char(p);
		if (g_unichar_iscntrl(ch) && !(ch >= 8 && ch <= 13) && ch != 27 && ch != 0x9b)
		{
			if (++consecutive == 3)
			{
				++triples;
				consecutive = 0;
			}
		}
		else
			consecutive = 0;
	}
	if (triples >= 2 || (triples && sampled < 32))
		return DIALOG_VIEW_HEX;
	return strchr(text, 27) || strstr(text, "\xc2\x9b") ? DIALOG_VIEW_ANSI : DIALOG_VIEW_TEXT;
}

// The text as UTF-8: a byte outside a sequence shows as U+FFFD, except the
// one-byte CSI of Amiga ANSI text (0x9b), which becomes the control U+009B
static char *viewer_valid_text(const char *bytes, gsize size)
{
	GString *out = g_string_sized_new(size);
	const char *end = bytes + size, *valid;

	while (bytes < end)
	{
		g_utf8_validate(bytes, end - bytes, &valid);
		g_string_append_len(out, bytes, valid - bytes);
		if (valid == end)
			break;
		g_string_append(out, (unsigned char)*valid == 0x9b ? "\xc2\x9b" : "\xef\xbf\xbd");
		bytes = valid + 1;
	}
	return g_string_free(out, FALSE);
}

static int viewer_load_text(Viewer *v, const struct DialogViewer *request)
{
	v->file = g_mapped_file_new(request->path, FALSE, NULL);
	if (!v->file)
		return 0;
	const char *bytes = g_mapped_file_get_contents(v->file);
	gsize size = g_mapped_file_get_length(v->file);
	if (size > 16 * 1024 * 1024)
		return 0;
	gboolean binary = size && memchr(bytes, 0, size);
	if (!binary)
	{
		v->text = viewer_valid_text(bytes, size);
		v->text_size = strlen(v->text);
	}
	return !v->text || request->mode == DIALOG_VIEW_AUTO ? viewer_smart_mode(v->text) : request->mode;
}

GtkWidget *dialog_viewer_build(const struct DialogViewer *request)
{
	Viewer *v = g_new0(Viewer, 1);
	int mode = request->mode;

	if (request->mode == DIALOG_VIEW_IMAGE)
	{
		v->animation = viewer_load_image(request->path);
		if (!v->animation)
			goto unavailable;
		v->frame = gdk_pixbuf_animation_get_iter(v->animation, NULL);
	}
	else
	{
		mode = viewer_load_text(v, request);
		if (!mode)
			goto unavailable;
		v->ansi = mode == DIALOG_VIEW_ANSI;
	}

	v->next = request->next;
	v->path = g_strdup(request->path);
	v->initial_search = g_strdup(request->search);
	v->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(v->window), request->title);
	if (request->left >= 0 && request->top >= 0)
		gtk_window_move(GTK_WINDOW(v->window), request->left, request->top);
	g_object_set_data_full(G_OBJECT(v->window), "viewer", v, viewer_free);
	g_signal_connect(v->window, "delete-event", G_CALLBACK(viewer_close), v);
	g_signal_connect(v->window, "key-press-event", G_CALLBACK(viewer_key), v);

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_container_add(GTK_CONTAINER(v->window), box);
	if (v->animation)
		viewer_image_build(v, box);
	else
	{
		gtk_window_set_default_size(GTK_WINDOW(v->window), MAX(request->width, 360), MAX(request->height, 240));
		GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
		gtk_box_pack_start(GTK_BOX(box), toolbar, FALSE, FALSE, 4);
		if (v->next)
			viewer_add_button(toolbar, "_Next file", G_CALLBACK(viewer_next), v);
		viewer_add_button(toolbar, "_Save As...", G_CALLBACK(viewer_save), v);
		viewer_add_button(toolbar, "_Print...", G_CALLBACK(viewer_print), v);
		v->search_bar = gtk_search_bar_new();
		v->entry = gtk_search_entry_new();
		gtk_container_add(GTK_CONTAINER(v->search_bar), v->entry);
		gtk_search_bar_connect_entry(GTK_SEARCH_BAR(v->search_bar), GTK_ENTRY(v->entry));
		gtk_search_bar_set_show_close_button(GTK_SEARCH_BAR(v->search_bar), TRUE);
		gtk_box_pack_start(GTK_BOX(box), v->search_bar, FALSE, FALSE, 0);
		g_signal_connect(v->entry, "activate", G_CALLBACK(viewer_find_next), v);
		v->view = gtk_text_view_new();
		gtk_text_view_set_monospace(GTK_TEXT_VIEW(v->view), TRUE);
		gtk_text_view_set_editable(GTK_TEXT_VIEW(v->view), FALSE);
		gtk_text_view_set_left_margin(GTK_TEXT_VIEW(v->view), 6);
		gtk_text_view_set_right_margin(GTK_TEXT_VIEW(v->view), 6);
		if (v->ansi)
		{
			const char *const colours[] = {
				"#202020", "#cf2a27", "#3b9434", "#9d780c", "#3465a4", "#a54788", "#168c93", "#e7e7e7"};
			GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->view));
			for (int i = 0; i < 8; ++i)
			{
				v->foreground[i] = gtk_text_buffer_create_tag(buffer, NULL, "foreground", colours[i], NULL);
				v->background[i] = gtk_text_buffer_create_tag(buffer, NULL, "background", colours[i], NULL);
			}
			v->bold = gtk_text_buffer_create_tag(buffer, NULL, "weight", PANGO_WEIGHT_BOLD, NULL);
			v->italic = gtk_text_buffer_create_tag(buffer, NULL, "style", PANGO_STYLE_ITALIC, NULL);
			v->underline = gtk_text_buffer_create_tag(buffer, NULL, "underline", PANGO_UNDERLINE_SINGLE, NULL);
		}
		GtkWidget *toggle = gtk_check_button_new_with_mnemonic("_Hex");
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), mode == DIALOG_VIEW_HEX);
		gtk_widget_set_sensitive(toggle, v->text != NULL);
		gtk_box_pack_start(GTK_BOX(toolbar), toggle, FALSE, FALSE, 0);
		g_signal_connect(toggle, "toggled", G_CALLBACK(viewer_hex), v);
		viewer_text_mode(v, mode == DIALOG_VIEW_HEX);
	}
	gtk_container_add(GTK_CONTAINER(scroll), v->view);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
	gtk_widget_grab_focus(v->view);
	return v->window;

unavailable:
	viewer_free(v);
	return NULL;
}
