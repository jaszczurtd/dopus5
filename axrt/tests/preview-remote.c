/* Simulate a mounted share in the preview helper without a network mount. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <gio/gio.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

/* Hold a low-priority scan inside a subdirectory until deselection. */
int fstatat(int dir, const char *path, struct stat *st, int flags)
{
	int (*next)(int, const char *, struct stat *, int) = dlsym(RTLD_NEXT, "fstatat");
	if (!strcmp(path, "stalled") && getpriority(PRIO_PROCESS, 0) >= 10)
		sleep(12);
	/* Let the GUI observe several size updates with fixed entry counts. */
	if (!strncmp(path, "progress-", 9))
		usleep(350000);
	return next(dir, path, st, flags);
}

GFileInfo *g_file_query_filesystem_info(GFile *file, const char *attributes, GCancellable *cancel, GError **error)
{
	(void)attributes;
	(void)cancel;
	(void)error;
	g_autofree char *name = g_file_get_basename(file);
	GFileInfo *info = g_file_info_new();
	GFilesystemPreviewType policy =
		g_str_has_prefix(name, "never") ? G_FILESYSTEM_PREVIEW_TYPE_NEVER : G_FILESYSTEM_PREVIEW_TYPE_IF_ALWAYS;
	g_file_info_set_attribute_boolean(info, G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE, TRUE);
	g_file_info_set_attribute_uint32(info, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW, policy);
	return info;
}
