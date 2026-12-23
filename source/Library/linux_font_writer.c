/*

Directory Opus 5
AxRT (Linux) port: outline fonts of AxRT made from the font files of Linux

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/* An outline font of AxRT is a .font file of four bytes and an .otag file
   of tags for diskfont.library and its freetype2 engine
   (workbench/libs/diskfont/bullet.c, workbench/libs/freetype2): big-endian
   (tag, data) pairs, the data of indirect tags after them. The 256 glyphs
   of the font are the characters of ISO-8859-2; text in AxRT is UTF-8, and
   graphics.library draws the other characters in the font's Fontconfig
   family (OT_AxRTFamily) through Pango. The sizes
   follow how freetype2 scales a font to a YSize (engine_em) and how bullet.c
   computes tf_XSize, so the font has the pixel em asked for. */

#define _POSIX_C_SOURCE 200809L
#include "linux_font_writer.h"

#include <errno.h>
#include <iconv.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* diskfont/diskfonttag.h and freetype2/ftglyphengine.h */
#define TAG_L1 0x80001000u
#define TAG_L2 0x80002000u
#define TAG_INDIRECT 0x8000u
#define OT_FileIdent (TAG_L1 | 0x01)
#define OT_Engine (TAG_L1 | TAG_INDIRECT | 0x02)
#define OT_Family (TAG_L1 | TAG_INDIRECT | 0x03)
#define OT_YSizeFactor (TAG_L1 | 0x11)
#define OT_SpaceWidth (TAG_L2 | 0x12)
#define OT_IsFixed (TAG_L2 | 0x13)
#define OT_SerifFlag (TAG_L1 | 0x14)
#define OT_StemWeight (TAG_L1 | 0x15)
#define OT_SlantStyle (TAG_L1 | 0x16)
#define OT_HorizStyle (TAG_L1 | 0x17)
#define OT_SpaceFactor (TAG_L2 | 0x18)
#define OT_InhibitAlgoStyle (TAG_L2 | 0x19)
#define OT_AvailSizes (TAG_L1 | TAG_INDIRECT | 0x20)
#define OT_SpecCount (TAG_L1 | 0x100)
#define OT_Spec1_FontFile (TAG_L1 | TAG_INDIRECT | 0x101)
#define OT_Spec2_CodePage (TAG_L1 | TAG_INDIRECT | 0x102)
#define OT_Spec4_Metric (TAG_L1 | 0x104)
#define OT_Spec5_BBox (TAG_L1 | 0x105)
#define OT_Spec6_FaceNum (TAG_L1 | 0x106)
/* AxRT, <graphics/utf8text.h>: the family Fontconfig knows the file by */
#define OT_AxRTFamily 0xc1588001u
#define METRIC_CUSTOM_BBOX 5

#define TAG(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

/* The sizes the .otag offers, with the YSize of the font */
static const int otag_sizes[] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24};
#define OTAG_SIZES (sizeof(otag_sizes) / sizeof(otag_sizes[0]))
#define OTAG_TAGS 20

static void fail(char *error, size_t size, const char *format, ...)
{
	va_list args;

	if (!error || !size)
		return;
	va_start(args, format);
	vsnprintf(error, size, format, args);
	va_end(args);
}

static uint32_t be32(const unsigned char *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static unsigned int be16(const unsigned char *p)
{
	return ((unsigned int)p[0] << 8) | p[1];
}

static void put32(unsigned char *p, uint32_t value)
{
	p[0] = value >> 24;
	p[1] = value >> 16;
	p[2] = value >> 8;
	p[3] = value;
}

/* Integer division and remainder rounding down, as in Python */
static long long floor_div(long long a, long long b)
{
	long long q = a / b;
	return (a % b && (a < 0) != (b < 0)) ? q - 1 : q;
}

static long long floor_mod(long long a, long long b)
{
	long long r = a % b;
	return (r && (r < 0) != (b < 0)) ? r + b : r;
}

/* A table of the font, NULL without it (the last of a repeated tag) */
static const unsigned char *table(const struct FontFile *font, uint32_t tag, size_t *length)
{
	for (int i = font->count - 1; i >= 0; --i)
		if (font->tables[i].tag == tag)
		{
			*length = font->tables[i].length;
			return font->data + font->tables[i].offset;
		}
	return NULL;
}

int fontfile_open(struct FontFile *font, const char *path, int face, int fixed_hint, char *error, size_t size)
{
	const unsigned char *head, *hhea;
	size_t base = 0, length;
	FILE *file;
	long end;

	memset(font, 0, sizeof(*font));
	font->fixed_hint = fixed_hint;
	if (!(file = fopen(path, "rb")))
	{
		fail(error, size, "%s: %s", path, strerror(errno));
		return -1;
	}
	if (fseek(file, 0, SEEK_END) || (end = ftell(file)) < 12 || fseek(file, 0, SEEK_SET) ||
		!(font->data = malloc((size_t)end)) || fread(font->data, 1, (size_t)end, file) != (size_t)end)
	{
		fclose(file);
		fontfile_close(font);
		fail(error, size, "%s: cannot read the font", path);
		return -1;
	}
	fclose(file);
	font->size = (size_t)end;

	if (!memcmp(font->data, "ttcf", 4))
	{
		uint32_t count = be32(font->data + 8), index = (uint32_t)face & 0xffff;
		if (index >= count || 16 + 4 * (size_t)index > font->size)
		{
			fontfile_close(font);
			fail(error, size, "no face %u in %s", index, path);
			return -1;
		}
		base = be32(font->data + 12 + 4 * index);
	}
	if (base + 12 > font->size)
	{
		fontfile_close(font);
		fail(error, size, "%s is not a font", path);
		return -1;
	}
	unsigned int tables = be16(font->data + base + 4);
	for (unsigned int i = 0; i < tables && font->count < FONT_WRITER_TABLES; ++i)
	{
		size_t record = base + 12 + 16 * (size_t)i;
		if (record + 16 > font->size)
			break;
		uint32_t offset = be32(font->data + record + 8), bytes = be32(font->data + record + 12);
		if ((size_t)offset + bytes > font->size)
			continue;
		font->tables[font->count].tag = be32(font->data + record);
		font->tables[font->count].offset = offset;
		font->tables[font->count].length = bytes;
		++font->count;
	}
	if (!table(font, TAG('g', 'l', 'y', 'f'), &length) && !table(font, TAG('C', 'F', 'F', ' '), &length) &&
		!table(font, TAG('C', 'F', 'F', '2'), &length))
	{
		fontfile_close(font);
		fail(error, size, "%s has no outlines", path);
		return -1;
	}
	if (!(head = table(font, TAG('h', 'e', 'a', 'd'), &length)) || length < 20 ||
		!(hhea = table(font, TAG('h', 'h', 'e', 'a'), &length)) || length < 36)
	{
		fontfile_close(font);
		fail(error, size, "%s has no head or hhea table", path);
		return -1;
	}
	font->metrics.upem = be16(head + 18);
	font->metrics.ascender = (int16_t)be16(hhea + 4);
	font->metrics.descender = (int16_t)be16(hhea + 6);
	if (font->metrics.upem <= 0 || font->metrics.ascender - font->metrics.descender <= 0)
	{
		fontfile_close(font);
		fail(error, size, "%s has no usable metrics", path);
		return -1;
	}
	return 0;
}

void fontfile_close(struct FontFile *font)
{
	free(font->data);
	font->data = NULL;
	font->size = 0;
	font->count = 0;
}

int fontfile_fixed(const struct FontFile *font)
{
	size_t length;
	const unsigned char *post = table(font, TAG('p', 'o', 's', 't'), &length);
	return font->fixed_hint || (post && length >= 16 && be32(post + 12) != 0);
}

int fontfile_weight(const struct FontFile *font)
{
	size_t length;
	const unsigned char *os2 = table(font, TAG('O', 'S', '/', '2'), &length);
	return os2 && length >= 6 ? (int)be16(os2 + 4) : 400;
}

/* The glyph of a character in a cmap subtable of format 4 or 12; -1 for
   another format */
static long subtable_glyph(const unsigned char *s, size_t left, unsigned int code)
{
	if (left < 4)
		return 0;
	unsigned int format = be16(s);
	if (format == 4)
	{
		if (left < 14)
			return 0;
		size_t seg2 = be16(s + 6), seg = seg2 / 2, ro = 16 + 3 * seg2;
		if (ro + seg2 > left)
			return 0;
		for (size_t k = 0; k < seg; ++k)
		{
			unsigned int last = be16(s + 14 + 2 * k), first = be16(s + 16 + seg2 + 2 * k);
			int delta = (int16_t)be16(s + 16 + 2 * seg2 + 2 * k);
			unsigned int offset = be16(s + ro + 2 * k);
			if (first <= code && code <= last)
			{
				if (!offset)
					return (code + delta) & 0xffff;
				size_t p = ro + 2 * k + offset + 2 * (size_t)(code - first);
				if (p + 2 > left)
					return 0;
				unsigned int g = be16(s + p);
				return g ? (long)((g + delta) & 0xffff) : 0;
			}
		}
		return 0;
	}
	if (format == 12)
	{
		if (left < 16)
			return 0;
		uint32_t groups = be32(s + 12);
		for (uint32_t k = 0; k < groups && 28 + 12 * (size_t)k <= left; ++k)
		{
			uint32_t first = be32(s + 16 + 12 * k), last = be32(s + 20 + 12 * k), g = be32(s + 24 + 12 * k);
			if (first <= code && code <= last)
				return (long)(g + code - first);
		}
		return 0;
	}
	return -1;
}

unsigned int fontfile_glyph(const struct FontFile *font, unsigned int code)
{
	/* the Unicode subtables, the first one present answers */
	static const unsigned int keys[][2] = {{3, 10}, {0, 4}, {3, 1}, {0, 3}};
	long offsets[4] = {-1, -1, -1, -1};
	size_t length;
	const unsigned char *cmap = table(font, TAG('c', 'm', 'a', 'p'), &length);

	if (!cmap || length < 4)
		return 0;
	unsigned int n = be16(cmap + 2);
	for (unsigned int i = 0; i < n && 12 + 8 * (size_t)i <= length; ++i)
	{
		unsigned int pid = be16(cmap + 4 + 8 * i), eid = be16(cmap + 6 + 8 * i);
		for (int k = 0; k < 4; ++k)
			if (keys[k][0] == pid && keys[k][1] == eid)
				offsets[k] = be32(cmap + 8 + 8 * i);
	}
	for (int k = 0; k < 4; ++k)
	{
		if (offsets[k] < 0 || (size_t)offsets[k] >= length)
			continue;
		long glyph = subtable_glyph(cmap + offsets[k], length - (size_t)offsets[k], code);
		if (glyph >= 0)
			return (unsigned int)glyph;
	}
	return 0;
}

unsigned int fontfile_advance(const struct FontFile *font, unsigned int glyph)
{
	size_t hhea_length, hmtx_length;
	const unsigned char *hhea = table(font, TAG('h', 'h', 'e', 'a'), &hhea_length);
	const unsigned char *hmtx = table(font, TAG('h', 'm', 't', 'x'), &hmtx_length);

	if (!hhea || hhea_length < 36 || !hmtx)
		return 0;
	unsigned int metrics = be16(hhea + 34);
	if (!metrics)
		return 0;
	if (glyph > metrics - 1)
		glyph = metrics - 1;
	return 4 * (size_t)glyph + 2 <= hmtx_length ? be16(hmtx + 4 * glyph) : 0;
}

int fontwriter_engine_em(const struct FontMetrics *metrics, int ysize, int ascender, int descender)
{
	long long height = (long long)ascender - descender;

	if (height == 0)
		return 0;
	long long alt = floor_div((long long)metrics->upem * ysize, height);
	long long a = floor_div(alt * ascender, height);
	long long d = floor_div(alt * -(long long)descender, height);
	return (int)(alt - (alt - a - d));
}

int fontwriter_ysize_for(const struct FontMetrics *metrics, int em)
{
	for (int ysize = 4; ysize < 256; ++ysize)
		if (fontwriter_engine_em(metrics, ysize, metrics->ascender, metrics->descender) >= em)
			return ysize;
	return em;
}

int fontwriter_padded(const struct FontMetrics *metrics, int ysize, int bounds[2])
{
	int ascender = metrics->ascender, descender = metrics->descender, padded = ysize + 1;
	long long top = (long long)rint((double)((long long)ascender * padded) / ysize);
	long long bottom = (long long)rint((double)((long long)descender * padded) / ysize);
	int target = fontwriter_engine_em(metrics, ysize, ascender, descender);

	if (fontwriter_engine_em(metrics, padded, (int)top, (int)bottom) != target && target >= 0 && ascender != descender)
	{
		/* glyph.c rounds the ascent and descent down independently. A raw em
		   of target + 1 gives target when the split is fractional. */
		long long units = (long long)metrics->upem * padded;
		long long low = units / (target + 2) + 1, high = units / (target + 1);
		if (low <= high)
		{
			long long height = top - bottom;
			if (height < low)
				height = low;
			if (height > high)
				height = high;
			top = (long long)rint((double)((long long)ascender * height) / ((long long)ascender - descender));
			if (floor_mod(top * (target + 1), height) == 0)
				top += top < height ? 1 : -1;
			bottom = top - height;
		}
	}
	if (top >= -32768 && top <= 32767 && bottom >= -32768 && bottom <= 32767 &&
		fontwriter_engine_em(metrics, padded, (int)top, (int)bottom) == target)
	{
		bounds[0] = (int)top;
		bounds[1] = (int)bottom;
		return padded;
	}
	bounds[0] = ascender;
	bounds[1] = descender;
	return ysize;
}

int fontwriter_nominal_width(const struct FontFile *font, int em)
{
	long long sum = 0;
	int count = 0;

	if (fontfile_fixed(font))
	{
		sum = fontfile_advance(font, fontfile_glyph(font, 0x20));
		count = 1;
	}
	else
		for (unsigned int c = 'a'; c <= 'z'; ++c, ++count)
			sum += fontfile_advance(font, fontfile_glyph(font, c));
	int width = (int)rint((double)sum / count * em / font->metrics.upem);
	return width > 1 ? width : 1;
}

long fontwriter_space_width(int xsize, int ysize)
{
	long long width = (long long)xsize * 250 * 2540 / (72LL * ysize);

	while (((width * ysize) / 250) * 72 / 2540 < xsize)
		++width;
	return (long)width;
}

/* The Unicode values of the glyphs 0-255: the characters of ISO-8859-2 */
static int codepage(unsigned int map[256])
{
	iconv_t convert = iconv_open("UCS-2LE", "ISO-8859-2");

	if (convert == (iconv_t)-1)
		return -1;
	for (int i = 0; i < 256; ++i)
	{
		char in = (char)i, out[4], *from = &in, *to = out;
		size_t in_left = 1, out_left = sizeof(out);
		if (iconv(convert, &from, &in_left, &to, &out_left) == (size_t)-1 || out_left != 2)
			map[i] = 0xfffd;
		else
			map[i] = (unsigned char)out[0] | ((unsigned int)(unsigned char)out[1] << 8);
		iconv(convert, NULL, NULL, NULL, NULL);
	}
	iconv_close(convert);
	return 0;
}

struct OtagTag
{
	uint32_t tag, value;
	const unsigned char *data;
	size_t length;
};

/* The data of OT_AvailSizes in sizes: the sizes, sorted, with the YSize;
   returns their count */
static int otag_size_list(int ysize, unsigned char sizes[2 + 2 * (OTAG_SIZES + 1)])
{
	int all[OTAG_SIZES + 1], listed = 0, count = 0;

	for (unsigned int i = 0; i < OTAG_SIZES; ++i)
	{
		all[count++] = otag_sizes[i];
		listed |= otag_sizes[i] == ysize;
	}
	if (!listed)
	{
		int at = count++;
		for (; at > 0 && all[at - 1] > ysize; --at)
			all[at] = all[at - 1];
		all[at] = ysize;
	}
	sizes[0] = count >> 8;
	sizes[1] = count & 0xff;
	for (int i = 0; i < count; ++i)
	{
		sizes[2 + 2 * i] = all[i] >> 8;
		sizes[3 + 2 * i] = all[i] & 0xff;
	}
	return count;
}

unsigned char *fontwriter_otag(const struct FontFile *font,
							   const char *path,
							   int face,
							   const char *family,
							   const char *host_family,
							   int ysize,
							   int em,
							   const int bounds[2],
							   size_t *length)
{
	struct OtagTag tags[OTAG_TAGS];
	unsigned char codes[512], sizes[2 + 2 * (OTAG_SIZES + 1)];
	unsigned int map[256];
	int count = 0, size_count = 0, xsize = fontwriter_nominal_width(font, em);
	char *file;
	unsigned char *out;

	if (codepage(map) || !(file = malloc(strlen(path) + 6)))
		return NULL;
	while (*path == '/')
		++path;
	sprintf(file, "ROOT:%s", path);
	/* copied as it is into the engine (setinfoa.c): native byte order */
	for (int i = 0; i < 256; ++i)
	{
		codes[2 * i] = map[i] & 0xff;
		codes[2 * i + 1] = map[i] >> 8;
	}
	size_count = otag_size_list(ysize, sizes);

#define DIRECT(t, v)                 \
	tags[count++] = (struct OtagTag) \
	{                                \
		(t), (uint32_t)(v), NULL, 0  \
	}
#define INDIRECT(t, d, n)                       \
	tags[count++] = (struct OtagTag)            \
	{                                           \
		(t), 0, (const unsigned char *)(d), (n) \
	}
	INDIRECT(OT_Engine, "freetype2", 10);
	INDIRECT(OT_Family, family, strlen(family) + 1);
	DIRECT(OT_YSizeFactor, 0x10001);
	DIRECT(OT_SpaceWidth, fontwriter_space_width(xsize, ysize));
	DIRECT(OT_IsFixed, fontfile_fixed(font) ? 1 : 0);
	DIRECT(OT_SerifFlag, 0);
	DIRECT(OT_StemWeight, fontfile_weight(font) >= 600 ? 0x90 : 0x78);
	DIRECT(OT_SlantStyle, 0);
	DIRECT(OT_HorizStyle, 0x90);
	DIRECT(OT_SpaceFactor, 0x10000);
	DIRECT(OT_InhibitAlgoStyle, 3);
	DIRECT(OT_SpecCount, 5);
	/* before the file: OT_Spec1_FontFile opens it with the face set so far */
	DIRECT(OT_Spec6_FaceNum, face);
	INDIRECT(OT_Spec1_FontFile, file, strlen(file) + 1);
	DIRECT(OT_Spec4_Metric, METRIC_CUSTOM_BBOX);
	DIRECT(OT_Spec5_BBox, ((uint32_t)bounds[0] << 16) | ((uint32_t)bounds[1] & 0xffff));
	INDIRECT(OT_Spec2_CodePage, codes, sizeof(codes));
	INDIRECT(OT_AvailSizes, sizes, 2 + 2 * (size_t)size_count);
	if (host_family && *host_family)
		INDIRECT(OT_AxRTFamily, host_family, strlen(host_family) + 1);
#undef DIRECT
#undef INDIRECT

	size_t header = 8 * ((size_t)count + 2), data = 0;
	for (int i = 0; i < count; ++i)
		if (tags[i].data)
			data += tags[i].length + (tags[i].length & 1);
	if (!(out = calloc(1, header + data)))
	{
		free(file);
		return NULL;
	}
	put32(out, OT_FileIdent);
	put32(out + 4, (uint32_t)(header + data));
	size_t at = 0;
	for (int i = 0; i < count; ++i)
	{
		put32(out + 8 + 8 * i, tags[i].tag);
		if (!tags[i].data)
		{
			put32(out + 12 + 8 * i, tags[i].value);
			continue;
		}
		put32(out + 12 + 8 * i, (uint32_t)(header + at));
		memcpy(out + header + at, tags[i].data, tags[i].length);
		at += tags[i].length + (tags[i].length & 1);
	}
	/* TAG_DONE: the two longwords after the pairs stay zero */
	free(file);
	*length = header + data;
	return out;
}

int fontwriter_em(double points, double dpi)
{
	int em = (int)rint(points * dpi / 72);
	return em > 4 ? em : 4;
}

int fontwriter_ysize(const char *path, int face, int fixed_hint, int em, char *error, size_t size)
{
	struct FontFile font;
	int bounds[2], ysize;

	if (fontfile_open(&font, path, face, fixed_hint, error, size))
		return -1;
	ysize = fontwriter_padded(&font.metrics, fontwriter_ysize_for(&font.metrics, em), bounds);
	fontfile_close(&font);
	return ysize;
}

int fontwriter_em_for(const char *path, int face, int fixed_hint, int ysize, char *error, size_t size)
{
	struct FontFile font;
	int bounds[2], em = 4;

	if (fontfile_open(&font, path, face, fixed_hint, error, size))
		return -1;
	while (em < 1024 && fontwriter_padded(&font.metrics, fontwriter_ysize_for(&font.metrics, em), bounds) < ysize)
		++em;
	fontfile_close(&font);
	return em;
}

/* mkdir -p */
static int make_directory(const char *dir)
{
	char *path = strdup(dir);
	int result = 0;

	if (!path)
		return -1;
	for (char *p = path + 1; *p && !result; ++p)
		if (*p == '/')
		{
			*p = 0;
			if (mkdir(path, 0755) && errno != EEXIST)
				result = -1;
			*p = '/';
		}
	if (!result && mkdir(path, 0755) && errno != EEXIST)
		result = -1;
	free(path);
	return result;
}

/* dir/name: written whole under another name first, then renamed */
static int write_file(const char *dir, const char *name, const void *data, size_t length)
{
	size_t room = strlen(dir) + strlen(name) + 16;
	char *path = malloc(room), *temp = malloc(room);
	int fd = -1, result = -1;

	if (path && temp)
	{
		snprintf(path, room, "%s/%s", dir, name);
		snprintf(temp, room, "%s/.%s.XXXXXX", dir, name);
		if ((fd = mkstemp(temp)) >= 0)
		{
			/* close() releases the descriptor even when it fails */
			int written = write(fd, data, length) == (ssize_t)length && !fchmod(fd, 0644);
			if (!close(fd) && written)
				result = rename(temp, path);
			if (result)
				unlink(temp);
		}
	}
	free(path);
	free(temp);
	return result;
}

int fontwriter_write(const char *dir,
					 const char *name,
					 const char *path,
					 int face,
					 const char *host_family,
					 int fixed_hint,
					 int em,
					 char *error,
					 size_t size)
{
	static const unsigned char header[4] = {0x0f, 0x03, 0x00, 0x00};
	struct FontFile font;
	int bounds[2], ysize;
	unsigned char *otag;
	size_t length;
	char *file;

	if (!*name || strchr(name, '/') || !(file = malloc(strlen(name) + 6)))
	{
		fail(error, size, "no font name");
		return -1;
	}
	if (fontfile_open(&font, path, face, fixed_hint, error, size))
	{
		free(file);
		return -1;
	}
	ysize = fontwriter_padded(&font.metrics, fontwriter_ysize_for(&font.metrics, em), bounds);
	otag = fontwriter_otag(&font, path, face, name, host_family, ysize, em, bounds, &length);
	fontfile_close(&font);
	if (!otag)
	{
		free(file);
		fail(error, size, "cannot make the tags of %s", path);
		return -1;
	}
	sprintf(file, "%s.otag", name);
	int written = !make_directory(dir) && !write_file(dir, file, otag, length);
	sprintf(file, "%s.font", name);
	written = written && !write_file(dir, file, header, sizeof(header));
	if (!written)
		fail(error, size, "cannot write %s/%s: %s", dir, file, strerror(errno));
	free(otag);
	free(file);
	return written ? ysize : -1;
}
