/* Directory Opus 5, AROS Public License version 1.1.
 * Thumbnails for files on the Linux desktop. Use the same freedesktop cache
 * and thumbnail factory as Nemo, including the system's PDF thumbnailer. */
#include <gio/gio.h>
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

/* The thumbnail factory also observes these preferences for its generators.
   Compare the effective settings before submitting desktop files again. */
static void print_preview_settings(void)
{
	g_autofree gchar *policy = NULL;
	guint64 max_bytes;
	preview_policy(&policy, &max_bytes);
	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	g_autoptr(GSettingsSchema) schema =
		source ? g_settings_schema_source_lookup(source, "org.cinnamon.desktop.thumbnailers", TRUE) : NULL;
	g_autoptr(GSettings) prefs = schema ? g_settings_new_full(schema, NULL, NULL) : NULL;
	g_autoptr(GVariant) disabled = prefs ? g_settings_get_value(prefs, "disable") : NULL;
	g_autofree gchar *types = disabled ? g_variant_print(disabled, FALSE) : g_strdup("");
	g_autofree gchar *digest = g_compute_checksum_for_string(G_CHECKSUM_SHA256, types, -1);
	printf("%s %" G_GUINT64_FORMAT " %d %s\n",
		   policy,
		   max_bytes,
		   prefs ? g_settings_get_boolean(prefs, "disable-all") : FALSE,
		   digest);
}

static gboolean previews_allowed(GFile *file, goffset file_size)
{
	g_autofree gchar *policy = NULL;
	guint64 max_bytes;
	preview_policy(&policy, &max_bytes);
	if (!strcmp(policy, "never") || (file_size > 0 && (guint64)file_size > max_bytes))
		return FALSE;
	g_autoptr(GFileInfo) fs =
		g_file_query_filesystem_info(file, "filesystem::remote,filesystem::use-preview", NULL, NULL);
	if (!fs)
		return FALSE;
	if (g_file_info_has_attribute(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW))
	{
		guint32 preview = g_file_info_get_attribute_uint32(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW);
		if (preview == G_FILESYSTEM_PREVIEW_TYPE_NEVER ||
			(preview == G_FILESYSTEM_PREVIEW_TYPE_IF_ALWAYS && g_strcmp0(policy, "always") != 0))
			return FALSE;
	}
	return g_strcmp0(policy, "always") == 0 ||
		   !g_file_info_get_attribute_boolean(fs, G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE);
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

static GdkPixbuf *generate_preview(GFile *file, GFileInfo *info, int size)
{
	g_autofree gchar *uri = g_file_get_uri(file);
	const char *type = g_file_info_get_content_type(info);
	guint64 mtime = g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED);
	if (!type)
		return NULL;
	GnomeDesktopThumbnailFactory *factory = gnome_desktop_thumbnail_factory_new(GNOME_DESKTOP_THUMBNAIL_SIZE_NORMAL);
	g_autoptr(GdkPixbuf) preview = NULL;
	if (gnome_desktop_thumbnail_factory_can_thumbnail(factory, uri, type, mtime))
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

/* --thumbnail <size> <temporary PNG> <file>. The queue owns this output
 * and publishes it only after the helper finishes successfully. */
int main(int argc, char **argv)
{
	guint64 size;
	if (argc == 2 && !strcmp(argv[1], "--settings"))
	{
		print_preview_settings();
		return 0;
	}
	if (argc != 5 || strcmp(argv[1], "--thumbnail") || !g_ascii_string_to_unsigned(argv[2], 10, 1, 256, &size, NULL) ||
		!g_path_is_absolute(argv[3]) || !g_path_is_absolute(argv[4]))
		return 1;
	g_autoptr(GFile) file = g_file_new_for_path(argv[4]);
	g_autoptr(GFileInfo) info = g_file_query_info(
		file,
		"standard::type,standard::size,standard::content-type,access::can-read,time::modified,thumbnail::*",
		G_FILE_QUERY_INFO_NONE,
		NULL,
		NULL);
	if (!info || g_file_info_get_file_type(info) != G_FILE_TYPE_REGULAR ||
		!g_file_info_get_attribute_boolean(info, G_FILE_ATTRIBUTE_ACCESS_CAN_READ) ||
		!previews_allowed(file, g_file_info_get_size(info)))
		return 1;
	g_autoptr(GdkPixbuf) preview = cached_preview(info, (int)size);
	if (!preview)
		preview = generate_preview(file, info, (int)size);
	if (!preview)
		return 1;

	return gdk_pixbuf_save(preview, argv[3], "png", NULL, NULL) ? 0 : 1;
}
