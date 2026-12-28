/* Directory Opus 5, AxRT (Linux) port.
 *
 * The cell of a name in a lister of GTK widgets. The text cell of GTK breaks
 * a text at a width but into any number of rows; this one stops at a number
 * of rows, as the lister of DOpus does (Environment, Name rows).
 */
#include "linux_dialog_namecell.h"

typedef struct
{
	GtkCellRendererText parent;
	int rows, width;
} NameCell;

typedef struct
{
	GtkCellRendererTextClass parent_class;
} NameCellClass;

G_DEFINE_TYPE(NameCell, name_cell, GTK_TYPE_CELL_RENDERER_TEXT)

static gboolean name_wraps(const NameCell *cell)
{
	return cell->rows > 1 && cell->width > 0;
}

/* The colour DOpus gave the row, which a selected row does not show */
static void name_colour(GtkCellRenderer *renderer, PangoLayout *layout)
{
	GdkRGBA *colour = NULL;
	gboolean coloured = FALSE;

	g_object_get(renderer, "foreground-rgba", &colour, "foreground-set", &coloured, NULL);
	if (coloured && colour)
	{
		PangoAttrList *attributes = pango_attr_list_new();

		pango_attr_list_insert(
			attributes,
			pango_attr_foreground_new(colour->red * 65535.0, colour->green * 65535.0, colour->blue * 65535.0));
		pango_attr_list_insert(attributes, pango_attr_foreground_alpha_new(MAX(colour->alpha * 65535.0, 1.0)));
		pango_layout_set_attributes(layout, attributes);
		pango_attr_list_unref(attributes);
	}
	g_clear_pointer(&colour, gdk_rgba_free);
}

/* The text of the cell as it breaks in a cell of that width */
static PangoLayout *name_layout(GtkCellRenderer *renderer, GtkWidget *widget, int width)
{
	const NameCell *cell = (const NameCell *)renderer;
	char *text = NULL;
	int xpad;

	g_object_get(renderer, "text", &text, NULL);
	gtk_cell_renderer_get_padding(renderer, &xpad, NULL);
	PangoLayout *layout = gtk_widget_create_pango_layout(widget, text ? text : "");
	/* As wide as when the height of the row was asked for, so the text
	   breaks the same way when it is drawn */
	pango_layout_set_width(layout, MAX(MIN(width, cell->width) - 2 * xpad, 1) * PANGO_SCALE);
	pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	pango_layout_set_height(layout, -cell->rows);
	g_free(text);
	return layout;
}

static void name_cell_height(GtkCellRenderer *renderer, GtkWidget *widget, int *minimum, int *natural)
{
	int height, ypad;

	if (!name_wraps((const NameCell *)renderer))
	{
		GTK_CELL_RENDERER_CLASS(name_cell_parent_class)->get_preferred_height(renderer, widget, minimum, natural);
		return;
	}
	PangoLayout *layout = name_layout(renderer, widget, G_MAXINT);
	pango_layout_get_pixel_size(layout, NULL, &height);
	g_object_unref(layout);
	gtk_cell_renderer_get_padding(renderer, NULL, &ypad);
	if (minimum)
		*minimum = height + 2 * ypad;
	if (natural)
		*natural = height + 2 * ypad;
}

static void name_cell_height_for_width(GtkCellRenderer *renderer,
									   GtkWidget *widget,
									   int width,
									   int *minimum,
									   int *natural)
{
	(void)width;
	name_cell_height(renderer, widget, minimum, natural);
}

/* Where the text is in its cell: the rest of the cell is free room */
static void name_cell_area(GtkCellRenderer *renderer,
						   GtkWidget *widget,
						   GtkCellRendererState flags,
						   const GdkRectangle *cell_area,
						   GdkRectangle *aligned_area)
{
	int width, height, xpad, ypad;

	if (!name_wraps((const NameCell *)renderer))
	{
		GTK_CELL_RENDERER_CLASS(name_cell_parent_class)
			->get_aligned_area(renderer, widget, flags, cell_area, aligned_area);
		return;
	}
	PangoLayout *layout = name_layout(renderer, widget, cell_area->width);
	pango_layout_get_pixel_size(layout, &width, &height);
	g_object_unref(layout);
	gtk_cell_renderer_get_padding(renderer, &xpad, &ypad);
	aligned_area->x = cell_area->x + xpad;
	aligned_area->y = cell_area->y + ypad;
	aligned_area->width = MIN(width, cell_area->width - 2 * xpad);
	aligned_area->height = MIN(height, cell_area->height - 2 * ypad);
}

static void name_cell_render(GtkCellRenderer *renderer,
							 cairo_t *cr,
							 GtkWidget *widget,
							 const GdkRectangle *background_area,
							 const GdkRectangle *cell_area,
							 GtkCellRendererState flags)
{
	int xpad, ypad;

	if (!name_wraps((const NameCell *)renderer))
	{
		GTK_CELL_RENDERER_CLASS(name_cell_parent_class)
			->render(renderer, cr, widget, background_area, cell_area, flags);
		return;
	}
	PangoLayout *layout = name_layout(renderer, widget, cell_area->width);
	if (!(flags & GTK_CELL_RENDERER_SELECTED))
		name_colour(renderer, layout);
	gtk_cell_renderer_get_padding(renderer, &xpad, &ypad);
	cairo_save(cr);
	gdk_cairo_rectangle(cr, cell_area);
	cairo_clip(cr);
	gtk_render_layout(gtk_widget_get_style_context(widget), cr, cell_area->x + xpad, cell_area->y + ypad, layout);
	cairo_restore(cr);
	g_object_unref(layout);
}

static void name_cell_class_init(NameCellClass *class)
{
	GtkCellRendererClass *cell = GTK_CELL_RENDERER_CLASS(class);

	cell->get_preferred_height = name_cell_height;
	cell->get_preferred_height_for_width = name_cell_height_for_width;
	cell->get_aligned_area = name_cell_area;
	cell->render = name_cell_render;
}

static void name_cell_init(NameCell *cell)
{
	cell->rows = 1;
}

GtkCellRenderer *dialog_name_cell_new(void)
{
	return g_object_new(name_cell_get_type(), NULL);
}

void dialog_name_cell_wrap(GtkCellRenderer *renderer, int rows, int width)
{
	NameCell *cell = (NameCell *)renderer;

	cell->rows = rows;
	cell->width = width;
}
