/* Directory Opus 5, AxRT (Linux) port.
 *
 * The GTK viewer runs outside AxRuntime. Read the interleaved bitplanes
 * directly into a pixbuf, including the mask plane when present.
 */
#include "linux_dialog_ilbm.h"
#include <string.h>

enum { CAMG_EHB = 0x80, CAMG_HAM = 0x800 };

struct Ilbm
{
	const guint8 *header, *palette, *body, *end;
	guint width, height, depth, masking, transparent, compression;
	guint mode, colours, stride;
};

static guint16 read_be16(const guint8 *p)
{
	guint16 n;
	memcpy(&n, p, sizeof(n));
	return GUINT16_FROM_BE(n);
}

static guint32 read_be32(const guint8 *p)
{
	guint32 n;
	memcpy(&n, p, sizeof(n));
	return GUINT32_FROM_BE(n);
}

static void ilbm_chunk(struct Ilbm *image, const guint8 *id, gsize size)
{
	const guint8 *data = id + 8;

	if (!memcmp(id, "BMHD", 4) && size >= 20)
		image->header = data;
	else if (!memcmp(id, "CAMG", 4) && size >= 4)
		image->mode = read_be32(data);
	else if (!memcmp(id, "CMAP", 4))
	{
		image->palette = data;
		image->colours = size / 3;
	}
	else if (!memcmp(id, "BODY", 4))
	{
		image->body = data;
		image->end = data + size;
	}
}

static gboolean ilbm_chunks(struct Ilbm *image, const guint8 *file, gsize length)
{
	if (length < 12 || memcmp(file, "FORM", 4) || memcmp(file + 8, "ILBM", 4))
		return FALSE;
	gsize size = read_be32(file + 4);
	if (size < 4 || size > length - 8)
		return FALSE;

	const guint8 *p = file + 12;
	for (size -= 4; size >= 8;)
	{
		gsize bytes = read_be32(p + 4);
		if (bytes > ((size - 8) & ~(gsize)1))
			return FALSE;
		gsize padded = bytes + (bytes & 1);
		ilbm_chunk(image, p, bytes);
		p += 8 + padded;
		size -= 8 + padded;
	}
	return !size && image->header && image->body;
}

static gboolean ilbm_header(struct Ilbm *image)
{
	const guint8 *h = image->header;

	image->width = read_be16(h);
	image->height = read_be16(h + 2);
	image->depth = h[8];
	image->masking = h[9];
	image->compression = h[10];
	image->transparent = read_be16(h + 12);
	image->stride = ((image->width + 15) / 16) * 2;

	// Cairo's image size limit and a 256 MiB budget for decoded pixels.
	if (!image->width || !image->height || image->width > 32767 || image->height > 32767 ||
		image->width * image->height > 64 * 1024 * 1024)
		return FALSE;
	if (image->compression > 1 || image->masking > 2 || !image->depth)
		return FALSE;
	if (image->mode & CAMG_HAM)
		return image->depth == 6 || image->depth == 8;
	return image->depth <= 8 || image->depth == 24 || image->depth == 32;
}

// ByteRun1 restarts at every plane of every scan line.
static gboolean ilbm_plane(struct Ilbm *image, guint8 *out)
{
	gsize left = image->stride;

	while (left)
	{
		if (image->body == image->end)
			return FALSE;
		guint control = image->compression ? *image->body++ : 0;
		if (control == 128)
			continue;
		gsize count = !image->compression ? left : control < 128 ? control + 1 : 257 - control;
		gsize used = control < 128 ? count : 1;
		if (count > left || used > (gsize)(image->end - image->body))
			return FALSE;
		if (control < 128)
			memcpy(out, image->body, count);
		else
			memset(out, *image->body, count);
		image->body += used;
		out += count;
		left -= count;
	}
	return TRUE;
}

static void ilbm_colour(const struct Ilbm *image, guint pen, guint8 *rgb)
{
	gboolean half = image->depth == 6 && pen >= 32 && ((image->mode & CAMG_EHB) || image->colours == 32);
	if (half)
		pen -= 32;
	if (pen < image->colours)
		for (int c = 0; c < 3; ++c)
			rgb[c] = image->palette[pen * 3 + c] >> half;
	else
		memset(rgb, pen * 255 / ((1U << image->depth) - 1), 3);
}

// HAM holds the other two components of the previous pixel. HAM8 also
// holds the two low bits of the component being changed.
static void ilbm_ham(const struct Ilbm *image, guint pen, guint8 *rgb)
{
	guint bits = image->depth - 2;
	guint command = pen >> bits;
	if (!command)
		ilbm_colour(image, pen, rgb);
	else
	{
		static const guint channel[] = {0, 2, 0, 1};
		guint8 *component = &rgb[channel[command]];
		*component = bits == 4 ? (pen & 15) * 17 : ((pen & 63) << 2) | (*component & 3);
	}
}

static void ilbm_pixels(const struct Ilbm *image, const guint8 *planes, guint8 *pixel)
{
	guint8 rgb[3] = {0};
	if (image->mode & CAMG_HAM)
		ilbm_colour(image, 0, rgb);
	for (guint x = 0; x < image->width; ++x, pixel += 4)
	{
		const guint8 *column = planes + x / 8;
		guint bit = 0x80 >> (x & 7), pen = 0;
		for (guint p = 0; p < image->depth; ++p)
			if (column[p * image->stride] & bit)
				pen |= 1U << p;

		if (image->mode & CAMG_HAM)
			ilbm_ham(image, pen, rgb);
		else if (image->depth <= 8)
			ilbm_colour(image, pen, rgb);
		else
		{
			rgb[0] = pen;
			rgb[1] = pen >> 8;
			rgb[2] = pen >> 16;
		}
		memcpy(pixel, rgb, 3);
		pixel[3] = image->depth == 32 ? pen >> 24 : 255;
		if (image->masking == 1 && !(column[image->depth * image->stride] & bit))
			pixel[3] = 0;
		if (image->masking == 2 && pen == image->transparent)
			pixel[3] = 0;
	}
}

GdkPixbuf *dialog_ilbm_decode(const guint8 *file, gsize length)
{
	struct Ilbm image = {0};
	if (!ilbm_chunks(&image, file, length) || !ilbm_header(&image))
		return NULL;

	guint planes = image.depth + (image.masking == 1);
	g_autofree guint8 *row = g_try_malloc(planes * image.stride);
	if (!row)
		return NULL;
	g_autoptr(GdkPixbuf) pixels = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, image.width, image.height);
	if (!pixels)
		return NULL;
	guint8 *dest = gdk_pixbuf_get_pixels(pixels);
	for (guint y = 0; y < image.height; ++y)
	{
		for (guint p = 0; p < planes; ++p)
			if (!ilbm_plane(&image, row + p * image.stride))
				return NULL;
		ilbm_pixels(&image, row, dest);
		dest += gdk_pixbuf_get_rowstride(pixels);
	}
	return g_steal_pointer(&pixels);
}
