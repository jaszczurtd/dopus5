/* Directory Opus 5, AxRT (Linux) port.
 *
 * The preview of the selected files in a lister of GTK widgets. Each file
 * has a section; the workers of linux_preview_host.c start dopus-preview for
 * it and this pane shows what comes back, on a timer of the main loop.
 */
#include "linux_dialog_preview_pane.h"
#include "linux_dialog_host.h"
#include "../Program/linux_preview_host.h"
#include <sys/stat.h>
#include <string.h>

enum {
	SECTIONS_MAX = 20, /* files with a section; the title counts them all */
	IMAGE_WIDTH = 320, /* the size pictures are asked for at most */
	IMAGE_HEIGHT = 240,
	TICK_MS = 40,
	PANE_WIDTH = 260,
	SAMPLE_LINES = 12,
};

typedef struct PreviewPane PreviewPane;

typedef struct
{
	PreviewPane *pane;
	char *path;
	gboolean folder;
	gboolean play;	 /* the film was asked to run */
	gboolean paused; /* the user stopped it */
	guint64 size;
	gint64 changed;
	char access[16];
	PreviewHost *host;
	PreviewFrame frame; /* the latest answer, its picture copied to image */
	cairo_surface_t *image;
	GtkWidget *box, *picture, *note, *controls, *toggle, *time, *seek, *details;
	char *shown; /* the details as the grid has them */
} Section;

struct PreviewPane
{
	GtkWidget *root, *title, *list, *empty;
	PreviewIcons *icons;
	DialogPreviewChanged changed;
	gpointer data;
	GPtrArray *sections;
	char *words[DIALOG_PREVIEW_WORDS];
	unsigned int count;
	Section *preferred; /* the film the user started last */
	guint timer;
};

static void pane_wake(PreviewPane *pane);

/************************************ Texts ************************************/

/* A size as DOpus writes it in units: "512B", "1.5MB" */
static void size_units(guint64 bytes, GString *text)
{
	static const char units[][3] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
	unsigned int unit = 0;
	double value = bytes;

	for (; value >= 1023.95 && unit < G_N_ELEMENTS(units) - 1; ++unit)
		value /= 1024.0;
	if (unit)
		g_string_append_printf(text, "%.1f%s", value, units[unit]);
	else
		g_string_append_printf(text, "%" G_GUINT64_FORMAT "B", bytes);
}

static void timestamp(long long ms, GString *text)
{
	unsigned long seconds = ms / 1000;

	if (seconds >= 3600)
		g_string_append_printf(text, "%lu:%02lu:%02lu", seconds / 3600, seconds / 60 % 60, seconds % 60);
	else
		g_string_append_printf(text, "%02lu:%02lu", seconds / 60, seconds % 60);
}

static void access_text(mode_t mode, char *text)
{
	static const char letters[] = "rwxrwxrwx";

	for (int bit = 0; bit < 9; ++bit)
		text[bit] = mode & (0400 >> bit) ? letters[bit] : '-';
	text[9] = 0;
}

/************************************ Details ************************************/

/* A line of the details: its word, a tab and its value, "-" for none */
static void detail(const Section *s, GString *text, int word, const char *value)
{
	g_string_append_printf(text, "%s\t", s->pane->words[word]);
	if (!value || !*value)
		value = "-";
	/* A name may hold a tab or a line end, which part the lines here */
	for (; *value; ++value)
		g_string_append_c(text, *value == '\t' || *value == '\n' ? ' ' : *value);
	g_string_append_c(text, '\n');
}

static void film_details(const Section *s, GString *text)
{
	const PreviewFrame *f = &s->frame;
	GString *value = g_string_new(NULL);

	if (f->duration_ms > 0)
		timestamp(f->duration_ms, value);
	detail(s, text, DIALOG_PREVIEW_DURATION, value->str);
	g_string_truncate(value, 0);
	if (f->source_width && f->source_height)
		g_string_printf(value, "%d x %d", f->source_width, f->source_height);
	detail(s, text, DIALOG_PREVIEW_RESOLUTION, value->str);
	detail(s, text, DIALOG_PREVIEW_CODEC, f->codec);
	g_string_truncate(value, 0);
	if (f->bitrate >= 1000000)
		g_string_printf(value, "%lld.%lld Mb/s", f->bitrate / 1000000, f->bitrate / 100000 % 10);
	else if (f->bitrate > 0)
		g_string_printf(value, "%lld kb/s", f->bitrate / 1000);
	detail(s, text, f->total_bitrate ? DIALOG_PREVIEW_TOTAL_RATE : DIALOG_PREVIEW_BITRATE, value->str);
	g_string_free(value, TRUE);
}

/* The files and folders in a folder and the size of all below it: "..."
   while they are counted, a note when some could not be */
static void folder_details(const Section *s, GString *text)
{
	const PreviewFrame *f = &s->frame;
	const char *pending = f->complete ? "-" : "...";
	GString *value = g_string_new(pending);

	if (f->counted)
		g_string_printf(value, "%llu", f->files);
	detail(s, text, DIALOG_PREVIEW_FILES, value->str);
	if (f->counted)
		g_string_printf(value, "%llu", f->folders);
	detail(s, text, DIALOG_PREVIEW_FOLDERS, value->str);
	if (f->counted)
	{
		g_string_truncate(value, 0);
		size_units(f->bytes, value);
		if (!f->complete)
			g_string_append(value, " ...");
		else if (f->partial || f->blocked)
			g_string_append_printf(value, " (%s)", s->pane->words[DIALOG_PREVIEW_PARTIAL]);
	}
	detail(s, text, DIALOG_PREVIEW_SIZE, value->str);
	g_string_free(value, TRUE);
}

static void file_details(const Section *s, GString *text)
{
	const PreviewFrame *f = &s->frame;
	GString *value = g_string_new(NULL);

	detail(s, text, DIALOG_PREVIEW_TYPE, f->mime);
	size_units(s->size, value);
	detail(s, text, DIALOG_PREVIEW_SIZE, value->str);
	if (f->video)
		film_details(s, text);
	else if (f->source_width > 0)
	{
		g_string_printf(value, "%d x %d", f->source_width, f->source_height);
		detail(s, text, DIALOG_PREVIEW_RESOLUTION, value->str);
	}
	g_string_free(value, TRUE);
}

static GtkWidget *wrapped_label(const char *text)
{
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 16);
	return label;
}

static GtkWidget *detail_label(const char *text, gboolean value, gboolean path)
{
	GtkWidget *label = value ? wrapped_label(text) : gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_label_set_yalign(GTK_LABEL(label), 0.0);
	if (!value)
		gtk_style_context_add_class(gtk_widget_get_style_context(label), "dim-label");
	else if (path)
	{
		gtk_label_set_selectable(GTK_LABEL(label), TRUE);
		gtk_widget_set_can_focus(label, FALSE);
	}
	gtk_widget_set_hexpand(label, value);
	return label;
}

static void destroy_detail(GtkWidget *label, gpointer data)
{
	(void)data;
	gtk_widget_destroy(label);
}

/* The details of a section, drawn again only when one of them changed */
static void show_details(Section *s)
{
	GString *text = g_string_new(NULL);

	if (s->folder)
		folder_details(s, text);
	else
		file_details(s, text);
	detail(s, text, DIALOG_PREVIEW_ACCESS, s->frame.access[0] ? s->frame.access : s->access);
	detail(s, text, DIALOG_PREVIEW_PATH, s->path);
	if (!g_strcmp0(text->str, s->shown))
	{
		g_string_free(text, TRUE);
		return;
	}
	g_free(s->shown);
	s->shown = g_string_free(text, FALSE);
	gtk_container_foreach(GTK_CONTAINER(s->details), destroy_detail, NULL);
	char **lines = g_strsplit(s->shown, "\n", -1);
	for (int row = 0; lines[row] && lines[row][0]; ++row)
	{
		char *value = strchr(lines[row], '\t');

		if (!value)
			break;
		*value++ = 0;
		gtk_grid_attach(GTK_GRID(s->details), detail_label(lines[row], FALSE, FALSE), 0, row, 1, 1);
		gtk_grid_attach(GTK_GRID(s->details), detail_label(value, TRUE, !lines[row + 1][0]), 1, row, 1, 1);
	}
	g_strfreev(lines);
	gtk_widget_show_all(s->details);
}

/************************************ Section ************************************/

/* Cairo uses premultiplied colours. Only application icons retain alpha. */
static guint32 icon_pixel(const unsigned char *in)
{
	guint32 a = in[0];
	return (a << 24) | (in[1] * a / 255 << 16) | (in[2] * a / 255 << 8) | (in[3] * a / 255);
}

static cairo_surface_t *take_image(cairo_surface_t *image, const PreviewFrame *frame)
{
	if (!image || cairo_image_surface_get_width(image) != frame->width ||
		cairo_image_surface_get_height(image) != frame->height)
	{
		g_clear_pointer(&image, cairo_surface_destroy);
		image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, frame->width, frame->height);
	}
	if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS)
	{
		cairo_surface_destroy(image);
		return NULL;
	}
	cairo_surface_flush(image);
	unsigned char *rows = cairo_image_surface_get_data(image);
	int stride = cairo_image_surface_get_stride(image);
	for (int y = 0; y < frame->height; ++y)
	{
		const unsigned char *in = frame->pixels + (size_t)y * frame->width * 4;
		guint32 *out = (guint32 *)(void *)(rows + (size_t)y * stride);

		for (int x = 0; x < frame->width; ++x, in += 4)
			out[x] = frame->icon ? icon_pixel(in) : 0xff000000 | (guint32)in[1] << 16 | (guint32)in[2] << 8 | in[3];
	}
	cairo_surface_mark_dirty(image);
	return image;
}

/* GTK needs the height for the available width before it allocates the
   drawing area. A size request during size-allocate comes too late. */
typedef struct
{
	GtkDrawingArea parent;
	Section *section;
} PreviewPicture;

typedef GtkDrawingAreaClass PreviewPictureClass;

G_DEFINE_TYPE(PreviewPicture, preview_picture, GTK_TYPE_DRAWING_AREA)

static GtkSizeRequestMode picture_request_mode(GtkWidget *widget)
{
	(void)widget;
	return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static double picture_scale(const Section *s, int width)
{
	int image = cairo_image_surface_get_width(s->image);

	return image > width ? (double)width / image : 1.0;
}

static void picture_height_for_width(GtkWidget *picture, int width, int *minimum, int *natural)
{
	const Section *s = ((PreviewPicture *)picture)->section;
	int height = 0;

	if (s->image)
		height = MAX(1, (int)(cairo_image_surface_get_height(s->image) * picture_scale(s, width) + 0.5));
	if (minimum)
		*minimum = height;
	if (natural)
		*natural = height;
}

static void picture_height(GtkWidget *picture, int *minimum, int *natural)
{
	picture_height_for_width(picture, IMAGE_WIDTH, minimum, natural);
}

static gboolean picture_draw(GtkWidget *picture, cairo_t *cr)
{
	const Section *s = ((PreviewPicture *)picture)->section;
	int width = gtk_widget_get_allocated_width(picture);

	if (!s->image)
		return FALSE;
	double scale = picture_scale(s, width);
	cairo_translate(cr, (int)((width - cairo_image_surface_get_width(s->image) * scale) / 2), 0);
	cairo_scale(cr, scale, scale);
	cairo_set_source_surface(cr, s->image, 0, 0);
	cairo_paint(cr);
	return TRUE;
}

static void preview_picture_class_init(PreviewPictureClass *class)
{
	GtkWidgetClass *widget = GTK_WIDGET_CLASS(class);

	widget->get_request_mode = picture_request_mode;
	widget->get_preferred_height = picture_height;
	widget->get_preferred_height_for_width = picture_height_for_width;
	widget->draw = picture_draw;
}

static void preview_picture_init(PreviewPicture *picture)
{
	gtk_widget_add_events(GTK_WIDGET(picture), GDK_BUTTON_PRESS_MASK);
	gtk_widget_set_no_show_all(GTK_WIDGET(picture), TRUE);
}

static gboolean is_film(const Section *s)
{
	return s->frame.video && !s->frame.blocked;
}

static void show_film(Section *s)
{
	GString *time = g_string_new(NULL);

	timestamp(s->frame.position_ms, time);
	g_string_append(time, " / ");
	timestamp(s->frame.duration_ms, time);
	gtk_label_set_text(GTK_LABEL(s->time), time->str);
	g_string_free(time, TRUE);
	gtk_range_set_range(GTK_RANGE(s->seek), 0, MAX(s->frame.duration_ms, 1));
	gtk_range_set_value(GTK_RANGE(s->seek), s->frame.position_ms);
	gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_image(GTK_BUTTON(s->toggle))),
								 s->play ? "media-playback-pause-symbolic" : "media-playback-start-symbolic",
								 GTK_ICON_SIZE_MENU);
}

/* What stands for the contents when there is no picture: a sample of a
   text, dots while the file is read, a word when nothing can be shown */
static void show_note(Section *s)
{
	const PreviewFrame *f = &s->frame;
	gboolean wanted = !s->folder && !s->image;

	gtk_widget_set_visible(s->note, wanted);
	if (!wanted)
		return;
	if (f->text[0] && g_utf8_validate(f->text, -1, NULL))
		gtk_label_set_text(GTK_LABEL(s->note), f->text);
	else
		gtk_label_set_text(GTK_LABEL(s->note), f->complete ? s->pane->words[DIALOG_PREVIEW_NONE] : "...");
	gtk_label_set_xalign(GTK_LABEL(s->note), f->text[0] ? 0.0 : 0.5);
}

static void show_section(Section *s)
{
	if (!s->folder)
	{
		gtk_widget_set_visible(s->picture, s->image != NULL);
		gtk_widget_queue_resize(s->picture);
	}
	show_note(s);
	gtk_widget_set_visible(s->controls, is_film(s));
	if (is_film(s))
		show_film(s);
	show_details(s);
}

static void control(Section *s, gboolean play, long long seek)
{
	previewhost_control(s->host, play, seek);
	s->play = play;
	s->frame.waiting = s->frame.complete = FALSE;
	pane_wake(s->pane);
}

/* One film of the pane runs: the one the user started, else the first
   that the user did not stop */
static void run_films(PreviewPane *pane)
{
	Section *active = NULL;

	for (unsigned int i = 0; i < pane->sections->len; ++i)
	{
		Section *s = g_ptr_array_index(pane->sections, i);

		if (is_film(s) && !s->paused && (!active || s == pane->preferred))
			active = s;
	}
	for (unsigned int i = 0; i < pane->sections->len; ++i)
	{
		Section *s = g_ptr_array_index(pane->sections, i);

		if (is_film(s) && s->play != (active == s))
		{
			control(s, active == s, -1);
			show_film(s);
		}
	}
}

/* A click on a film or on its button stops it or lets it run */
static void toggle_film(Section *s)
{
	if (!is_film(s))
		return;
	s->paused = s->play;
	if (!s->paused)
		s->pane->preferred = s;
	run_films(s->pane);
}

static gboolean picture_press(GtkWidget *picture, GdkEventButton *event, gpointer data)
{
	(void)picture;
	if (event->button != 1 || event->type != GDK_BUTTON_PRESS)
		return FALSE;
	toggle_film(data);
	return TRUE;
}

static void toggle_clicked(GtkButton *button, gpointer data)
{
	(void)button;
	toggle_film(data);
}

static gboolean seek_moved(GtkRange *range, GtkScrollType scroll, double value, gpointer data)
{
	Section *s = data;

	(void)range;
	(void)scroll;
	if (is_film(s))
		control(s, s->play, CLAMP(value, 0, (double)s->frame.duration_ms));
	return FALSE;
}

static void section_free(gpointer data)
{
	Section *s = data;

	if (s->pane->preferred == s)
		s->pane->preferred = NULL;
	previewhost_close(s->host);
	gtk_widget_destroy(s->box);
	g_object_unref(s->box);
	g_clear_pointer(&s->image, cairo_surface_destroy);
	g_free(s->shown);
	g_free(s->path);
	g_free(s);
}

static GtkWidget *film_controls(Section *s)
{
	GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

	s->toggle = gtk_button_new_from_icon_name("media-playback-pause-symbolic", GTK_ICON_SIZE_MENU);
	gtk_button_set_relief(GTK_BUTTON(s->toggle), GTK_RELIEF_NONE);
	gtk_widget_set_focus_on_click(s->toggle, FALSE);
	g_signal_connect(s->toggle, "clicked", G_CALLBACK(toggle_clicked), s);
	s->time = gtk_label_new("");
	s->seek = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 1000);
	gtk_scale_set_draw_value(GTK_SCALE(s->seek), FALSE);
	gtk_widget_set_can_focus(s->seek, FALSE);
	g_signal_connect(s->seek, "change-value", G_CALLBACK(seek_moved), s);
	gtk_box_pack_start(GTK_BOX(controls), s->toggle, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(controls), s->time, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(controls), s->seek, TRUE, TRUE, 0);
	gtk_widget_set_no_show_all(controls, TRUE);
	gtk_widget_show(s->toggle);
	gtk_widget_show(s->time);
	gtk_widget_show(s->seek);
	return controls;
}

/* The widgets of a section: the name, the picture or the icon of a
   folder, the note, the controls of a film and the details */
static void section_build(Section *s)
{
	char *name = g_path_get_basename(s->path), *shown = g_filename_display_name(name);
	GtkWidget *title = wrapped_label(shown);
	PangoAttrList *bold = pango_attr_list_new();

	pango_attr_list_insert(bold, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
	gtk_label_set_attributes(GTK_LABEL(title), bold);
	pango_attr_list_unref(bold);
	gtk_label_set_xalign(GTK_LABEL(title), 0.0);
	/* The section keeps its widgets until it goes, also when the pane
	   is closing around it */
	s->box = g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 6));
	g_object_set(s->box, "margin", 10, NULL);
	gtk_box_pack_start(GTK_BOX(s->box), title, FALSE, FALSE, 0);
	if (s->folder)
	{
		s->picture = gtk_image_new_from_icon_name("folder", GTK_ICON_SIZE_DIALOG);
		gtk_widget_set_halign(s->picture, GTK_ALIGN_START);
	}
	else
	{
		s->picture = g_object_new(preview_picture_get_type(), NULL);
		((PreviewPicture *)s->picture)->section = s;
		g_signal_connect(s->picture, "button-press-event", G_CALLBACK(picture_press), s);
	}
	s->note = wrapped_label("...");
	gtk_label_set_lines(GTK_LABEL(s->note), SAMPLE_LINES);
	gtk_label_set_ellipsize(GTK_LABEL(s->note), PANGO_ELLIPSIZE_END);
	gtk_widget_set_no_show_all(s->note, TRUE);
	s->controls = film_controls(s);
	s->details = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(s->details), 10);
	gtk_grid_set_row_spacing(GTK_GRID(s->details), 3);
	gtk_box_pack_start(GTK_BOX(s->box), s->picture, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(s->box), s->note, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(s->box), s->controls, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(s->box), s->details, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(s->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
	g_free(name);
	g_free(shown);
}

/* A section for a file or a folder; other things (a pipe, a device) have
   none */
static Section *section_new(PreviewPane *pane, const char *path, const struct stat *st, gboolean play)
{
	Section *s;

	if (!S_ISREG(st->st_mode) && !S_ISDIR(st->st_mode))
		return NULL;
	s = g_new0(Section, 1);
	s->pane = pane;
	s->path = g_strdup(path);
	s->folder = S_ISDIR(st->st_mode);
	s->size = st->st_size;
	s->changed = (gint64)st->st_mtim.tv_sec * 1000000000 + st->st_mtim.tv_nsec;
	access_text(st->st_mode, s->access);
	s->play = play && !s->folder;
	s->host = previewhost_open(path, -1, IMAGE_WIDTH, IMAGE_HEIGHT, s->play, 0, s->folder);
	s->frame.complete = !s->host;
	section_build(s);
	gtk_box_pack_start(GTK_BOX(pane->list), s->box, FALSE, FALSE, 0);
	gtk_widget_show_all(s->box);
	show_section(s);
	return s;
}

/* The next answer for a section; is there more to come? */
static gboolean section_poll(Section *s)
{
	PreviewFrame frame;
	int result;

	if (!s->host || (s->frame.complete && !s->frame.waiting))
		return FALSE;
	result = previewhost_poll(s->host, &frame);
	if (result < 0)
	{
		s->frame.complete = s->frame.blocked = TRUE;
		s->frame.waiting = s->frame.playing = FALSE;
	}
	else if (result > 0)
	{
		gboolean picture = s->image != NULL;

		if (frame.pixels)
			s->image = take_image(s->image, &frame);
		/* The state records the presence of a picture, not each film frame. */
		if (picture != (s->image != NULL) || strcmp(s->frame.mime, frame.mime))
			s->pane->changed(s->pane->data, FALSE);
		s->frame = frame;
		s->frame.pixels = NULL;
	}
	if (result)
		show_section(s);
	return result >= 0;
}

/************************************ Pane ************************************/

static void show_title(PreviewPane *pane)
{
	char *title = pane->count ? g_strdup_printf("%s (%u)", pane->words[DIALOG_PREVIEW_TITLE], pane->count)
							  : g_strdup(pane->words[DIALOG_PREVIEW_TITLE]);

	gtk_label_set_text(GTK_LABEL(pane->title), title);
	gtk_label_set_text(GTK_LABEL(pane->empty), pane->words[DIALOG_PREVIEW_NONE]);
	gtk_widget_set_visible(pane->empty, pane->sections->len == 0);
	g_free(title);
}

static gboolean pane_tick(gpointer data)
{
	PreviewPane *pane = data;
	int icons = previewicons_poll(pane->icons);
	gboolean more = (icons & PREVIEW_ICONS_PENDING) != 0;

	if (icons & PREVIEW_ICONS_CHANGED)
		pane->changed(pane->data, TRUE);
	for (unsigned int i = 0; i < pane->sections->len; ++i)
	{
		Section *s = g_ptr_array_index(pane->sections, i);

		more |= section_poll(s);
		/* Not a file after all: the helper looked at it on the disk */
		if (s->frame.not_file)
		{
			g_ptr_array_remove_index(pane->sections, i--);
			pane->count -= pane->count > 0;
			show_title(pane);
			pane->changed(pane->data, FALSE);
		}
	}
	run_films(pane);
	if (!more)
		pane->timer = 0;
	return more ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void pane_wake(PreviewPane *pane)
{
	if (!pane->timer)
		pane->timer = g_timeout_add(TICK_MS, pane_tick, pane);
}

cairo_surface_t *dialog_preview_pane_icon(GtkWidget *widget, const char *path, int size, guint64 revision)
{
	PreviewPane *pane = g_object_get_data(G_OBJECT(widget), "preview");
	int pending;
	const unsigned char *pixels = previewicons_get(&pane->icons, path, size, revision, &pending);

	if (pending)
		pane_wake(pane);
	if (!pixels)
		return NULL;
	PreviewFrame icon = {.width = size, .height = size, .icon = TRUE, .pixels = pixels};
	return take_image(NULL, &icon);
}

void dialog_preview_pane_reset_icons(GtkWidget *widget)
{
	PreviewPane *pane = g_object_get_data(G_OBJECT(widget), "preview");

	g_clear_pointer(&pane->icons, previewicons_free);
}

/* The section the pane has for a file that did not change since */
static Section *known_section(GPtrArray *sections, const char *path, const struct stat *st)
{
	for (unsigned int i = 0; i < sections->len; ++i)
	{
		Section *s = g_ptr_array_index(sections, i);

		if (!strcmp(s->path, path) && s->size == (guint64)st->st_size && s->folder == S_ISDIR(st->st_mode) &&
			s->changed == (gint64)st->st_mtim.tv_sec * 1000000000 + st->st_mtim.tv_nsec)
			return g_ptr_array_steal_index(sections, i);
	}
	return NULL;
}

void dialog_preview_pane_show(GtkWidget *widget, char **paths, unsigned int count)
{
	PreviewPane *pane = g_object_get_data(G_OBJECT(widget), "preview");
	GPtrArray *old = pane->sections;

	pane->sections = g_ptr_array_new_with_free_func(section_free);
	for (char **path = paths; path && *path && pane->sections->len < SECTIONS_MAX; ++path)
	{
		struct stat st;
		Section *s = NULL;

		if (!stat(*path, &st) && !(s = known_section(old, *path, &st)))
			s = section_new(pane, *path, &st, count == 1);
		if (!s)
			continue;
		gtk_box_reorder_child(GTK_BOX(pane->list), s->box, pane->sections->len);
		g_ptr_array_add(pane->sections, s);
	}
	g_ptr_array_free(old, TRUE);
	pane->count = count;
	show_title(pane);
	run_films(pane);
	pane_wake(pane);
}

void dialog_preview_pane_words(GtkWidget *widget, char **words)
{
	PreviewPane *pane = g_object_get_data(G_OBJECT(widget), "preview");

	for (int word = 0; word < DIALOG_PREVIEW_WORDS && words[word]; ++word)
	{
		g_free(pane->words[word]);
		pane->words[word] = g_strdup(words[word]);
	}
	show_title(pane);
}

void dialog_preview_pane_state(GtkWidget *widget, GString *state)
{
	const PreviewPane *pane = g_object_get_data(G_OBJECT(widget), "preview");
	unsigned int pictures = 0;

	for (unsigned int i = 0; i < pane->sections->len; ++i)
		pictures += ((const Section *)g_ptr_array_index(pane->sections, i))->image != NULL;
	g_string_append_printf(
		state,
		"%u %u %s",
		pane->sections->len,
		pictures,
		pane->sections->len ? ((const Section *)g_ptr_array_index(pane->sections, 0))->frame.mime : "");
}

static void pane_free(gpointer data)
{
	PreviewPane *pane = data;

	if (pane->timer)
		g_source_remove(pane->timer);
	previewicons_free(pane->icons);
	g_ptr_array_free(pane->sections, TRUE);
	for (int word = 0; word < DIALOG_PREVIEW_WORDS; ++word)
		g_free(pane->words[word]);
	g_free(pane);
	/* The workers end the programs that still read files */
	previewhost_cleanup();
}

/* dopus-preview is beside this program */
static void find_program(void)
{
	char *self = g_file_read_link("/proc/self/exe", NULL);
	char *directory = self ? g_path_get_dirname(self) : NULL;
	char *program = directory ? g_build_filename(directory, "dopus-preview", NULL) : NULL;

	previewhost_init(program);
	g_free(program);
	g_free(directory);
	g_free(self);
}

GtkWidget *dialog_preview_pane_new(DialogPreviewChanged changed, gpointer data)
{
	static const char *const words[DIALOG_PREVIEW_WORDS] = {
		"Preview",
		"No preview",
		"Type",
		"Size",
		"Duration",
		"Resolution",
		"Codec",
		"Bitrate",
		"Total bitrate",
		"Access",
		"Path",
		"Files",
		"Folders",
		"Partial",
	};
	PreviewPane *pane = g_new0(PreviewPane, 1);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	find_program();
	pane->changed = changed;
	pane->data = data;
	pane->sections = g_ptr_array_new_with_free_func(section_free);
	for (int word = 0; word < DIALOG_PREVIEW_WORDS; ++word)
		pane->words[word] = g_strdup(words[word]);
	pane->root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	pane->title = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(pane->title), 0.0);
	g_object_set(pane->title, "margin-start", 10, "margin-end", 10, "margin-top", 5, "margin-bottom", 5, NULL);
	pane->list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	pane->empty = gtk_label_new("");
	gtk_style_context_add_class(gtk_widget_get_style_context(pane->empty), "dim-label");
	g_object_set(pane->empty, "margin", 20, NULL);
	gtk_widget_set_no_show_all(pane->empty, TRUE);
	gtk_box_pack_start(GTK_BOX(body), pane->list, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(body), pane->empty, FALSE, FALSE, 0);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scroll), body);
	gtk_box_pack_start(GTK_BOX(pane->root), pane->title, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pane->root), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(pane->root), scroll, TRUE, TRUE, 0);
	gtk_widget_set_size_request(pane->root, PANE_WIDTH, -1);
	gtk_style_context_add_class(gtk_widget_get_style_context(pane->root), "dopus-preview");
	g_object_set_data_full(G_OBJECT(pane->root), "preview", pane, pane_free);
	show_title(pane);
	return pane->root;
}
