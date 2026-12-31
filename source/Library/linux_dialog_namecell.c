/* Directory Opus 5, AxRT (Linux) port.
 *
 * The cell of a text in a lister of GTK widgets. The text cell of GTK breaks
 * a text at a width but into any number of rows; this one stops at a number
 * of rows, as the lister of DOpus does (Environment, Name rows).
 *
 * A list asks for the size of each of its rows, also of those out of sight.
 * A layout of Pango for each text would keep the window from answering for
 * a second with ten thousand files, so ASCII texts are added up from the
 * widths of their characters.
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

/* ASCII in the font of the list, in units of Pango */
static struct
{
	PangoContext *context;
	guint serial;
	int height; /* of a row, in pixels */
	int widths[128];
} ascii;

static void measure_ascii(GtkWidget *widget)
{
	PangoContext *context = gtk_widget_get_pango_context(widget);
	guint serial = pango_context_get_serial(context);

	if (ascii.context == context && ascii.serial == serial)
		return;
	PangoLayout *layout = gtk_widget_create_pango_layout(widget, NULL);
	for (int code = ' '; code < 127; ++code)
	{
		const char text[] = {(char)code, 0};

		pango_layout_set_text(layout, text, 1);
		pango_layout_get_size(layout, &ascii.widths[code], NULL);
	}
	pango_layout_get_pixel_size(layout, NULL, &ascii.height);
	g_object_unref(layout);
	ascii.context = context;
	ascii.serial = serial;
}

/* Is the text ASCII that surely takes one row of that width in pixels? */
static gboolean ascii_fits(const char *text, int width)
{
	gint64 used = 0;

	for (; *text; ++text)
	{
		if (*text < ' ' || *text > '~')
			return FALSE;
		used += ascii.widths[(int)*text];
	}
	/* A pair of characters may stand a little further apart */
	return used + used / 50 <= (gint64)width * PANGO_SCALE;
}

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

/* The columns have their widths from the lister, whatever a cell asks for */
static void name_cell_width(GtkCellRenderer *renderer, GtkWidget *widget, int *minimum, int *natural)
{
	int xpad;

	(void)widget;
	gtk_cell_renderer_get_padding(renderer, &xpad, NULL);
	if (minimum)
		*minimum = 2 * xpad;
	if (natural)
		*natural = 2 * xpad;
}

static void name_cell_height(GtkCellRenderer *renderer, GtkWidget *widget, int *minimum, int *natural)
{
	const NameCell *cell = (const NameCell *)renderer;
	gboolean wraps = name_wraps(cell);
	g_autofree char *text = NULL;
	int height, xpad, ypad;

	g_object_get(renderer, "text", &text, NULL);
	gtk_cell_renderer_get_padding(renderer, &xpad, &ypad);
	measure_ascii(widget);
	if (!text || ascii_fits(text, wraps ? cell->width - 2 * xpad : G_MAXINT))
		height = ascii.height;
	else
	{
		PangoLayout *layout =
			wraps ? name_layout(renderer, widget, G_MAXINT) : gtk_widget_create_pango_layout(widget, text);

		pango_layout_get_pixel_size(layout, NULL, &height);
		g_object_unref(layout);
	}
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

	cell->get_preferred_width = name_cell_width;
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
