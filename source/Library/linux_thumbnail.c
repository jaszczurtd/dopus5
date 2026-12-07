/* Directory Opus 5, AROS Public License version 1.1.
 * File previews for desktop and lister icons. Use the freedesktop cache
 * and thumbnail factory shared with Nemo. */
#include <gio/gio.h>
#include <pango/pangocairo.h>
#define GNOME_DESKTOP_USE_UNSTABLE_API
#include <libcinnamon-desktop/gnome-desktop-thumbnail.h>
#include <stdio.h>
#include <string.h>

static void preview_policy(gchar **policy, guint64 *max_bytes)
{
	const gchar *desktop = g_getenv("XDG_CURRENT_DESKTOP");
	g_autofree gchar *lower = g_ascii_strdown(desktop ? desktop : "", -1);
	const gchar *schema_name = "org.gnome.nautilus.preferences";
	if (strstr(lower, "cinnamon"))
		schema_name = "org.nemo.preferences";
	else if (strstr(lower, "mate"))
		schema_name = "org.mate.caja.preferences";
	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	g_autoptr(GSettingsSchema) schema = source ? g_settings_schema_source_lookup(source, schema_name, TRUE) : NULL;
	g_autoptr(GSettings) prefs = schema ? g_settings_new_full(schema, NULL, NULL) : NULL;
	*policy = prefs && g_settings_schema_has_key(schema, "show-image-thumbnails")
				  ? g_settings_get_string(prefs, "show-image-thumbnails")
				  : g_strdup("local-only");
	*max_bytes = G_MAXUINT64;
	if (prefs && g_settings_schema_has_key(schema, "thumbnail-limit"))
	{
		guint64 limit = g_settings_get_uint64(prefs, "thumbnail-limit");
		/* Nautilus measures its limit in MiB, Caja and Nemo in bytes. */
		guint64 unit = !strcmp(schema_name, "org.gnome.nautilus.preferences") ? 1048576 : 1;
		if (limit <= G_MAXUINT64 / unit)
			*max_bytes = limit * unit;
	}
}

static GSettings *thumbnailer_settings(void)
{
	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	g_autoptr(GSettingsSchema) schema =
		source ? g_settings_schema_source_lookup(source, "org.cinnamon.desktop.thumbnailers", TRUE) : NULL;
	return schema ? g_settings_new_full(schema, NULL, NULL) : NULL;
}

/* Compare the effective settings before submitting files again. */
static void print_preview_settings(void)
{
	g_autofree gchar *policy = NULL;
	guint64 max_bytes;
	preview_policy(&policy, &max_bytes);
	g_autoptr(GSettings) prefs = thumbnailer_settings();
	g_autoptr(GVariant) disabled = prefs ? g_settings_get_value(prefs, "disable") : NULL;
	g_autofree gchar *types = disabled ? g_variant_print(disabled, FALSE) : g_strdup("");
	g_autofree gchar *digest = g_compute_checksum_for_string(G_CHECKSUM_SHA256, types, -1);
	printf("%s %" G_GUINT64_FORMAT " %d %s\n",
		   policy,
		   max_bytes,
		   prefs ? g_settings_get_boolean(prefs, "disable-all") : FALSE,
		   digest);
}

static gboolean previews_allowed(GFile *file, GFileInfo *info, gboolean bounded_read, gboolean mounted_video)
{
	g_autofree gchar *policy = NULL;
	guint64 max_bytes;
	preview_policy(&policy, &max_bytes);
	goffset file_size = g_file_info_get_size(info);
	if (!strcmp(policy, "never") || (!bounded_read && file_size > 0 && (guint64)file_size > max_bytes))
		return FALSE;
	/* A lister can sample a video through a mounted filesystem path even
	   when the desktop only generates previews for local files. */
	gboolean allow_remote = !strcmp(policy, "always") || mounted_video;
	g_autoptr(GFileInfo) fs =
		g_file_query_filesystem_info(file, "filesystem::remote,filesystem::use-preview", NULL, NULL);
	if (!fs)
		return FALSE;
	if (g_file_info_has_attribute(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW))
	{
		guint32 preview = g_file_info_get_attribute_uint32(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW);
		if (preview == G_FILESYSTEM_PREVIEW_TYPE_NEVER ||
			(preview == G_FILESYSTEM_PREVIEW_TYPE_IF_ALWAYS && !allow_remote))
			return FALSE;
	}
	return allow_remote || !g_file_info_get_attribute_boolean(fs, G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE);
}

static gboolean thumbnailer_allowed(const char *type)
{
	g_autoptr(GSettings) prefs = thumbnailer_settings();
	if (!prefs)
		return TRUE;
	g_auto(GStrv) disabled = g_settings_get_strv(prefs, "disable");
	return !g_settings_get_boolean(prefs, "disable-all") && !g_strv_contains((const gchar *const *)disabled, type);
}

/* Render a short prefix as plain text, including non-Latin scripts. Only
   the queue's private transfer file contains this DOpus-specific preview. */
static gboolean write_text_preview(GFile *file, const char *output, int size)
{
	g_autoptr(GFileInputStream) stream = g_file_read(file, NULL, NULL);
	char bytes[512];
	gsize length;
	if (!stream || !g_input_stream_read_all(G_INPUT_STREAM(stream), bytes, sizeof(bytes), &length, NULL, NULL) ||
		!length || memchr(bytes, 0, length))
		return FALSE;
	g_autofree char *text = g_utf8_make_valid(bytes, length);
	char *start = text;
	if (g_str_has_prefix(start, "\xef\xbb\xbf"))
		start += 3;
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
	cairo_t *cr = cairo_create(surface);
	cairo_scale(cr, size / 48.0, size / 48.0);
	cairo_rectangle(cr, 2.5, 0.5, 43, 47);
	cairo_set_source_rgb(cr, 1, 1, 0.98);
	cairo_fill_preserve(cr);
	cairo_set_source_rgb(cr, 0.37, 0.39, 0.42);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_rectangle(cr, 5, 3, 38, 42);
	cairo_clip(cr);
	cairo_move_to(cr, 5, 3);
	g_autoptr(PangoLayout) layout = pango_cairo_create_layout(cr);
	g_autoptr(PangoFontDescription) font = pango_font_description_from_string("Monospace");
	pango_font_description_set_absolute_size(font, 9 * PANGO_SCALE);
	pango_layout_set_font_description(layout, font);
	pango_layout_set_width(layout, 38 * PANGO_SCALE);
	pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_text(layout, start, -1);
	cairo_set_source_rgb(cr, 0.10, 0.12, 0.15);
	pango_cairo_show_layout(cr, layout);
	gboolean ok =
		cairo_status(cr) == CAIRO_STATUS_SUCCESS && cairo_surface_write_to_png(surface, output) == CAIRO_STATUS_SUCCESS;
	cairo_destroy(cr);
	cairo_surface_destroy(surface);
	return ok;
}

static GdkPixbuf *cached_preview(GFileInfo *info, int size)
{
	/* Some file managers publish only a large thumbnail. A stale or broken
	 * copy in one size must not hide a valid thumbnail in another size. */
	static const struct
	{
		const char *path, *valid;
	} attrs[] = {{"thumbnail::path-normal", "thumbnail::is-valid-normal"},
				 {"thumbnail::path-large", "thumbnail::is-valid-large"},
				 {"thumbnail::path-xlarge", "thumbnail::is-valid-xlarge"},
				 {"thumbnail::path-xxlarge", "thumbnail::is-valid-xxlarge"},
				 {G_FILE_ATTRIBUTE_THUMBNAIL_PATH, G_FILE_ATTRIBUTE_THUMBNAIL_IS_VALID}};
	for (gsize i = 0; i < G_N_ELEMENTS(attrs); ++i)
	{
		if (!g_file_info_get_attribute_boolean(info, attrs[i].valid))
			continue;
		const char *path = g_file_info_get_attribute_byte_string(info, attrs[i].path);
		GdkPixbuf *pixbuf = path ? gdk_pixbuf_new_from_file_at_scale(path, size, size, TRUE, NULL) : NULL;
		if (pixbuf)
			return pixbuf;
	}
	return NULL;
}

/* Pick a frame once, when populating the normal (128px) freedesktop cache.
   The queue's temporary path remains private until conversion is complete. */
static GdkPixbuf *sample_movie(GFile *file, char *output)
{
	g_autofree char *path = g_file_get_path(file);
	char percent[4];
	g_snprintf(percent, sizeof(percent), "%d", g_random_int_range(10, 91));
	char *argv[] = {"ffmpegthumbnailer", "-i", path, "-o", output, "-c", "png", "-s", "128", "-t", percent, NULL};
	int status;
	if (!path || !g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, NULL) ||
		!g_spawn_check_wait_status(status, NULL))
		return NULL;
	return gdk_pixbuf_new_from_file(output, NULL);
}

static GdkPixbuf *generate_preview(GFile *file, GFileInfo *info, int size, char *movie_output)
{
	g_autofree gchar *uri = g_file_get_uri(file);
	const char *type = g_file_info_get_content_type(info);
	guint64 mtime = g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED);
	if (!type)
		return NULL;
	GnomeDesktopThumbnailFactory *factory = gnome_desktop_thumbnail_factory_new(GNOME_DESKTOP_THUMBNAIL_SIZE_NORMAL);
	g_autoptr(GdkPixbuf) preview = NULL;
	/* Video sampling is built in to this helper. The desktop's MIME list
	   and failed-thumbnail cache only apply to its own thumbnailers. */
	if (movie_output)
		preview = sample_movie(file, movie_output);
	if (!preview && gnome_desktop_thumbnail_factory_can_thumbnail(factory, uri, type, mtime))
		preview = gnome_desktop_thumbnail_factory_generate_thumbnail(factory, uri, type);
	if (preview)
		gnome_desktop_thumbnail_factory_save_thumbnail(factory, preview, uri, mtime);
	g_object_unref(factory);
	if (!preview)
		return NULL;
	int width = gdk_pixbuf_get_width(preview), height = gdk_pixbuf_get_height(preview);
	int edge = MAX(width, height);
	return gdk_pixbuf_scale_simple(preview,
								   MAX(1, (width * size + edge / 2) / edge),
								   MAX(1, (height * size + edge / 2) / edge),
								   GDK_INTERP_BILINEAR);
}

/* The queue owns the output and publishes it after a successful exit. */
int main(int argc, char **argv)
{
	guint64 size;
	if (argc == 2 && !strcmp(argv[1], "--settings"))
	{
		print_preview_settings();
		return 0;
	}
	gboolean lister = argc == 5 && !strcmp(argv[1], "--lister-thumbnail");
	if (argc != 5 || (!lister && strcmp(argv[1], "--thumbnail")) ||
		!g_ascii_string_to_unsigned(argv[2], 10, 1, 256, &size, NULL) || !g_path_is_absolute(argv[3]) ||
		!g_path_is_absolute(argv[4]))
		return 1;
	g_autoptr(GFile) file = g_file_new_for_path(argv[4]);
	g_autoptr(GFileInfo) info = g_file_query_info(
		file,
		"standard::type,standard::size,standard::content-type,access::can-read,time::modified,thumbnail::*",
		G_FILE_QUERY_INFO_NONE,
		NULL,
		NULL);
	if (!info || g_file_info_get_file_type(info) != G_FILE_TYPE_REGULAR ||
		!g_file_info_get_attribute_boolean(info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ))
		return 1;
	const char *type = g_file_info_get_content_type(info);
	gboolean text = lister && type && g_content_type_is_a(type, "text/plain") && !g_str_has_prefix(type, "image/") &&
					!g_content_type_is_a(type, "application/x-desktop");
	/* A movie frame is sampled by seeking and text needs only a prefix.
	   The file manager's image size limit would exclude ordinary movies. */
	gboolean video = lister && type && g_str_has_prefix(type, "video/");
	if (!previews_allowed(file, info, text || video, video))
		return 1;
	g_autoptr(GdkPixbuf) preview = cached_preview(info, (int)size);
	if (!preview)
	{
		if ((video || text) && !thumbnailer_allowed(type))
			return 1;
		if (text)
			return write_text_preview(file, argv[3], (int)size) ? 0 : 1;
		preview = generate_preview(file, info, (int)size, video ? argv[3] : NULL);
	}
	if (!preview)
		return 1;

	return gdk_pixbuf_save(preview, argv[3], "png", NULL, NULL) ? 0 : 1;
}
