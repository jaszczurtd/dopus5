/* Simulate a mounted share in the preview helper without a network mount. */
#include <gio/gio.h>

GFileInfo *g_file_query_filesystem_info(GFile *file, const char *attributes, GCancellable *cancel, GError **error)
{
	(void)attributes;
	(void)cancel;
	(void)error;
	g_autofree char *name = g_file_get_basename(file);
	GFileInfo *info = g_file_info_new();
	GFilesystemPreviewType policy =
		g_str_equal(name, "never.txt") ? G_FILESYSTEM_PREVIEW_TYPE_NEVER : G_FILESYSTEM_PREVIEW_TYPE_IF_ALWAYS;
	g_file_info_set_attribute_boolean(info, G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE, TRUE);
	g_file_info_set_attribute_uint32(info, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW, policy);
	return info;
}
