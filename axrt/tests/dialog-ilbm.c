/* ILBM pixels of the GTK viewer and the picture for gui-images.sh. */
#include "linux_dialog_ilbm.h"
#include <string.h>

struct Header
{
	guint8 width, height, planes, mask, compression;
	guint32 mode;
};

static void chunk(GByteArray *file, const char *id, const guint8 *data, guint length)
{
	guint32 size = GUINT32_TO_BE(length);
	g_byte_array_append(file, (const guint8 *)id, 4);
	g_byte_array_append(file, (const guint8 *)&size, 4);
	g_byte_array_append(file, data, length);
	if (length & 1)
		g_byte_array_append(file, (const guint8 *)"", 1);
}

static GByteArray *bitmap(struct Header h, const guint8 *body, guint length)
{
	const guint8 header[20] = {0, h.width, 0, h.height, 0, 0, 0, 0, h.planes, h.mask, h.compression, 0, 0, 1};
	const guint8 colours[] = {0, 0, 0, 16, 34, 52, 200, 80, 120};
	guint32 mode = GUINT32_TO_BE(h.mode);
	GByteArray *file = g_byte_array_new();
	g_byte_array_append(file, (const guint8 *)"FORM\0\0\0\0ILBM", 12);
	chunk(file, "NAME", (const guint8 *)"X", 1);
	chunk(file, "BMHD", header, sizeof(header));
	if (h.planes <= 8)
		chunk(file, "CMAP", colours, sizeof(colours));
	chunk(file, "CAMG", (const guint8 *)&mode, sizeof(mode));
	chunk(file, "BODY", body, length);
	guint32 size = GUINT32_TO_BE(file->len - 8);
	memcpy(file->data + 4, &size, sizeof(size));
	return file;
}

static void scanline(struct Header h, const guint8 *body, guint length, const guint8 *rgba)
{
	g_autoptr(GByteArray) file = bitmap(h, body, length);
	g_autoptr(GdkPixbuf) image = dialog_ilbm_decode(file->data, file->len);
	if (!rgba)
	{
		g_assert_null(image);
		return;
	}
	g_assert_nonnull(image);
	g_assert_cmpint(gdk_pixbuf_get_width(image), ==, h.width);
	g_assert_cmpmem(gdk_pixbuf_get_pixels(image), h.width * 4, rgba, h.width * 4);
}

static void indexed(void)
{
	// Pens 0, 1 (transparent), 2, padded to a word.
	const guint8 plain[] = {0x40, 0, 0x20, 0};
	const guint8 result[] = {0, 0, 0, 255, 16, 34, 52, 0, 200, 80, 120, 255};
	scanline((struct Header){3, 1, 2, 2, 0, 0}, plain, sizeof(plain), result);
	// The same pens and alpha with a mask plane, a no-op and literals.
	const guint8 runs[] = {128, 1, 0x40, 0, 1, 0x20, 0, 1, 0xa0, 0};
	scanline((struct Header){3, 1, 2, 1, 1, 0}, runs, sizeof(runs), result);
	const guint8 ehb[] = {0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0};
	scanline((struct Header){1, 1, 6, 0, 0, 0x80}, ehb, sizeof(ehb), (const guint8[]){8, 17, 26, 255});
	// HAM6 pen 1, then modify blue, red and green.
	const guint8 ham[] = {0xe0, 0, 0x40, 0, 0x40, 0, 0x60, 0, 0x50, 0, 0x30, 0};
	const guint8 held[] = {16, 34, 52, 255, 16, 34, 255, 255, 153, 34, 255, 255, 153, 0, 255, 255};
	scanline((struct Header){4, 1, 6, 0, 0, 0x800}, ham, sizeof(ham), held);
}

static void invalid(void)
{
	struct Header packed = {3, 1, 1, 0, 1, 0};
	scanline(packed, (const guint8[]){254, 0}, 2, NULL);						   // run crosses a row
	scanline(packed, (const guint8[]){1, 0}, 2, NULL);							   // missing literal
	scanline(packed, (const guint8[]){255}, 1, NULL);							   // missing repeated byte
	scanline((struct Header){1, 1, 1, 1, 0, 0}, (const guint8[]){0, 0}, 2, NULL);  // no mask
	g_autoptr(GByteArray) file = bitmap(packed, (const guint8[]){255, 0}, 2);
	for (guint n = 0; n < file->len; ++n)
		g_assert_null(dialog_ilbm_decode(file->data, n));
	file->data[16] = 0xff;	// oversized NAME
	g_assert_null(dialog_ilbm_decode(file->data, file->len));
	file->data[16] = 0;
	memcpy(file->data + 8, "ANIM", 4);
	g_assert_null(dialog_ilbm_decode(file->data, file->len));
}

static void write_picture(const char *directory, const char *name, const GByteArray *data)
{
	g_autofree char *path = g_build_filename(directory, name, NULL);
	g_assert_true(g_file_set_contents(path, (const char *)data->data, data->len, NULL));
}

static void verify_pixels(GdkPixbuf *picture, const guint8 colour[][4])
{
	for (int y = 0; y < 96; ++y)
	{
		const guint8 *row = gdk_pixbuf_read_pixels(picture) + y * gdk_pixbuf_get_rowstride(picture);
		for (int x = 0; x < 96; ++x)
			g_assert_cmpmem(row + x * 4, 4, colour[(y >= 48) * 2 + (x >= 48)], 4);
	}
}

// Each quadrant is a solid colour. Each scan line of a plane has two
// six-byte runs. The last plane is a fully opaque mask.
static void true_colour(const char *directory)
{
	static const guint8 colour[4][4] = {
		{230, 40, 60, 255}, {20, 200, 40, 255}, {20, 40, 230, 255}, {255, 230, 30, 255}};
	g_autoptr(GByteArray) body = g_byte_array_new();
	g_autoptr(GByteArray) ppm = g_byte_array_new();
	const char header[] = "P6\n96 96\n255\n";
	g_byte_array_append(ppm, (const guint8 *)header, sizeof(header) - 1);
	for (int y = 0; y < 96; ++y)
	{
		const guint8(*row)[4] = colour + (y >= 48 ? 2 : 0);
		for (int p = 0; p < 25; ++p)
			for (int side = 0; side < 2; ++side)
			{
				guint8 value = row[side][p / 8] & (1 << (p % 8)) ? 255 : 0;
				g_byte_array_append(body, (const guint8[]){251, value}, 2);
			}
		for (int x = 0; x < 96; ++x)
			g_byte_array_append(ppm, row[x >= 48], 3);
	}
	g_autoptr(GByteArray) file = bitmap((struct Header){96, 96, 24, 1, 1, 0}, body->data, body->len);
	g_autoptr(GdkPixbuf) picture = dialog_ilbm_decode(file->data, file->len);
	g_assert_nonnull(picture);
	verify_pixels(picture, colour);
	if (directory)
	{
		write_picture(directory, "picture.ilbm", file);
		write_picture(directory, "picture.ppm", ppm);
	}
}

static int count_opaque(GdkPixbuf *image)
{
	int opaque = 0;
	for (int y = 0; y < 96; ++y)
	{
		const guint8 *row = gdk_pixbuf_read_pixels(image) + y * gdk_pixbuf_get_rowstride(image);
		for (int x = 0; x < 96; ++x)
			opaque += row[4 * x + 3] == 255;
	}
	return opaque;
}

// Optional 96 by 96 sample with transparency supplied on the command line.
static void sample(const char *path)
{
	g_autoptr(GMappedFile) file = g_mapped_file_new(path, FALSE, NULL);
	g_assert_nonnull(file);
	g_autoptr(GdkPixbuf) image =
		dialog_ilbm_decode((const guint8 *)g_mapped_file_get_contents(file), g_mapped_file_get_length(file));
	g_assert_nonnull(image);
	g_assert_cmpint(gdk_pixbuf_get_width(image), ==, 96);
	g_assert_cmpint(gdk_pixbuf_get_height(image), ==, 96);
	int opaque = count_opaque(image);
	g_assert_cmpint(opaque, >, 0);
	g_assert_cmpint(opaque, <, 96 * 96);
	g_print("96 x 96, %d opaque pixels\n", opaque);
}

int main(int argc, char **argv)
{
	if (argc > 3 || (argc == 3 && strcmp(argv[1], "--make")))
		return 2;
	indexed();
	invalid();
	true_colour(argc == 3 ? argv[2] : NULL);
	if (argc == 2)
		sample(argv[1]);
	g_print("result: PASS\n");
	return 0;
}
