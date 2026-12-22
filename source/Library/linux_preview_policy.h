/* Directory Opus 5, AxRT preview preferences. AROS Public License 1.1. */
#ifndef DOPUS_LINUX_PREVIEW_POLICY_H
#define DOPUS_LINUX_PREVIEW_POLICY_H

#include <gio/gio.h>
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

#endif
