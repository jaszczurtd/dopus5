/* Render through the installed helper and inspect the pixels it hands to DOpus. */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gstdio.h>
#include <string.h>

static GdkPixbuf *render(char **args, const char *path, gboolean expected)
{
	int status;
	args[4] = (char *)path;
	g_unlink(args[3]);
	if (!g_spawn_sync(NULL, args, NULL, 0, NULL, NULL, NULL, NULL, &status, NULL) ||
		g_spawn_check_wait_status(status, NULL) != expected)
		g_error("unexpected helper result for %s", path);
	if (!expected)
		return NULL;
	GdkPixbuf *image = gdk_pixbuf_new_from_file(args[3], NULL);
	if (!image)
		g_error("missing output for %s", path);
	return image;
}

static const guchar *pixel(GdkPixbuf *image, int x, int y)
{
	return gdk_pixbuf_read_pixels(image) + y * gdk_pixbuf_get_rowstride(image) + x * gdk_pixbuf_get_n_channels(image);
}

int main(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	g_autofree char *output = g_build_filename(argv[2], "preview.png", NULL);
	g_autofree char *photo = g_build_filename(argv[2], "photo.png", NULL);
	g_autofree char *movie = g_build_filename(argv[2], "movie.mpg", NULL);
	g_autofree char *note = g_build_filename(argv[2], "note.txt", NULL);
	char *args[] = {argv[1], "--lister-thumbnail", "48", output, NULL, NULL};

	g_autoptr(GdkPixbuf) source = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 80, 40);
	gdk_pixbuf_fill(source, 0x2060b0ff);
	g_assert_true(gdk_pixbuf_save(source, photo, "png", NULL, NULL));
	g_autoptr(GdkPixbuf) image = render(args, photo, TRUE);
	g_assert_cmpint(gdk_pixbuf_get_width(image), ==, 48);
	g_assert_cmpint(gdk_pixbuf_get_height(image), ==, 24);
	g_assert_cmpmem(pixel(image, 24, 12), 3, "\x20\x60\xb0", 3);

	/* Two red MPEG-1 frames (64x32, libavcodec's mpeg1video encoder). */
	gsize length;
	g_autofree guchar *mpeg = g_base64_decode(
		"AAABswQAIBP//+AYAAABuAAIAEAAAAEAAA//+AAAAQET8hSlL5m/cLlKUiLlKUiLlKUiIAAAAQIT"
		"8hSlL5m/cLlKUiLlKUiLlKUiIAAAAQAAV//4gAAAAQESdHAAAAECEnRw",
		&length);
	g_assert_true(g_file_set_contents(movie, (const char *)mpeg, length, NULL));
	g_autoptr(GdkPixbuf) frame = render(args, movie, TRUE);
	const guchar *centre = pixel(frame, gdk_pixbuf_get_width(frame) / 2, gdk_pixbuf_get_height(frame) / 2);
	g_assert_cmpint(centre[0], >, 200);
	g_assert_cmpint(centre[1], <, 40);
	g_assert_cmpint(centre[2], <, 40);

	g_assert_true(g_file_set_contents(note, "MMMMMM", -1, NULL));
	g_autoptr(GdkPixbuf) first = render(args, note, TRUE);
	g_assert_true(g_file_set_contents(note, "iiiiii", -1, NULL));
	g_autoptr(GdkPixbuf) second = render(args, note, TRUE);
	g_assert_cmpint(gdk_pixbuf_get_width(first), ==, 48);
	g_assert_cmpint(gdk_pixbuf_get_height(first), ==, 48);
	g_assert_cmpint(gdk_pixbuf_get_width(second), ==, 48);
	g_assert_cmpint(gdk_pixbuf_get_height(second), ==, 48);
	int ink = 0, different = 0;
	for (int y = 4; y < 44; ++y)
		for (int x = 5; x < 42; ++x)
		{
			ink += pixel(first, x, y)[0] < 128;
			different += memcmp(pixel(first, x, y), pixel(second, x, y), 3) != 0;
		}
	g_assert_cmpint(ink, >, 10);
	g_assert_cmpint(different, >, 10);
	g_assert_true(g_file_set_contents(note, "binary\0data", 11, NULL));
	render(args, note, FALSE);
	g_print("result: PASS\n");
	return 0;
}
