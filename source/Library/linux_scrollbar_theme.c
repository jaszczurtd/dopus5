/*

Directory Opus 5
AxRT (Linux) port: the scroll bars of the GTK theme in the skin of AxRT

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/* The decorator of AxRT (arch/all-runtime/axrt/startup in the AxRuntime
   submodule, a copy of workbench/c/Decoration) draws the scroll bars, arrows
   and size gadget in the borders of a window from the images of its skin:
   System/Container (the background of a scroll bar, for an active and an
   inactive window), System/Knob (its slider: normal, pressed, inactive
   window), System/Size and System/Arrow* (normal, pressed, inactive window
   and a state it does not use). System/Config names the tiles of the scroll
   bar images: an offset and a length along the bar for its start, a line
   repeated to the length needed and its end. KnobMinWidth and KnobMinHeight,
   the shortest slider of the theme, keep the knobs as long as GTK keeps them
   (AxRT 098).

   This draws those images as GTK draws a scroll bar that does not overlay
   the content (the CSS nodes scrollbar, contents, trough, slider and button
   of GtkScrollbar, junction of GtkScrolledWindow), a little thinner than
   the right and bottom borders with gadgets of the source skin
   (RightBorderGads, BottomBorderGads), and gives those borders the
   thickness of the bars: the scroll bars fill the borders and the size
   gadget is the corner between them, the junction with the resize grip of
   GTK. Arrows are drawn only for a theme with stepper buttons; otherwise
   the arrows of the source skin stay, as the decorator needs them for
   arrows inside windows, and System/Config tells DOpus to leave them out of
   its scroll bars. */

#define _XOPEN_SOURCE 700
#include "linux_scrollbar_theme.h"

#include <gtk/gtk.h>
#include <errno.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* Changed with the drawing, so that a new version makes a new skin */
#define SKIN_VERSION "4"

/* The thickness of the bars, in percent of the borders with gadgets of the
   source skin (24 pixels in pixblue give bars of 20) */
#define BAR_PERCENT 85

/* The length of a bar drawn, in thicknesses; the slider covers its middle
   half, so the ends of the slider and of the bar stay apart */
#define BAR_LENGTH 8

/* The resize grip in the corner: its side and its distance from the right
   and bottom edges, in tenths of the inside of the junction */
#define GRIP_TENTHS 7
#define GRIP_INSET_TENTHS 1

/* A temporary directory of another generator this old is left over */
#define STALE_SECONDS 600

enum { STATE_NORMAL, STATE_PRESSED, STATE_INACTIVE, STATES };

struct Image
{
	char *path; /* below the skin */
	GBytes *png;
};

struct Skin
{
	int thickness[2]; /* [vertical]: of the bottom and of the right border */
	gboolean arrows;
	int container_end[2], knob_end[2]; /* [vertical]: the length of the start and end tiles */
	int knob_min[2];				   /* [vertical]: the shortest slider */
	GPtrArray *images;				   /* struct Image * */
	char *config, *gtk_config;		   /* System/Config, also in the look GTK */
	guint32 window_face;			   /* the background of a window */
};

/* The nodes of a scroll bar at the right (vertical) or bottom of a window */
struct Bar
{
	GtkStyleContext *window, *scrolled, *bar, *contents, *trough;
};

/* A CSS node "name.class.class" below <parent> */
static GtkStyleContext *style_node(GtkStyleContext *parent, GType type, const char *selector, GtkStateFlags state)
{
	GtkWidgetPath *path = parent ? gtk_widget_path_copy(gtk_style_context_get_path(parent)) : gtk_widget_path_new();
	gchar **names = g_strsplit(selector, ".", -1);
	GtkStyleContext *node = gtk_style_context_new();
	gint pos = gtk_widget_path_append_type(path, type);
	int i;

	gtk_widget_path_iter_set_object_name(path, pos, names[0]);
	for (i = 1; names[i]; i++)
		gtk_widget_path_iter_add_class(path, pos, names[i]);
	gtk_widget_path_iter_set_state(path, pos, state);
	gtk_style_context_set_path(node, path);
	gtk_style_context_set_parent(node, parent);
	gtk_style_context_set_state(node, state);
	gtk_widget_path_unref(path);
	g_strfreev(names);
	return node;
}

/* The background and frame of a node in <box>, its margin box; <box>
   becomes its content box */
static void draw_node(GtkStyleContext *node, cairo_t *cr, GdkRectangle *box)
{
	GtkStateFlags state = gtk_style_context_get_state(node);
	GtkBorder margin, border, padding;

	gtk_style_context_get_margin(node, state, &margin);
	gtk_style_context_get_border(node, state, &border);
	gtk_style_context_get_padding(node, state, &padding);
	box->x += margin.left;
	box->y += margin.top;
	box->width -= margin.left + margin.right;
	box->height -= margin.top + margin.bottom;
	if (box->width > 0 && box->height > 0)
	{
		gtk_render_background(node, cr, box->x, box->y, box->width, box->height);
		gtk_render_frame(node, cr, box->x, box->y, box->width, box->height);
	}
	box->x += border.left + padding.left;
	box->y += border.top + padding.top;
	box->width -= border.left + border.right + padding.left + padding.right;
	box->height -= border.top + border.bottom + padding.top + padding.bottom;
}

static void bar_nodes(struct Bar *bar, gboolean vertical, GtkStateFlags state)
{
	bar->window = style_node(NULL, GTK_TYPE_WINDOW, "window.background", state);
	bar->scrolled = style_node(bar->window, GTK_TYPE_SCROLLED_WINDOW, "scrolledwindow", state);
	bar->bar = style_node(bar->scrolled,
						  GTK_TYPE_SCROLLBAR,
						  vertical ? "scrollbar.vertical.right" : "scrollbar.horizontal.bottom",
						  state);
	bar->contents = style_node(bar->bar, G_TYPE_NONE, "contents", state);
	bar->trough = style_node(bar->contents, G_TYPE_NONE, "trough", state);
}

static void bar_free(struct Bar *bar)
{
	g_object_unref(bar->trough);
	g_object_unref(bar->contents);
	g_object_unref(bar->bar);
	g_object_unref(bar->scrolled);
	g_object_unref(bar->window);
}

/* An inactive window is in the backdrop state of GTK */
static GtkStateFlags window_state(int state)
{
	return state == STATE_INACTIVE ? GTK_STATE_FLAG_BACKDROP : GTK_STATE_FLAG_NORMAL;
}

/* A scroll bar <thickness> thick and <length> long, with its slider over
   [from, to) along it when to > from */
static cairo_surface_t *draw_bar(gboolean vertical, int thickness, int length, int from, int to, int state)
{
	int width = vertical ? thickness : length, height = vertical ? length : thickness;
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	cairo_t *cr = cairo_create(surface);
	GdkRectangle box = {0, 0, width, height};
	struct Bar bar;

	bar_nodes(&bar, vertical, window_state(state));
	draw_node(bar.bar, cr, &box);
	draw_node(bar.contents, cr, &box);
	draw_node(bar.trough, cr, &box);
	if (to > from)
	{
		GtkStateFlags slider_state = window_state(state);
		GtkStyleContext *slider;

		if (state == STATE_PRESSED)
			slider_state |= GTK_STATE_FLAG_PRELIGHT | GTK_STATE_FLAG_ACTIVE;
		slider = style_node(bar.trough, G_TYPE_NONE, "slider", slider_state);
		if (vertical)
		{
			box.y = from;
			box.height = to - from;
		}
		else
		{
			box.x = from;
			box.width = to - from;
		}
		draw_node(slider, cr, &box);
		g_object_unref(slider);
	}
	bar_free(&bar);
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	return surface;
}

/* The shortest slider of the theme along a bar: its minimum length with
   its margin, border and padding, as the knob of the bar covers them */
static int slider_min_length(gboolean vertical)
{
	GtkStateFlags state = GTK_STATE_FLAG_NORMAL;
	GtkBorder margin, border, padding;
	GtkStyleContext *slider;
	struct Bar bar;
	int min = 0;

	bar_nodes(&bar, vertical, state);
	slider = style_node(bar.trough, G_TYPE_NONE, "slider", state);
	gtk_style_context_get(slider, state, vertical ? "min-height" : "min-width", &min, NULL);
	gtk_style_context_get_margin(slider, state, &margin);
	gtk_style_context_get_border(slider, state, &border);
	gtk_style_context_get_padding(slider, state, &padding);
	if (vertical)
		min += margin.top + margin.bottom + border.top + border.bottom + padding.top + padding.bottom;
	else
		min += margin.left + margin.right + border.left + border.right + padding.left + padding.right;
	g_object_unref(slider);
	bar_free(&bar);
	return MAX(min, 0);
}

/* Whether lines a and b across a bar (rows of a vertical bar, columns of a
   horizontal one) have the same pixels */
static gboolean same_line(cairo_surface_t *surface, gboolean vertical, int a, int b)
{
	unsigned char *data = cairo_image_surface_get_data(surface);
	int stride = cairo_image_surface_get_stride(surface), i, n;

	if (vertical)
		return !memcmp(data + a * stride, data + b * stride, 4 * cairo_image_surface_get_width(surface));
	for (i = 0, n = cairo_image_surface_get_height(surface); i < n; i++)
		if (memcmp(data + i * stride + 4 * a, data + i * stride + 4 * b, 4))
			return FALSE;
	return TRUE;
}

/* The length of one end of [first, last] (from <first> with step 1, from
   <last> with -1): up to the last line that differs from the middle one */
static int end_length(cairo_surface_t *surface, gboolean vertical, int first, int last, int step)
{
	int middle = (first + last) / 2, line = step > 0 ? first : last, length = 0, n;

	for (n = 1; line != middle; line += step, n++)
		if (!same_line(surface, vertical, line, middle))
			length = n;
	return MAX(length, 1);
}

/* Copy <count> lines of <bar> from line <from> to line <to> of state
   <state>: the states of a vertical bar side by side, of a horizontal one
   above each other */
static void
copy_lines(cairo_t *cr, cairo_surface_t *bar, gboolean vertical, int thickness, int state, int from, int count, int to)
{
	int x = vertical ? state * thickness : to, y = vertical ? to : state * thickness;

	cairo_set_source_surface(cr, bar, vertical ? x : to - from, vertical ? to - from : y);
	cairo_rectangle(cr, x, y, vertical ? thickness : count, vertical ? count : thickness);
	cairo_fill(cr);
}

/* An image of the tiles of [from, to) of <count> bars, one per state: the
   start, the middle line and the end, the ends as long as the longest one
   of any state (*end) */
static cairo_surface_t *
tile_image(cairo_surface_t **bars, int count, gboolean vertical, int thickness, int from, int to, int *end)
{
	cairo_surface_t *surface;
	cairo_t *cr;
	int i, n = 1, length;

	for (i = 0; i < count; i++)
	{
		n = MAX(n, end_length(bars[i], vertical, from, to - 1, 1));
		n = MAX(n, end_length(bars[i], vertical, from, to - 1, -1));
	}
	length = 2 * n + 1;
	surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, vertical ? count * thickness : length, vertical ? length : count * thickness);
	cr = cairo_create(surface);
	cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
	for (i = 0; i < count; i++)
	{
		copy_lines(cr, bars[i], vertical, thickness, i, from, n, 0);
		copy_lines(cr, bars[i], vertical, thickness, i, (from + to - 1) / 2, 1, n);
		copy_lines(cr, bars[i], vertical, thickness, i, to - n, n, n + 1);
	}
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	*end = n;
	return surface;
}

static cairo_status_t append_png(void *png, const unsigned char *data, unsigned int length)
{
	g_byte_array_append(png, data, length);
	return CAIRO_STATUS_SUCCESS;
}

/* Keep <surface> as the PNG image <path> of the skin */
static void add_image(struct Skin *skin, const char *path, cairo_surface_t *surface)
{
	GByteArray *png = g_byte_array_new();
	struct Image *image = g_new(struct Image, 1);

	cairo_surface_write_to_png_stream(surface, append_png, png);
	cairo_surface_destroy(surface);
	image->path = g_strdup(path);
	image->png = g_byte_array_free_to_bytes(png);
	g_ptr_array_add(skin->images, image);
}

static void free_image(gpointer data)
{
	struct Image *image = data;

	g_free(image->path);
	g_bytes_unref(image->png);
	g_free(image);
}

/* The background and slider of the vertical or horizontal scroll bar */
static void draw_scrollbar(struct Skin *skin, gboolean vertical)
{
	int thickness = skin->thickness[vertical], length = BAR_LENGTH * thickness, from = length / 4,
		to = length - length / 4, s;
	cairo_surface_t *bars[STATES], *empty[2];

	for (s = 0; s < STATES; s++)
		bars[s] = draw_bar(vertical, thickness, length, from, to, s);
	empty[0] = draw_bar(vertical, thickness, length, 0, 0, STATE_NORMAL);
	empty[1] = draw_bar(vertical, thickness, length, 0, 0, STATE_INACTIVE);
	add_image(skin,
			  vertical ? "System/Container/Vertical" : "System/Container/Horizontal",
			  tile_image(empty, 2, vertical, thickness, 0, length, &skin->container_end[vertical]));
	add_image(skin,
			  vertical ? "System/Knob/Vertical" : "System/Knob/Horizontal",
			  tile_image(bars, STATES, vertical, thickness, from, to, &skin->knob_end[vertical]));
	skin->knob_min[vertical] = slider_min_length(vertical);
	for (s = 0; s < STATES; s++)
		cairo_surface_destroy(bars[s]);
	cairo_surface_destroy(empty[0]);
	cairo_surface_destroy(empty[1]);
}

/* The resize grip of GTK (its stripes in shades of the background of the
   junction) at the bottom right of <inside>, the content box of the
   junction, and clipped to it; the frame of the junction is not drawn again
   around the grip. The stripes reach a pixel beyond their square, so the
   square keeps a pixel more from the edges */
static void draw_grip(GtkStyleContext *junction, cairo_t *cr, const GdkRectangle *inside)
{
	static const char plain[] = "* { border-style: none; border-image: none; box-shadow: none; }";
	int size = MIN(inside->width, inside->height), side = size * GRIP_TENTHS / 10,
		inset = size * GRIP_INSET_TENTHS / 10 + 1;
	GtkCssProvider *provider;

	if (side < 1)
		return;
	provider = gtk_css_provider_new();
	gtk_css_provider_load_from_data(provider, plain, -1, NULL);
	gtk_style_context_add_provider(junction, GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
	gtk_style_context_add_class(junction, GTK_STYLE_CLASS_GRIP);
	gtk_style_context_set_junction_sides(junction, GTK_JUNCTION_CORNER_BOTTOMRIGHT);
	cairo_save(cr);
	cairo_rectangle(cr, inside->x, inside->y, inside->width, inside->height);
	cairo_clip(cr);
	gtk_render_handle(
		junction, cr, inside->x + inside->width - inset - side, inside->y + inside->height - inset - side, side, side);
	cairo_restore(cr);
	g_object_unref(provider);
}

/* The corner between the two scroll bars, where the size gadget is */
static void draw_corner(struct Skin *skin)
{
	int width = skin->thickness[TRUE], height = skin->thickness[FALSE], s;
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4 * width, height);
	cairo_t *cr = cairo_create(surface);

	for (s = 0; s < 4; s++)
	{
		GtkStateFlags state = window_state(s >= STATE_INACTIVE ? STATE_INACTIVE : STATE_NORMAL);
		GtkStyleContext *window = style_node(NULL, GTK_TYPE_WINDOW, "window.background", state);
		GtkStyleContext *scrolled = style_node(window, GTK_TYPE_SCROLLED_WINDOW, "scrolledwindow", state);
		GtkStyleContext *junction = style_node(scrolled, G_TYPE_NONE, "junction", state);
		GdkRectangle box = {s * width, 0, width, height};

		cairo_save(cr);
		cairo_rectangle(cr, box.x, box.y, box.width, box.height);
		cairo_clip(cr);
		draw_node(junction, cr, &box);
		draw_grip(junction, cr, &box);
		cairo_restore(cr);
		g_object_unref(junction);
		g_object_unref(scrolled);
		g_object_unref(window);
	}
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	add_image(skin, "System/Size/Default", surface);
}

/* The stepper buttons of the theme as the arrows of the vertical or
   horizontal scroll bar */
static void draw_arrows(struct Skin *skin, gboolean vertical)
{
	static const char *const paths[2][2] = {{"System/ArrowLeft/Default", "System/ArrowRight/Default"},
											{"System/ArrowUp/Default", "System/ArrowDown/Default"}};
	static const double angles[2][2] = {{3 * G_PI / 2, G_PI / 2}, {0, G_PI}};
	int thickness = skin->thickness[vertical], a, s;

	for (a = 0; a < 2; a++)
	{
		cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4 * thickness, thickness);
		cairo_t *cr = cairo_create(surface);

		for (s = 0; s < 4; s++)
		{
			int state = s >= STATE_INACTIVE ? STATE_INACTIVE : s;
			GtkStateFlags button_state = window_state(state);
			GdkRectangle box = {s * thickness, 0, thickness, thickness};
			GtkStyleContext *button;
			gfloat scaling = 0.5;
			double size;
			struct Bar bar;

			if (state == STATE_PRESSED)
				button_state |= GTK_STATE_FLAG_PRELIGHT | GTK_STATE_FLAG_ACTIVE;
			bar_nodes(&bar, vertical, window_state(state));
			button = style_node(bar.contents, G_TYPE_NONE, a ? "button.down" : "button.up", button_state);
			gtk_style_context_get_style(bar.bar, "arrow-scaling", &scaling, NULL);
			cairo_save(cr);
			cairo_rectangle(cr, box.x, box.y, box.width, box.height);
			cairo_clip(cr);
			draw_node(bar.bar, cr, &box);
			draw_node(bar.contents, cr, &box);
			draw_node(button, cr, &box);
			size = MIN(box.width, box.height) * scaling;
			if (size >= 1)
				gtk_render_arrow(button,
								 cr,
								 angles[vertical][a],
								 box.x + (box.width - size) / 2,
								 box.y + (box.height - size) / 2,
								 size);
			cairo_restore(cr);
			g_object_unref(button);
			bar_free(&bar);
		}
		cairo_destroy(cr);
		cairo_surface_flush(surface);
		add_image(skin, paths[vertical][a], surface);
	}
}

static gboolean theme_has_steppers(void)
{
	gboolean backward = FALSE, forward = FALSE;
	struct Bar bar;

	bar_nodes(&bar, TRUE, GTK_STATE_FLAG_NORMAL);
	gtk_style_context_get_style(bar.bar, "has-backward-stepper", &backward, "has-forward-stepper", &forward, NULL);
	bar_free(&bar);
	return backward || forward;
}

static gint compare_names(gconstpointer a, gconstpointer b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* The regular files below <root>/<dir>, sorted, relative to <root> */
static gboolean list_files(const char *root, const char *dir, GPtrArray *files)
{
	char *path = dir ? g_build_filename(root, dir, NULL) : g_strdup(root);
	GDir *handle = g_dir_open(path, 0, NULL);
	GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
	gboolean ok = handle != NULL;
	const char *name;
	guint i;

	while (handle && (name = g_dir_read_name(handle)))
		g_ptr_array_add(names, g_strdup(name));
	if (handle)
		g_dir_close(handle);
	g_ptr_array_sort(names, compare_names);
	for (i = 0; ok && i < names->len; i++)
	{
		char *relative = dir ? g_build_filename(dir, names->pdata[i], NULL) : g_strdup(names->pdata[i]);
		char *full = g_build_filename(root, relative, NULL);

		if (g_file_test(full, G_FILE_TEST_IS_DIR))
		{
			ok = list_files(root, relative, files);
			g_free(relative);
		}
		else if (g_file_test(full, G_FILE_TEST_IS_REGULAR))
			g_ptr_array_add(files, relative);
		else
			g_free(relative);
		g_free(full);
	}
	g_ptr_array_unref(names);
	g_free(path);
	return ok;
}

/* The file of <files> named <path> in any case (the file system of AxRT
   ignores case), or NULL */
static const char *find_file(GPtrArray *files, const char *path)
{
	guint i;

	for (i = 0; i < files->len; i++)
		if (!g_ascii_strcasecmp(files->pdata[i], path))
			return files->pdata[i];
	return NULL;
}

/* <path> with the case of the directories and file of <files> it names in
   any case, so that the skin has no two names AxRT takes for one */
static char *skin_path(GPtrArray *files, const char *path)
{
	gchar **parts = g_strsplit(path, "/", -1);
	GString *out = g_string_new(NULL);
	guint i, f;

	for (i = 0; parts[i]; i++)
	{
		gsize start = out->len + (i ? 1 : 0);

		if (i)
			g_string_append_c(out, '/');
		g_string_append(out, parts[i]);
		for (f = 0; f < files->len; f++)
		{
			const char *file = files->pdata[f];

			if (!g_ascii_strncasecmp(file, out->str, out->len) &&
				(file[out->len] == '/' || (!parts[i + 1] && !file[out->len])))
			{
				memcpy(out->str + start, file + start, out->len - start);
				break;
			}
		}
	}
	g_strfreev(parts);
	return g_string_free(out, FALSE);
}

/* The number of "<key> = <number>" in <config>, or 0 */
static int config_number(const char *config, const char *key)
{
	gchar **lines = g_strsplit(config, "\n", -1);
	size_t length = strlen(key);
	int number = 0, i;

	for (i = 0; lines[i]; i++)
	{
		const char *equals;

		if (!strncmp(lines[i], key, length) && lines[i][length] == ' ' && (equals = strchr(lines[i], '=')))
			number = atoi(equals + 1);
	}
	g_strfreev(lines);
	return number;
}

/************************************ Colours ************************************/

static guint32 pack_rgb(const GdkRGBA *colour)
{
	return (guint32)(colour->red * 255 + 0.5) << 16 | (guint32)(colour->green * 255 + 0.5) << 8 |
		   (guint32)(colour->blue * 255 + 0.5);
}

/* The colour of the text of a node over <under>: a theme may give the text
   of a window as black or white that lets the background through */
static guint32 node_text(GtkStyleContext *node, guint32 under)
{
	GdkRGBA colour;

	gtk_style_context_get_color(node, gtk_style_context_get_state(node), &colour);
	colour.red = colour.red * colour.alpha + (under >> 16 & 255) / 255.0 * (1 - colour.alpha);
	colour.green = colour.green * colour.alpha + (under >> 8 & 255) / 255.0 * (1 - colour.alpha);
	colour.blue = colour.blue * colour.alpha + (under & 255) / 255.0 * (1 - colour.alpha);
	return pack_rgb(&colour);
}

/* The colour in the middle of a node over <under>, as the theme paints it:
   a background can be an image as well as a colour */
static guint32 node_face(GtkStyleContext *node, guint32 under)
{
	enum { SIDE = 32 };
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, SIDE, SIDE);
	cairo_t *cr = cairo_create(surface);
	guint32 *pixels, rgb;

	cairo_set_source_rgb(cr, (under >> 16 & 255) / 255.0, (under >> 8 & 255) / 255.0, (under & 255) / 255.0);
	cairo_paint(cr);
	gtk_render_background(node, cr, 0, 0, SIDE, SIDE);
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	pixels = (guint32 *)cairo_image_surface_get_data(surface);
	rgb = pixels[SIDE / 2 * SIDE + SIDE / 2] & 0xffffff;
	cairo_surface_destroy(surface);
	return rgb;
}

/* The line of System/Config with the colours of a list and its window */
static char *lister_colours(guint32 *window_face)
{
	GtkStyleContext *window = style_node(NULL, GTK_TYPE_WINDOW, "window.background", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *list = style_node(window, GTK_TYPE_TREE_VIEW, "treeview.view", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *row = style_node(window, GTK_TYPE_TREE_VIEW, "treeview.view", GTK_STATE_FLAG_SELECTED);
	GtkStyleContext *header = style_node(list, G_TYPE_NONE, "header", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *title = style_node(header, GTK_TYPE_BUTTON, "button", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *button = style_node(window, GTK_TYPE_BUTTON, "button", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *tip = style_node(NULL, GTK_TYPE_WINDOW, "tooltip.background", GTK_STATE_FLAG_NORMAL);
	GtkStyleContext *tip_label = style_node(tip, GTK_TYPE_LABEL, "label", GTK_STATE_FLAG_NORMAL);
	guint32 face = node_face(window, 0xffffff), base = node_face(list, face), selected = node_face(row, base);
	guint32 tip_face = node_face(tip, face);
	GdkRGBA border = {0.5, 0.5, 0.5, 1};
	char *line;

	gtk_style_context_lookup_color(window, "borders", &border);
	line = g_strdup_printf(LISTER_THEME_COLOURS_KEY " = %06x %06x %06x %06x %06x %06x %06x %06x %06x %06x %06x\n",
						   base,
						   node_text(list, base),
						   selected,
						   node_text(row, selected),
						   face,
						   node_text(window, face),
						   pack_rgb(&border),
						   node_face(title, base),
						   node_face(button, face),
						   tip_face,
						   node_text(tip_label, tip_face));
	*window_face = face;
	g_object_unref(tip_label);
	g_object_unref(tip);
	g_object_unref(button);
	g_object_unref(title);
	g_object_unref(header);
	g_object_unref(row);
	g_object_unref(list);
	g_object_unref(window);
	return line;
}

/* A window in the frame of the desktop shows the bottom of the title bar of
   the skin as its top edge: a plain one here, of the size of that image in
   the skin of AxRT */
static void draw_plain_title(struct Skin *skin, guint32 rgb)
{
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 286, 62);
	cairo_t *cr = cairo_create(surface);

	cairo_set_source_rgb(cr, (rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0);
	cairo_paint(cr);
	cairo_destroy(cr);
	add_image(skin, "System/Titlebar/Default", surface);
}

/* <config> with the colours for the listers DOpus draws in the look GTK, and
   frames in the colour of the window (*window_face) */
static char *gtk_config(const char *config, guint32 *window_face)
{
	char *colours = lister_colours(window_face), *all;
	guint32 face = *window_face;

	all = g_strdup_printf(
		"%s%sBaseColors = 0x00%06x 0x00%06x\n"
		"UseGradients = Yes\nActivatedGradient = 0x%06x 0x%06x 0\n"
		"DeactivatedGradient = 0x%06x 0x%06x 0\n",
		config,
		colours,
		face,
		face,
		face,
		face,
		face,
		face);
	g_free(colours);
	return all;
}

static const char *const replaced_keys[] = {"RightBorderGads",
											"BottomBorderGads",
											"ContainerTop",
											"ContainerVertTile",
											"ContainerBottom",
											"ContainerLeft",
											"ContainerHorTile",
											"ContainerRight",
											"KnobTop",
											"KnobTileTop",
											"KnobVertGripper",
											"KnobTileBottom",
											"KnobBottom",
											"KnobLeft",
											"KnobTileLeft",
											"KnobHorGripper",
											"KnobTileRight",
											"KnobRight",
											"KnobMinWidth",
											"KnobMinHeight",
											SCROLLBAR_THEME_ARROWS_KEY,
											NULL};

/* The source System/Config without the keys this sets, then those keys */
static char *skin_config(const char *config, const struct Skin *skin)
{
	gchar **lines = g_strsplit(config, "\n", -1);
	GString *out = g_string_new(NULL);
	int c[2], k[2], i, j;

	for (i = 0; lines[i]; i++)
	{
		gboolean replaced = FALSE;

		for (j = 0; replaced_keys[j] && !replaced; j++)
		{
			size_t length = strlen(replaced_keys[j]);

			replaced = !strncmp(lines[i], replaced_keys[j], length) &&
					   (lines[i][length] == ' ' || lines[i][length] == '\t' || lines[i][length] == '=');
		}
		if (!replaced && (lines[i][0] || lines[i + 1]))
			g_string_append_printf(out, "%s\n", lines[i]);
	}
	g_strfreev(lines);
	for (i = 0; i < 2; i++)
	{
		c[i] = skin->container_end[i];
		k[i] = skin->knob_end[i];
	}
	g_string_append_printf(out,
						   "\n/* dopus-dialog --scrollbar-theme: scroll bars of the GTK theme */\n"
						   "RightBorderGads = %d\nBottomBorderGads = %d\n"
						   "ContainerTop = 0 %d\nContainerVertTile = %d 1\nContainerBottom = %d %d\n"
						   "ContainerLeft = 0 %d\nContainerHorTile = %d 1\nContainerRight = %d %d\n"
						   "KnobTop = 0 %d\nKnobTileTop = %d 1\nKnobVertGripper = %d 1\nKnobTileBottom = %d 1\n"
						   "KnobBottom = %d %d\n"
						   "KnobLeft = 0 %d\nKnobTileLeft = %d 1\nKnobHorGripper = %d 1\nKnobTileRight = %d 1\n"
						   "KnobRight = %d %d\n"
						   "KnobMinWidth = %d\nKnobMinHeight = %d\n"
						   "%s = %s\n",
						   skin->thickness[TRUE],
						   skin->thickness[FALSE],
						   c[1],
						   c[1],
						   c[1] + 1,
						   c[1],
						   c[0],
						   c[0],
						   c[0] + 1,
						   c[0],
						   k[1],
						   k[1],
						   k[1],
						   k[1],
						   k[1] + 1,
						   k[1],
						   k[0],
						   k[0],
						   k[0],
						   k[0],
						   k[0] + 1,
						   k[0],
						   skin->knob_min[FALSE],
						   skin->knob_min[TRUE],
						   SCROLLBAR_THEME_ARROWS_KEY,
						   skin->arrows ? "Yes" : "No");
	return g_string_free(out, FALSE);
}

static int remove_entry(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
	(void)st;
	(void)flag;
	(void)ftw;
	remove(path);
	return 0;
}

static void remove_tree(const char *path)
{
	nftw(path, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
}

static gboolean write_file(const char *root, const char *relative, const char *data, gsize length)
{
	char *path = g_build_filename(root, relative, NULL), *dir = g_path_get_dirname(path);
	gboolean ok = g_mkdir_with_parents(dir, 0755) == 0 && g_file_set_contents(path, data, length, NULL);

	g_free(dir);
	g_free(path);
	return ok;
}

/* One skin below <root>: the files of <source>, the images of <skin> and
   <config> in place of theirs */
static gboolean write_files(const char *root,
							const char *source,
							GPtrArray *files,
							const struct Skin *skin,
							const char *config_path,
							const char *config)
{
	gboolean ok = TRUE;
	guint i, j;

	for (i = 0; ok && i < files->len; i++)
	{
		const char *relative = files->pdata[i];
		gboolean drawn = !strcmp(relative, config_path);
		char *path, *data = NULL;
		gsize length;

		for (j = 0; j < skin->images->len && !drawn; j++)
			drawn = !strcmp(relative, ((struct Image *)skin->images->pdata[j])->path);
		if (drawn)
			continue;
		path = g_build_filename(source, relative, NULL);
		ok = g_file_get_contents(path, &data, &length, NULL) && write_file(root, relative, data, length);
		g_free(data);
		g_free(path);
	}
	for (i = 0; ok && i < skin->images->len; i++)
	{
		struct Image *image = skin->images->pdata[i];
		gsize length;
		const char *data = g_bytes_get_data(image->png, &length);

		ok = write_file(root, image->path, data, length);
	}
	return ok && write_file(root, config_path, config, strlen(config));
}

/* The images replace those of the source, in the case of its names */
static void match_images(struct Skin *skin, GPtrArray *files)
{
	guint i;

	for (i = 0; i < skin->images->len; i++)
	{
		struct Image *image = skin->images->pdata[i];
		char *path = skin_path(files, image->path);

		g_free(image->path);
		image->path = path;
	}
}

/* The skin made in a temporary directory of <cache> and renamed to <target>
   when complete, with the skin of the look GTK in SCROLLBAR_THEME_GTK;
   another generator may have made it first */
static gboolean write_skin(const char *cache,
						   const char *target,
						   const char *source,
						   GPtrArray *files,
						   struct Skin *skin,
						   const char *config_path)
{
	char *temporary = g_build_filename(cache, ".scrollbars-XXXXXX", NULL);
	gboolean ok = g_mkdtemp(temporary) != NULL;
	char *look = g_build_filename(temporary, SCROLLBAR_THEME_GTK, NULL);

	ok = ok && write_files(temporary, source, files, skin, config_path, skin->config);
	draw_plain_title(skin, skin->window_face);
	match_images(skin, files);
	ok = ok && write_files(look, source, files, skin, config_path, skin->gtk_config);
	if (ok && rename(temporary, target) != 0)
		ok = (errno == EEXIST || errno == ENOTEMPTY) && g_file_test(target, G_FILE_TEST_IS_DIR);
	if (g_file_test(temporary, G_FILE_TEST_EXISTS))
		remove_tree(temporary);
	g_free(look);
	g_free(temporary);
	return ok;
}

/* Skins of earlier themes and versions, and temporary directories left
   over by generators that stopped */
static void remove_stale(const char *cache, const char *keep)
{
	GDir *handle = g_dir_open(cache, 0, NULL);
	time_t now = time(NULL);
	const char *name;

	while (handle && (name = g_dir_read_name(handle)))
	{
		char *path;
		struct stat st;

		if (!strcmp(name, keep) || (!g_str_has_prefix(name, "scrollbars-") && !g_str_has_prefix(name, ".scrollbars-")))
			continue;
		path = g_build_filename(cache, name, NULL);
		if (name[0] != '.' || (!stat(path, &st) && now - st.st_mtime > STALE_SECONDS))
			remove_tree(path);
		g_free(path);
	}
	if (handle)
		g_dir_close(handle);
}

/* The name of the skin: a hash of what it is made from */
static char *skin_name(const char *source, GPtrArray *files, const struct Skin *skin, const char *config)
{
	GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA256);
	char *name;
	guint i;

	g_checksum_update(sum, (const guchar *)SKIN_VERSION, -1);
	g_checksum_update(sum, (const guchar *)source, strlen(source) + 1);
	for (i = 0; i < files->len; i++)
	{
		char *path = g_build_filename(source, files->pdata[i], NULL), *line;
		struct stat st;

		if (stat(path, &st))
			memset(&st, 0, sizeof(st));
		line = g_strdup_printf("%s %lld %lld", (char *)files->pdata[i], (long long)st.st_size, (long long)st.st_mtime);
		g_checksum_update(sum, (const guchar *)line, strlen(line) + 1);
		g_free(line);
		g_free(path);
	}
	for (i = 0; i < skin->images->len; i++)
	{
		struct Image *image = skin->images->pdata[i];
		gsize length;
		const guchar *data = g_bytes_get_data(image->png, &length);

		g_checksum_update(sum, (const guchar *)image->path, strlen(image->path) + 1);
		g_checksum_update(sum, data, length);
	}
	g_checksum_update(sum, (const guchar *)config, -1);
	name = g_strdup_printf("scrollbars-%.16s", g_checksum_get_string(sum));
	g_checksum_free(sum);
	return name;
}

int scrollbar_theme_main(int argc, char **argv)
{
	GPtrArray *files = g_ptr_array_new_with_free_func(g_free);
	struct Skin skin = {0};
	const char *cache, *source, *config_path;
	char *source_config = NULL, *name = NULL, *target = NULL, *path;
	gpointer scrollbar_class = NULL;
	int result = 1, i;

	if (argc != 4)
	{
		g_printerr("usage: dopus-dialog --scrollbar-theme <cache directory> <source skin>\n");
		return 2;
	}
	cache = argv[2];
	source = argv[3];
	if (!gtk_init_check(NULL, NULL))
	{
		g_printerr("dopus-dialog: no display for GTK\n");
		goto done;
	}

	// The style properties of GtkScrollbar (its steppers) need its class
	scrollbar_class = g_type_class_ref(GTK_TYPE_SCROLLBAR);

	// The source skin: its configuration and the borders with gadgets
	if (!list_files(source, NULL, files) || !(config_path = find_file(files, "System/Config")))
	{
		g_printerr("dopus-dialog: %s is not a skin of AxRT\n", source);
		goto done;
	}
	path = g_build_filename(source, config_path, NULL);
	g_file_get_contents(path, &source_config, NULL, NULL);
	g_free(path);
	if (!source_config)
	{
		g_printerr("dopus-dialog: cannot read %s/%s\n", source, config_path);
		goto done;
	}
	for (i = 0; i < 2; i++)
	{
		int border = config_number(source_config, i ? "RightBorderGads" : "BottomBorderGads");

		if (border < 8 || border > 64)
		{
			g_printerr("dopus-dialog: no border with gadgets in the skin %s\n", source);
			goto done;
		}
		skin.thickness[i] = (border * BAR_PERCENT + 50) / 100;
	}

	// Its scroll bar parts in the GTK theme
	skin.images = g_ptr_array_new_with_free_func(free_image);
	draw_scrollbar(&skin, TRUE);
	draw_scrollbar(&skin, FALSE);
	draw_corner(&skin);
	if ((skin.arrows = theme_has_steppers()))
	{
		draw_arrows(&skin, TRUE);
		draw_arrows(&skin, FALSE);
	}

	skin.config = skin_config(source_config, &skin);
	skin.gtk_config = gtk_config(skin.config, &skin.window_face);
	match_images(&skin, files);

	// A skin with this content stays; otherwise it is made
	name = skin_name(source, files, &skin, skin.gtk_config);
	target = g_build_filename(cache, name, NULL);
	if (g_mkdir_with_parents(cache, 0700) != 0 ||
		(!g_file_test(target, G_FILE_TEST_IS_DIR) && !write_skin(cache, target, source, files, &skin, config_path)))
	{
		g_printerr("dopus-dialog: cannot write the skin %s\n", target);
		goto done;
	}
	remove_stale(cache, name);
	printf("%s\n", target);
	result = fflush(stdout) == 0 ? 0 : 1;

done:
	if (scrollbar_class)
		g_type_class_unref(scrollbar_class);
	if (skin.images)
		g_ptr_array_unref(skin.images);
	g_ptr_array_unref(files);
	g_free(source_config);
	g_free(skin.config);
	g_free(skin.gtk_config);
	g_free(name);
	g_free(target);
	return result;
}
