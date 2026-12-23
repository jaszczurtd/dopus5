/* font-writer <VeraSans.ttf> <VeraMono.ttf> <empty directory>: checks of
   Library/linux_font_writer.c, the fonts of AxRT that the dialog helper makes
   for linuxfonts.py and for the font fields. One line per check, then
   "result: PASS" or "result: FAIL". */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "linux_font_writer.h"

#define OT_FileIdent 0x80001001u
#define OT_IsFixed 0x80002013u
#define OT_AvailSizes 0x80009020u
#define OT_Spec1_FontFile 0x80009101u
#define OT_Spec2_CodePage 0x80009102u
#define OT_Spec6_FaceNum 0x80001106u
#define OT_AxRTFamily 0xc1588001u
#define TAG_INDIRECT 0x8000u

static int failures;

static void check(const char *name, int ok, const char *detail)
{
	printf("%s %s%s%s%s\n", ok ? "PASS" : "FAIL", name, *detail ? " (" : "", detail, *detail ? ")" : "");
	failures += !ok;
}

static unsigned int be32(const unsigned char *p)
{
	return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3];
}

/* The data of a tag of an .otag file, its position in *at; -1 without it */
static long otag_value(const unsigned char *otag, size_t length, unsigned int tag, int *at)
{
	for (size_t i = 8, n = 0; i + 8 <= length; i += 8, ++n)
	{
		unsigned int t = be32(otag + i);
		if (!t)
			break;
		if (t == tag)
		{
			if (at)
				*at = (int)n;
			return (long)be32(otag + i + 4);
		}
	}
	return -1;
}

static unsigned char *read_file(const char *path, size_t *length)
{
	FILE *file = fopen(path, "rb");
	unsigned char *data = NULL;
	long size;

	if (file && !fseek(file, 0, SEEK_END) && (size = ftell(file)) >= 0 && !fseek(file, 0, SEEK_SET) &&
		(data = malloc(size + 1)) && fread(data, 1, size, file) == (size_t)size)
		*length = (size_t)size;
	else
	{
		free(data);
		data = NULL;
	}
	if (file)
		fclose(file);
	return data;
}

/* The .otag file of a font with a Fontconfig family names it, for the
   characters beyond the glyphs, and that of a font without one has none */
static void check_family(const unsigned char *otag, size_t length, const unsigned char *bare, size_t bare_length)
{
	long family = otag_value(otag, length, OT_AxRTFamily, NULL);

	check(".otag: the Fontconfig family for the characters beyond the glyphs",
		  family > 0 && (size_t)family + sizeof("Bitstream Vera Sans") <= length &&
			  !strcmp((const char *)otag + family, "Bitstream Vera Sans"),
		  "");
	check(".otag: no family tag without a family", bare && otag_value(bare, bare_length, OT_AxRTFamily, NULL) < 0, "");
}

int main(int argc, char **argv)
{
	struct FontFile sans, mono;
	char detail[256], error[FONT_WRITER_ERROR], path[1024];
	int bounds[2];

	if (argc != 4)
	{
		fprintf(stderr, "usage: font-writer <VeraSans.ttf> <VeraMono.ttf> <directory>\n");
		return 2;
	}
	if (fontfile_open(&sans, argv[1], 0, 0, error, sizeof(error)) ||
		fontfile_open(&mono, argv[2], 0, 1, error, sizeof(error)))
	{
		printf("FAIL fonts of the run directory (%s)\nresult: FAIL\n", error);
		return 1;
	}

	/* sizes: the YSize that reaches an em is the smallest one, and one extra
	   bitmap row keeps the em */
	const struct
	{
		const struct FontFile *font;
		const char *label;
	} fonts[] = {{&sans, "Vera Sans"}, {&mono, "Vera Sans Mono"}};
	for (int i = 0; i < 2; ++i)
	{
		const struct FontMetrics *m = &fonts[i].font->metrics;
		int y = fontwriter_ysize_for(m, 13);
		snprintf(detail, sizeof(detail), "%s: YSize %d renders em 13, YSize %d less", fonts[i].label, y, y - 1);
		check(detail,
			  fontwriter_engine_em(m, y, m->ascender, m->descender) >= 13 &&
				  fontwriter_engine_em(m, y - 1, m->ascender, m->descender) < 13,
			  "");
		int padded = fontwriter_padded(m, y, bounds);
		snprintf(detail, sizeof(detail), "%s: one extra bitmap row without scaling the glyphs", fonts[i].label);
		check(detail,
			  padded == y + 1 && fontwriter_engine_em(m, padded, bounds[0], bounds[1]) ==
									 fontwriter_engine_em(m, y, m->ascender, m->descender),
			  "");
	}

	/* FreeMono's exact 12:3 baseline split at 15 pixels becomes fractional if
	   its bounds are simply rounded to the new bitmap height */
	const struct FontMetrics freemono = {1000, 800, -200};
	int padded = fontwriter_padded(&freemono, 15, bounds);
	check("padding a 15-pixel FreeMono keeps its 15-pixel em",
		  padded == 16 && fontwriter_engine_em(&freemono, padded, bounds[0], bounds[1]) == 15,
		  "");

	/* nominal width: the cell of the fixed font, wider than the space of the
	   proportional one (its space would shrink every layout of DOpus) */
	double space = fontfile_advance(&sans, fontfile_glyph(&sans, ' ')) * 13.0 / sans.metrics.upem;
	int width = fontwriter_nominal_width(&sans, 13);
	snprintf(detail, sizeof(detail), "%d px, space %.1f px", width, space);
	check("proportional nominal width is a letter, not the space", width > space + 1, detail);
	int cell = (int)(fontfile_advance(&mono, fontfile_glyph(&mono, 'M')) * 13.0 / mono.metrics.upem + 0.5);
	snprintf(detail, sizeof(detail), "%d px", cell);
	check("fixed width nominal width is the cell", fontwriter_nominal_width(&mono, 13) == cell, detail);
	int exact = 1;
	for (int x = 2; x < 20; ++x)
		for (int y = 8; y < 40; ++y)
			if (((fontwriter_space_width(x, y) * y) / 250) * 72 / 2540 != x)
				exact = 0;
	check("OT_SpaceWidth gives tf_XSize exactly through bullet.c's integers", exact, "");
	check("10 points at 96 DPI are an em of 13 pixels, the least em 4",
		  fontwriter_em(10, 96) == 13 && fontwriter_em(1, 72) == 4,
		  "");

	/* the .otag file */
	size_t length;
	int bbox[2] = {sans.metrics.ascender, sans.metrics.descender};
	unsigned char *otag =
		fontwriter_otag(&sans, argv[1], 0x40000, "Linux Desktop", "Bitstream Vera Sans", 16, 13, bbox, &length);
	if (!otag)
	{
		printf("FAIL .otag made\nresult: FAIL\n");
		return 1;
	}
	check(".otag: OT_FileIdent first, the file length", be32(otag) == OT_FileIdent && be32(otag + 4) == length, "");
	size_t pairs = 0;
	while (8 + 8 * pairs + 8 <= length && be32(otag + 8 + 8 * pairs))
		++pairs;
	check(".otag: ends with TAG_DONE",
		  8 + 8 * pairs + 8 <= length && !be32(otag + 8 + 8 * pairs) && !be32(otag + 12 + 8 * pairs),
		  "");
	int face_at = -1, file_at = -1;
	long face = otag_value(otag, length, OT_Spec6_FaceNum, &face_at);
	long file = otag_value(otag, length, OT_Spec1_FontFile, &file_at);
	check(".otag: face before the font file", face_at >= 0 && file_at > face_at, "");
	check(".otag: face index as given", face == 0x40000, "");
	snprintf(path, sizeof(path), "ROOT:%s", argv[1] + strspn(argv[1], "/"));
	check(".otag: font file as a ROOT: path",
		  file > 0 && (size_t)file + strlen(path) + 1 <= length && !strcmp((const char *)otag + file, path),
		  "");
	long sizes = otag_value(otag, length, OT_AvailSizes, NULL);
	int sorted = sizes > 0, has_ysize = 0;
	unsigned int count = sizes > 0 ? (otag[sizes] << 8 | otag[sizes + 1]) : 0, last = 0;
	for (unsigned int i = 0; sorted && i < count; ++i)
	{
		unsigned int size = otag[sizes + 2 + 2 * i] << 8 | otag[sizes + 3 + 2 * i];
		sorted = size > last;
		has_ysize |= size == 16;
		last = size;
	}
	check(".otag: sizes big-endian and with the YSize", sorted && has_ysize && count == 14, "");
	long codes = otag_value(otag, length, OT_Spec2_CodePage, NULL);
	unsigned int a1 = codes > 0 ? (otag[codes + 2 * 0xa1] | otag[codes + 2 * 0xa1 + 1] << 8) : 0;
	unsigned int b3 = codes > 0 ? (otag[codes + 2 * 0xb3] | otag[codes + 2 * 0xb3 + 1] << 8) : 0;
	unsigned int c41 = codes > 0 ? (otag[codes + 2 * 0x41] | otag[codes + 2 * 0x41 + 1] << 8) : 0;
	snprintf(detail, sizeof(detail), "0x%x 0x%x", a1, b3);
	check(".otag: glyphs of the ISO-8859-2 characters in native byte order (0xA1 is U+0104, 0xB3 U+0142)",
		  a1 == 0x0104 && b3 == 0x0142 && c41 == 0x41,
		  detail);
	check(".otag: proportional font not fixed", otag_value(otag, length, OT_IsFixed, NULL) == 0, "");
	int inside = 1;
	for (size_t i = 0; i < pairs; ++i)
		if (be32(otag + 8 + 8 * i) & TAG_INDIRECT)
		{
			unsigned int at = be32(otag + 12 + 8 * i);
			inside &= at >= 8 * (pairs + 2) && at < length;
		}
	check(".otag: indirect data inside the file", inside, "");
	size_t mono_length;
	int mono_bbox[2] = {mono.metrics.ascender, mono.metrics.descender};
	unsigned char *mono_otag = fontwriter_otag(&mono, argv[2], 0, "M", NULL, 17, 13, mono_bbox, &mono_length);
	check(".otag: fixed font fixed", mono_otag && otag_value(mono_otag, mono_length, OT_IsFixed, NULL) == 1, "");
	check_family(otag, length, mono_otag, mono_length);
	free(mono_otag);
	free(otag);

	/* the files: the .otag of the YSize that reaches the em, and the header of
	   an outline font */
	snprintf(path, sizeof(path), "%s/new/Fonts", argv[3]);
	int ysize = fontwriter_write(path, "Test Sans", argv[1], 0, "Bitstream Vera Sans", 0, 13, error, sizeof(error));
	int want = fontwriter_padded(&sans.metrics, fontwriter_ysize_for(&sans.metrics, 13), bounds);
	snprintf(detail,
			 sizeof(detail),
			 "YSize %d, wanted %d%s%.160s",
			 ysize,
			 want,
			 ysize < 0 ? ": " : "",
			 ysize < 0 ? error : "");
	check("write: the YSize of the font, in a directory it makes", ysize == want, detail);
	check(
		"write: the same YSize without writing", fontwriter_ysize(argv[1], 0, 0, 13, error, sizeof(error)) == want, "");
	snprintf(path, sizeof(path), "%s/new/Fonts/Test Sans.font", argv[3]);
	size_t font_length = 0;
	unsigned char *header = read_file(path, &font_length);
	check("write: the .font file is an outline font header",
		  header && font_length == 4 && !memcmp(header, "\x0f\x03\x00\x00", 4),
		  "");
	free(header);
	snprintf(path, sizeof(path), "%s/new/Fonts/Test Sans.otag", argv[3]);
	size_t written_length = 0;
	unsigned char *written = read_file(path, &written_length);
	otag = fontwriter_otag(&sans, argv[1], 0, "Test Sans", "Bitstream Vera Sans", want, 13, bounds, &length);
	check("write: the .otag file of the font",
		  written && otag && written_length == length && !memcmp(written, otag, length),
		  "");
	free(written);
	free(otag);
	snprintf(path, sizeof(path), "%s/new/Fonts", argv[3]);
	int round_trip = 1;
	for (int em = 4; em <= 80 && round_trip; ++em)
	{
		int y = fontwriter_ysize(argv[1], 0, 0, em, error, sizeof(error));
		int back = fontwriter_em_for(argv[1], 0, 0, y, error, sizeof(error));
		round_trip = back > 0 && back <= em && fontwriter_ysize(argv[1], 0, 0, back, error, sizeof(error)) == y;
		if (!round_trip)
			snprintf(detail, sizeof(detail), "em %d: YSize %d, back em %d", em, y, back);
	}
	check("em_for: the em of a YSize gives the YSize again", round_trip, round_trip ? "" : detail);
	error[0] = 0;
	check("em_for: a missing file fails",
		  fontwriter_em_for("/nonexistent/font.ttf", 0, 0, want, error, sizeof(error)) == -1 && *error,
		  "");
	error[0] = 0;
	check("write: a missing file fails",
		  fontwriter_write(path, "X", "/nonexistent/font.ttf", 0, NULL, 0, 13, error, sizeof(error)) == -1 && *error,
		  error);
	/* a table directory with a head table and no glyf, CFF or CFF2 */
	unsigned char bare[28 + 56] = {0,	1,	 0, 0, 0, 1, 0, 16, 0, 0,  0, 0, 'h', 'e',
								   'a', 'd', 0, 0, 0, 0, 0, 0,	0, 28, 0, 0, 0,	  54};
	snprintf(detail, sizeof(detail), "%s/bare.ttf", argv[3]);
	FILE *bare_file = fopen(detail, "wb");
	int bare_written = bare_file && fwrite(bare, 1, sizeof(bare), bare_file) == sizeof(bare);
	if (bare_file)
		fclose(bare_file);
	check("write: a font file without outlines fails",
		  bare_written && fontwriter_write(path, "X", detail, 0, NULL, 0, 13, error, sizeof(error)) == -1 &&
			  strstr(error, "no outlines"),
		  error);
	check("write: a name with a slash fails",
		  fontwriter_write(path, "a/b", argv[1], 0, NULL, 0, 13, error, sizeof(error)) == -1,
		  "");

	fontfile_close(&sans);
	fontfile_close(&mono);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures ? 1 : 0;
}
