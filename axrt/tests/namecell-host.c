/* The heights of the cells in a lister of GTK widgets
   (Library/linux_dialog_namecell.c): those of a layout of Pango, for texts
   it adds up itself (ASCII) and for others, in one row and broken into
   several, in more than one font; ASCII texts much faster than layouts. */
#include <gtk/gtk.h>
#include <stdio.h>
#include "linux_dialog_namecell.h"

static const char *const texts[] = {
	"",
	"a",
	"readme.txt",
	"AVAWAToTyLTV.VAVA",
	"fi ffi fl -> != www iiiiiiiiii",
	"a name of several words that breaks between them.tar.gz",
	"a-name-without-a-space-that-breaks-anywhere-0123456789-0123456789-0123456789-0123456789.tar.gz",
	"za\305\274\303\263\305\202\304\207 g\304\231\305\233l\304\205 ja\305\272\305\204.txt",
	"\346\227\245\346\234\254\350\252\236\343\201\256\345\220\215\345\211\215.txt",
	"two\nlines",
	"tab\tand ~!@#$%^&*()_+{}|:\"<>?",
};
static const char *const fonts[] = {"Sans 10", "Serif Italic 13", "Monospace Bold 8"};
static const int widths[] = {30, 77, 120, 300, 900};

static int failures;

static int layout_height(GtkWidget *widget, const char *text, int rows, int width)
{
	PangoLayout *layout = gtk_widget_create_pango_layout(widget, text);
	int height;

	if (rows > 1)
	{
		pango_layout_set_width(layout, width * PANGO_SCALE);
		pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
		pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
		pango_layout_set_height(layout, -rows);
	}
	pango_layout_get_pixel_size(layout, NULL, &height);
	g_object_unref(layout);
	return height;
}

static void check_height(GtkWidget *widget, GtkCellRenderer *cell, const char *text, int rows, int width)
{
	int xpad, ypad, height, expected;

	gtk_cell_renderer_get_padding(cell, &xpad, &ypad);
	dialog_name_cell_wrap(cell, rows, width);
	g_object_set(cell, "text", text, NULL);
	gtk_cell_renderer_get_preferred_height(cell, widget, NULL, &height);
	expected = layout_height(widget, text, rows, width - 2 * xpad) + 2 * ypad;
	if (height == expected)
		return;
	printf("FAIL \"%s\" in %d rows of %d pixels: %d high, not %d\n", text, rows, width, height, expected);
	++failures;
}

/* Until the list has the font: it takes the style with its next frame */
static gboolean has_family(GtkWidget *widget, const char *family)
{
	for (int ms = 0; ms < 5000; ++ms)
	{
		PangoContext *context = gtk_widget_get_pango_context(widget);

		if (!g_strcmp0(pango_font_description_get_family(pango_context_get_font_description(context)), family))
			return TRUE;
		while (gtk_events_pending())
			gtk_main_iteration();
		g_usleep(1000);
	}
	return FALSE;
}

static void check_font(GtkWidget *widget, GtkCellRenderer *cell, GtkCssProvider *css, const char *font)
{
	PangoFontDescription *wanted = pango_font_description_from_string(font);
	const char *family = pango_font_description_get_family(wanted);
	g_autofree char *rule =
		g_strdup_printf("* { font: %s %s %dpt %s; }",
						pango_font_description_get_style(wanted) == PANGO_STYLE_ITALIC ? "italic" : "normal",
						pango_font_description_get_weight(wanted) == PANGO_WEIGHT_BOLD ? "bold" : "normal",
						pango_font_description_get_size(wanted) / PANGO_SCALE,
						family);

	gtk_css_provider_load_from_data(css, rule, -1, NULL);
	if (!has_family(widget, family))
	{
		printf("FAIL the list does not have the font %s\n", font);
		++failures;
	}
	for (size_t text = 0; text < G_N_ELEMENTS(texts); ++text)
		for (int rows = 1; rows <= 4; ++rows)
			for (size_t width = 0; width < G_N_ELEMENTS(widths); ++width)
				check_height(widget, cell, texts[text], rows, widths[width]);
	pango_font_description_free(wanted);
}

/* The time a thousand names take, by the cell and by layouts */
static void check_speed(GtkWidget *widget, GtkCellRenderer *cell)
{
	gint64 start = g_get_monotonic_time(), cells, layouts;
	int height;

	dialog_name_cell_wrap(cell, 3, 300);
	for (int n = 0; n < 1000; ++n)
	{
		g_autofree char *name = g_strdup_printf("document %04d.txt", n);

		g_object_set(cell, "text", name, NULL);
		gtk_cell_renderer_get_preferred_height(cell, widget, NULL, &height);
	}
	cells = g_get_monotonic_time() - start;
	start = g_get_monotonic_time();
	for (int n = 0; n < 1000; ++n)
	{
		g_autofree char *name = g_strdup_printf("document %04d.txt", n);

		layout_height(widget, name, 3, 300);
	}
	layouts = g_get_monotonic_time() - start;
	printf("a thousand names: %d us by the cell, %d us by layouts\n", (int)cells, (int)layouts);
	if (cells * 4 > layouts)
	{
		printf("FAIL the cell takes as long as layouts\n");
		++failures;
	}
}

int main(int argc, char **argv)
{
	gtk_init(&argc, &argv);
	GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL), *list = gtk_tree_view_new();
	GtkCellRenderer *cell = g_object_ref_sink(dialog_name_cell_new());
	GtkCssProvider *css = gtk_css_provider_new();

	gtk_container_add(GTK_CONTAINER(window), list);
	gtk_style_context_add_provider_for_screen(
		gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
	gtk_widget_show_all(window);
	for (size_t font = 0; font < G_N_ELEMENTS(fonts); ++font)
		check_font(list, cell, css, fonts[font]);
	check_speed(list, cell);
	gtk_widget_destroy(window);
	g_object_unref(cell);
	g_object_unref(css);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
