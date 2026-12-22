/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1.
 * This process handles one regular file. It has no connection to the UI
 * and never opens a sound device. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_dialog_ilbm.h"
#include "linux_preview_policy.h"
#include "linux_preview_wire.h"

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

static void permissions(char *access, mode_t mode)
{
	for (int i = 0; i < 9; ++i)
		access[i] = mode & (0400 >> i) ? "rwx"[i % 3] : '-';
	if (mode & S_ISUID)
		access[2] = mode & S_IXUSR ? 's' : 'S';
	if (mode & S_ISGID)
		access[5] = mode & S_IXGRP ? 's' : 'S';
	if (mode & S_ISVTX)
		access[8] = mode & S_IXOTH ? 't' : 'T';
}

/* The mounted-video exception in the thumbnailer is for sampling a still.
   Playing a stream from a share requires an explicit request. */
static int allowed(const char *path, PreviewFrame *frame, int explicit_start)
{
	g_autofree char *policy = NULL;
	guint64 limit;
	preview_policy(&policy, &limit);
	if (!strcmp(policy, "never"))
		return 0;
	g_autoptr(GFile) file = g_file_new_for_path(path);
	g_autoptr(GFileInfo) fs =
		g_file_query_filesystem_info(file, "filesystem::remote,filesystem::use-preview", NULL, NULL);
	if (!fs)
		return 0;
	guint32 preview = G_FILESYSTEM_PREVIEW_TYPE_IF_LOCAL;
	if (g_file_info_has_attribute(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW))
		preview = g_file_info_get_attribute_uint32(fs, G_FILE_ATTRIBUTE_FILESYSTEM_USE_PREVIEW);
	if (preview == G_FILESYSTEM_PREVIEW_TYPE_NEVER)
		return 0;
	frame->manual = !explicit_start && (preview == G_FILESYSTEM_PREVIEW_TYPE_IF_ALWAYS ||
										g_file_info_get_attribute_boolean(fs, G_FILE_ATTRIBUTE_FILESYSTEM_REMOTE));
	return !frame->manual;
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

static int picture(PreviewWire *wire, PreviewFrame *frame, GdkPixbuf *source)
{
	g_autoptr(GdkPixbuf) image = source;
	if (!source)
		return 0;
	frame->source_width = gdk_pixbuf_get_width(source);
	frame->source_height = gdk_pixbuf_get_height(source);
	double scale = MIN((double)wire->width / frame->source_width, (double)wire->height / frame->source_height);
	frame->width = MAX(1, (int)(frame->source_width * scale));
	frame->height = MAX(1, (int)(frame->source_height * scale));
	g_autoptr(GdkPixbuf) small = gdk_pixbuf_scale_simple(image, frame->width, frame->height, GDK_INTERP_BILINEAR);
	if (!small)
		return 0;
	guint8 *dest = preview_slot(wire, wire->writer);
	int channels = gdk_pixbuf_get_n_channels(small);
	for (int y = 0; y < frame->height; ++y)
	{
		const guint8 *p = gdk_pixbuf_read_pixels(small) + y * gdk_pixbuf_get_rowstride(small);
		for (int x = 0; x < frame->width; ++x, p += channels, dest += 4)
		{
			dest[0] = 255;
			int alpha = channels == 4 ? p[3] : 255;
			for (int c = 0; c < 3; ++c)
				dest[c + 1] = (p[c] * alpha + 255 * (255 - alpha)) / 255;
		}
	}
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
	return 1;
}

static int inspect(PreviewWire *w, PreviewFrame *frame, const char *path)
{
	struct stat st;
	identify(frame, path, NULL, 0);
	if (stat(path, &st))
		return 0;
	permissions(frame->access, st.st_mode);
	if (S_ISDIR(st.st_mode))
	{
		strcpy(frame->mime, "inode/directory");
		frame->video = 0;
		return 1;
	}
	if (!S_ISREG(st.st_mode) || !allowed(path, frame, w->explicit_start))
		return frame->manual;
	int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
	if (fd < 0)
		return 0;
	int result = 0;
	if (!fstat(fd, &st) && S_ISREG(st.st_mode))
	{
		permissions(frame->access, st.st_mode);
		result = preview_file(w, frame, path, fd, st.st_size);
	}
	close(fd);
	return result;
}

int main(int argc, char **argv)
{
	/* A blocked or broken decoder must not hold one of the pool slots. */
	prctl(PR_SET_PDEATHSIG, SIGKILL);
	if (getppid() == 1 || argc != 2 || argv[1][0] != '/')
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
	if (!wire)
		return 1;
	PreviewFrame frame = {0};
	frame.blocked = !inspect(wire, &frame, argv[1]);
	frame.complete = 1;
	if (frame.blocked)
		frame.width = frame.height = frame.playing = 0;
	preview_publish(wire, &frame);
	return 0;
}
