/*

Directory Opus 5
AxRT (Linux) port: the space of a disk as a pie, in the forms of dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * The pie is one flat solid seen from above at a slant: its top is an
 * ellipse, and the front half of its edge shows as a rim below it. The free
 * part is a slice of it with its middle towards the viewer. Angles go round
 * the ellipse as on the screen (y down): pi / 2 is the front, and the rim
 * shows from 0 to pi.
 */

#include <math.h>
#include <string.h>
#include "linux_dialog_pie.h"

/* The pie of Disk Info (Modules/diskinfo/diskinfo_data.c): the top and the
   side of the used and of the free part */
static const struct PieColours
{
	double top[3], side[3];
} pie_used = {{220 / 255.0, 64 / 255.0, 64 / 255.0}, {146 / 255.0, 43 / 255.0, 43 / 255.0}},
  pie_free = {{64 / 255.0, 64 / 255.0, 220 / 255.0}, {43 / 255.0, 43 / 255.0, 146 / 255.0}};

#define PIE_WIDTH 176
#define PIE_HEIGHT 104
#define PIE_STEPS 180		   /* points of the edge in a whole turn */
#define PIE_FLAT 0.45		   /* the height of the top for its width */
#define PIE_DEPTH 0.16		   /* the rim, for the radius across */
#define PIE_KEY_SQUARE 14	   /* the colour squares of the key */
#define PIE_LEAST (G_PI / 100) /* half the angle of a part of 1%, the least drawn */

struct Pie
{
	double cx, cy, rx, ry, depth;
};

/* The edge at an angle, dy below the top */
static void pie_edge(const struct Pie *pie, double angle, double dy, double *x, double *y)
{
	*x = pie->cx + pie->rx * cos(angle);
	*y = pie->cy + pie->ry * sin(angle) + dy;
}

/* The edge from angle a to angle b (either way round), added to the path */
static void pie_arc(cairo_t *cr, const struct Pie *pie, double a, double b, double dy)
{
	int steps = MAX(1, (int)ceil(fabs(b - a) / (2 * G_PI) * PIE_STEPS));

	for (int i = 0; i <= steps; ++i)
	{
		double x, y;

		pie_edge(pie, a + (b - a) * i / steps, dy, &x, &y);
		cairo_line_to(cr, x, y);
	}
}

/* Fills the path in a shade of a colour and draws its outline darker */
static void pie_paint(cairo_t *cr, const double *rgb, double shade)
{
	cairo_close_path(cr);
	cairo_set_source_rgb(cr, rgb[0] * shade, rgb[1] * shade, rgb[2] * shade);
	cairo_fill_preserve(cr);
	cairo_set_source_rgb(cr, rgb[0] * shade * 0.7, rgb[1] * shade * 0.7, rgb[2] * shade * 0.7);
	cairo_stroke(cr);
}

/* The rim of a part from angle a to b (a < b), where it is at the front */
static void pie_rim(cairo_t *cr, const struct Pie *pie, double a, double b, const struct PieColours *colours)
{
	for (int turn = -1; turn <= 2; ++turn)
	{
		double from = MAX(a, turn * 2 * G_PI), to = MIN(b, turn * 2 * G_PI + G_PI);

		if (from >= to)
			continue;
		cairo_new_path(cr);
		pie_arc(cr, pie, from, to, 0);
		pie_arc(cr, pie, to, from, pie->depth);
		pie_paint(cr, colours->side, 1);
	}
}

/* The top of a part from angle a to b; a whole turn has no middle point */
static void pie_top(cairo_t *cr, const struct Pie *pie, double a, double b, const struct PieColours *colours)
{
	cairo_new_path(cr);
	if (b - a < 2 * G_PI)
		cairo_move_to(cr, pie->cx, pie->cy);
	pie_arc(cr, pie, a, b, 0);
	pie_paint(cr, colours->top, 1);
}

static gboolean pie_draw(GtkWidget *area, cairo_t *cr, gpointer data)
{
	int permille = GPOINTER_TO_INT(data);
	double width = gtk_widget_get_allocated_width(area), height = gtk_widget_get_allocated_height(area);
	double tall = 2 * PIE_FLAT + PIE_DEPTH; /* the height of the whole, for the radius */
	struct Pie pie;
	double free_from, free_to;

	pie.rx = MIN((width - 4) / 2, (height - 4) / tall);
	if (pie.rx < 4)
		return FALSE;
	pie.ry = pie.rx * PIE_FLAT;
	pie.depth = pie.rx * PIE_DEPTH;
	pie.cx = width / 2;
	pie.cy = (height - pie.rx * tall) / 2 + pie.ry;
	cairo_set_line_width(cr, 1);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

	if (permille <= 0 || permille >= 1000)
	{
		const struct PieColours *whole = permille > 0 ? &pie_used : &pie_free;

		pie_rim(cr, &pie, 0, 2 * G_PI, whole);
		pie_top(cr, &pie, 0, 2 * G_PI, whole);
		return FALSE;
	}

	// The free part round the front, the used part round the back; a part
	// below 1% shows as 1%, not as a line
	free_from = G_PI / 2 - CLAMP((1000 - permille) / 1000.0 * G_PI, PIE_LEAST, G_PI - PIE_LEAST);
	free_to = G_PI - free_from;
	pie_rim(cr, &pie, free_to, free_from + 2 * G_PI, &pie_used);
	pie_rim(cr, &pie, free_from, free_to, &pie_free);
	pie_top(cr, &pie, free_to, free_from + 2 * G_PI, &pie_used);
	pie_top(cr, &pie, free_from, free_to, &pie_free);
	return FALSE;
}

static gboolean pie_key_draw(GtkWidget *area, cairo_t *cr, gpointer data)
{
	const struct PieColours *colours = data;
	double size = gtk_widget_get_allocated_width(area);

	cairo_set_line_width(cr, 1);
	cairo_rectangle(cr, 0.5, 0.5, size - 1, size - 1);
	pie_paint(cr, colours->top, 1);
	return FALSE;
}

GtkWidget *dialog_value_label(const char *text)
{
	GtkWidget *label = gtk_label_new(text);

	// The first value gets the keyboard when the window opens: without
	// this GTK would show it selected
	g_object_set(gtk_settings_get_default(), "gtk-label-select-on-focus", FALSE, NULL);
	gtk_label_set_selectable(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_width_chars(GTK_LABEL(label), 30);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 60);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_widget_set_hexpand(label, TRUE);
	return label;
}

/* A part in the key: its colour and name, and below the name its amount */
static void pie_key(GtkGrid *key, int row, const char *text, const struct PieColours *colours)
{
	char *name = g_strdup(text), *amount = strchr(name, '\t');
	GtkWidget *square = gtk_drawing_area_new(), *label;

	if (amount)
		*amount++ = 0;
	gtk_widget_set_size_request(square, PIE_KEY_SQUARE, PIE_KEY_SQUARE);
	gtk_widget_set_valign(square, GTK_ALIGN_CENTER);
	g_signal_connect(square, "draw", G_CALLBACK(pie_key_draw), (gpointer)colours);
	gtk_grid_attach(key, square, 0, row, 1, 1);
	label = gtk_label_new(name);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_grid_attach(key, label, 1, row, 1, 1);
	if (amount)
	{
		// an amount stays on one line
		GtkWidget *value = dialog_value_label(amount);
		gtk_label_set_line_wrap(GTK_LABEL(value), FALSE);
		gtk_label_set_width_chars(GTK_LABEL(value), -1);
		gtk_grid_attach(key, value, 1, row + 1, 1, 1);
	}
	g_free(name);
}

GtkWidget *dialog_pie_new(int used_permille, const char *used_text, const char *free_text)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18), *area = gtk_drawing_area_new(), *key = gtk_grid_new();
	const char *tab = strchr(used_text, '\t');
	char *name = g_strndup(used_text, tab ? (gsize)(tab - used_text) : strlen(used_text));

	used_permille = CLAMP(used_permille, 0, 1000);
	gtk_widget_set_size_request(area, PIE_WIDTH, PIE_HEIGHT);
	gtk_widget_set_valign(area, GTK_ALIGN_CENTER);
	g_signal_connect(area, "draw", G_CALLBACK(pie_draw), GINT_TO_POINTER(used_permille));
	atk_object_set_name(gtk_widget_get_accessible(area), name);
	g_free(name);

	gtk_grid_set_column_spacing(GTK_GRID(key), 8);
	gtk_grid_set_row_spacing(GTK_GRID(key), 2);
	gtk_widget_set_valign(key, GTK_ALIGN_CENTER);
	pie_key(GTK_GRID(key), 0, used_text, &pie_used);
	pie_key(GTK_GRID(key), 2, free_text, &pie_free);
	gtk_widget_set_margin_top(gtk_grid_get_child_at(GTK_GRID(key), 1, 2), 8);

	gtk_box_pack_start(GTK_BOX(box), area, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), key, TRUE, TRUE, 0);
	return box;
}
