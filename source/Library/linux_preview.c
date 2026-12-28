/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1.
 * This process handles one file or folder. It has no connection to the UI
 * and never opens a sound device. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/ioprio.h>
#include <linux/openat2.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "linux_dialog_ilbm.h"
#include "linux_preview_icon.h"
#include "linux_preview_policy.h"
#include "linux_preview_wire.h"
#include "../Include/dopus/linux_permissions.h"

static PreviewWire *map_channel(void)
{
	struct stat st;
	if (fstat(STDIN_FILENO, &st) || !S_ISREG(st.st_mode) || st.st_size < (off_t)sizeof(PreviewWire) ||
		st.st_size > (off_t)(sizeof(PreviewWire) + 12 * PREVIEW_MAX_EDGE * PREVIEW_MAX_EDGE))
		return NULL;
	PreviewWire *w = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, STDIN_FILENO, 0);
	if (w == MAP_FAILED || w->width <= 0 || w->height <= 0 || w->width > PREVIEW_MAX_EDGE ||
		w->height > PREVIEW_MAX_EDGE || w->writer > 2 || sizeof(*w) + 3 * preview_stride(w) != (size_t)st.st_size)
		return NULL;
	return w;
}

/* Selecting a file requests its preview, including on mounted shares.
   Keep the desktop and filesystem opt-outs for previews. */
static int allowed(const char *path)
{
	g_autofree char *policy = NULL;
	guint64 limit;
	preview_policy(&policy, &limit);
	if (!strcmp(policy, "never"))
		return 0;
	if (!path)
		return 1;
	g_autoptr(GFile) file = g_file_new_for_path(path);
	g_autoptr(GFileInfo) fs = g_file_query_filesystem_info(file, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW, NULL, NULL);
	return !fs || !g_file_info_has_attribute(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW) ||
		   g_file_info_get_attribute_uint32(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW) !=
			   G_FILESYSTEM_PREVIEW_TYPE_NEVER;
}

static void identify(PreviewFrame *frame, const char *path, const guint8 *head, size_t count)
{
	g_autofree char *type = g_content_type_guess(path, head, count, NULL);
	/* shared-mime-info need not include uncompressed YUV4MPEG streams. */
	if (count >= 10 && !memcmp(head, "YUV4MPEG2 ", 10))
		strcpy(frame->mime, "video/x-yuv4mpeg");
	else
		g_strlcpy(frame->mime, type, sizeof(frame->mime));
	frame->video = g_str_has_prefix(frame->mime, "video/");
}

static GdkPixbuf *load_picture(int fd, off_t size, int ilbm)
{
	if (size <= 0 || size > 128 * 1024 * 1024)
		return NULL;
	g_autoptr(GMappedFile) mapping = g_mapped_file_new_from_fd(fd, FALSE, NULL);
	if (!mapping)
		return NULL;
	const guint8 *data = (const guint8 *)g_mapped_file_get_contents(mapping);
	gsize length = g_mapped_file_get_length(mapping);
	if (ilbm)
		return dialog_ilbm_decode(data, length);
	g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_data(data, length, NULL);
	g_autoptr(GdkPixbuf) image = gdk_pixbuf_new_from_stream(stream, NULL, NULL);
	return image ? gdk_pixbuf_apply_embedded_orientation(image) : NULL;
}

static void store_picture(PreviewWire *wire, const PreviewFrame *frame, GdkPixbuf *small)
{
	guint8 *dest = preview_slot(wire, wire->writer);
	int channels = gdk_pixbuf_get_n_channels(small);
	for (int y = 0; y < frame->height; ++y)
	{
		const guint8 *p = gdk_pixbuf_read_pixels(small) + y * gdk_pixbuf_get_rowstride(small);
		for (int x = 0; x < frame->width; ++x, p += channels, dest += 4)
		{
			int alpha = channels == 4 ? p[3] : 255;
			dest[0] = frame->icon ? alpha : 255;
			for (int c = 0; c < 3; ++c)
				dest[c + 1] = frame->icon ? p[c] : (p[c] * alpha + 255 * (255 - alpha)) / 255;
		}
	}
}

static int picture(PreviewWire *wire, PreviewFrame *frame, GdkPixbuf *source)
{
	g_autoptr(GdkPixbuf) image = source;
	if (!source)
		return 0;
	int width = gdk_pixbuf_get_width(source), height = gdk_pixbuf_get_height(source);
	double scale = MIN((double)wire->width / width, (double)wire->height / height);
	if (frame->icon)
		scale = MIN(scale, 2.0);
	else
	{
		frame->source_width = width;
		frame->source_height = height;
	}
	frame->width = MAX(1, (int)(width * scale));
	frame->height = MAX(1, (int)(height * scale));
	g_autoptr(GdkPixbuf) small = gdk_pixbuf_scale_simple(image, frame->width, frame->height, GDK_INTERP_BILINEAR);
	if (!small)
		return 0;
	store_picture(wire, frame, small);
	return 1;
}

static void text_sample(PreviewFrame *frame, const guint8 *bytes, size_t count)
{
	if (memchr(bytes, 0, count))
		return;
	g_autofree char *sample = g_utf8_make_valid((const char *)bytes, count);
	/* Never split a UTF-8 character at the fixed wire limit. */
	const char *end;
	size_t len = MIN(sizeof(frame->text) - 1, strlen(sample));
	g_utf8_validate(sample, len, &end);
	memcpy(frame->text, sample, end - sample);
}

static int identify_image(PreviewFrame *frame, const char *path, const guint8 *head, size_t n)
{
	identify(frame, path, head, n);
	int ilbm = n >= 12 && !memcmp(head, "FORM", 4) && !memcmp(head + 8, "ILBM", 4);
	if (ilbm)
	{
		strcpy(frame->mime, "image/ilbm");
		frame->video = 0;
	}
	return ilbm;
}

static int wine_available(void)
{
	g_autofree char *wine = g_find_program_in_path("wine");
	return wine != NULL;
}

static int application_icon(PreviewWire *w, PreviewFrame *frame, int fd)
{
	GdkPixbuf *icon = preview_windows_icon(fd);
	frame->icon = icon != NULL;
	return !icon || picture(w, frame, icon);
}

static int preview_file(PreviewWire *w, PreviewFrame *frame, const char *path, int fd, off_t size)
{
	guint8 head[8192];
	ssize_t n = pread(fd, head, sizeof(head), 0);
	if (n < 0)
		return 0;
	int ilbm = identify_image(frame, path, head, n);
	int image = g_str_has_prefix(frame->mime, "image/");
	if (w->initial && (frame->video || image))
		preview_publish(w, frame);
	if (frame->video)
		return preview_media(w, frame, fd);
	if (image)
		return picture(w, frame, load_picture(fd, size, ilbm));
	if (g_content_type_is_a(frame->mime, "text/plain") && strcmp(frame->mime, "application/x-desktop"))
		text_sample(frame, head, n);
	else if (n >= 2 && head[0] == 'M' && head[1] == 'Z' && wine_available())
		return application_icon(w, frame, fd);
	return 1;
}

/* Keep one stream per level, independent of the number of files. A nested
   mount or a symlink must not take an automatic preview outside the tree. */
static void descend(GPtrArray *dirs, int parent, const char *name, PreviewFrame *frame)
{
	struct open_how how = {.flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC,
						   .resolve = RESOLVE_NO_XDEV | RESOLVE_NO_SYMLINKS};
	int fd = syscall(SYS_openat2, parent, name, &how, sizeof(how));
	if (fd < 0)
	{
		if (errno != EXDEV)
			frame->partial = 1;
		return;
	}
	DIR *dir = fdopendir(fd);
	if (dir)
		g_ptr_array_add(dirs, dir);
	else
	{
		close(fd);
		frame->partial = 1;
	}
}

static void add_entry(GPtrArray *dirs, int parent, const struct dirent *entry, PreviewFrame *frame)
{
	const char *name = entry->d_name;
	int type = entry->d_type;
	struct stat st;
	if (!strcmp(name, ".") || !strcmp(name, ".."))
		return;
	/* Most filesystems give us the counts without a stat per entry.
	   Fetch sizes only after publishing those counts. */
	if (type == DT_UNKNOWN || (frame->counted && type == DT_REG))
	{
		if (fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW))
		{
			frame->partial = 1;
			return;
		}
		type = IFTODT(st.st_mode);
	}
	if (!frame->counted)
	{
		frame->folders += type == DT_DIR;
		frame->files += type == DT_REG;
	}
	else if (type == DT_DIR)
		descend(dirs, parent, name, frame);
	else if (type == DT_REG)
	{
		if (G_MAXUINT64 - frame->bytes < (guint64)st.st_size)
			frame->partial = 1;
		else
			frame->bytes += st.st_size;
	}
}

static int preview_folder(PreviewWire *w, PreviewFrame *frame, const char *path)
{
	setpriority(PRIO_PROCESS, 0, 15);
	syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_PRIO_VALUE(IOPRIO_CLASS_IDLE, 0));
	if (!allowed(path))
		return 0;
	DIR *root = opendir(path);
	if (!root)
		return 0;
	struct stat st;
	if (!fstat(dirfd(root), &st))
		linux_permissions(frame->access, st.st_mode);
	g_autoptr(GPtrArray) dirs = g_ptr_array_new();
	g_ptr_array_add(dirs, root);
	gint64 update = g_get_monotonic_time() + 250000;
	while (dirs->len)
	{
		DIR *dir = g_ptr_array_index(dirs, dirs->len - 1);
		errno = 0;
		struct dirent *entry = readdir(dir);
		if (entry)
			add_entry(dirs, dirfd(dir), entry, frame);
		else
		{
			if (errno)
				frame->partial = 1;
			if (!frame->counted && (frame->files || frame->folders))
			{
				frame->counted = 1;
				preview_publish(w, frame);
				rewinddir(root);
			}
			else
			{
				closedir(dir);
				g_ptr_array_remove_index_fast(dirs, dirs->len - 1);
			}
		}
		gint64 now = g_get_monotonic_time();
		if (now >= update)
		{
			/* Time out a stalled read, not a large tree making progress. */
			alarm(15);
			preview_publish(w, frame);
			update = now + 250000;
		}
	}
	frame->counted = 1;
	return 1;
}

/* A file handed over (wire->file) has the contents of an entry of an archive:
   path is its name there, and the lister knows its permissions. It is opened
   again, as the descriptor shares its position with the other decoders. */
static int inspect(PreviewWire *w, PreviewFrame *frame, const char *path)
{
	const char *contents = w->file ? PREVIEW_FILE_PATH : path;
	struct stat st;
	identify(frame, path, NULL, 0);
	if (stat(contents, &st) || !S_ISREG(st.st_mode))
	{
		frame->not_file = 1;
		return 0;
	}
	if (!w->file)
		linux_permissions(frame->access, st.st_mode);
	// The handler checked the archive. Its entry name has no filesystem.
	if (!allowed(w->file ? NULL : path))
		return 0;
	int fd = open(contents, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
	if (fd < 0)
		return 0;
	int result = 0;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode))
		frame->not_file = 1;
	else
	{
		if (!w->file)
			linux_permissions(frame->access, st.st_mode);
		result =
			w->mode == PREVIEW_ROW_ICON ? application_icon(w, frame, fd) : preview_file(w, frame, path, fd, st.st_size);
	}
	close(fd);
	return result;
}

int main(int argc, char **argv)
{
	/* A blocked or broken decoder must not hold one of the pool slots. */
	prctl(PR_SET_PDEATHSIG, SIGKILL);
	if (getppid() == 1 || argc != 2)
		return 1;
	struct rlimit memory = {1536ULL << 20, 1536ULL << 20};
	setrlimit(RLIMIT_AS, &memory);
	setpriority(PRIO_PROCESS, 0, 10);
	sigset_t mask;
	sigemptyset(&mask);
	sigaddset(&mask, SIGALRM);
	signal(SIGALRM, SIG_DFL);
	sigprocmask(SIG_UNBLOCK, &mask, NULL);
	alarm(15);
	PreviewWire *wire = map_channel();
	if (!wire || (!wire->file && argv[1][0] != '/'))
		return 1;
	PreviewFrame frame = {0};
	if (wire->mode == PREVIEW_POLICY)
		frame.blocked = !allowed(argv[1]);
	else if (wire->mode == PREVIEW_ROW_ICON && !wine_available())
		frame.blocked = 1;
	else
		frame.blocked = !(wire->folder ? preview_folder(wire, &frame, argv[1]) : inspect(wire, &frame, argv[1]));
	frame.complete = 1;
	if (frame.blocked)
		frame.width = frame.height = frame.playing = 0;
	preview_publish(wire, &frame);
	return 0;
}
