/*

Directory Opus 5
AxRT (Linux) port: outline fonts of AxRT made from the font files of Linux

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_FONT_WRITER_H
#define LINUX_FONT_WRITER_H

/* A font of AxRT made from a TrueType or OpenType file of the host is a
   <name>.font file of four bytes and a <name>.otag file of tags for
   diskfont.library and its freetype2 engine. The dialog helper
   (dopus-dialog) writes them: for linuxfonts.py with --write-font, and for
   the font fields of its forms. Host code (no AxRT). */

#include <stddef.h>
#include <stdint.h>

#define FONT_WRITER_TABLES 64
#define FONT_WRITER_ERROR 256

/* What the sizes of a font need: its units per em and the vertical bounds
   of its hhea table */
struct FontMetrics
{
	int upem, ascender, descender;
};

/* The tables of a TrueType or OpenType font (one face of a collection) */
struct FontFile
{
	struct FontMetrics metrics;
	unsigned char *data;
	size_t size;
	int fixed_hint; /* fontconfig says it is monospaced (spacing 100) */
	int count;
	struct
	{
		uint32_t tag, offset, length;
	} tables[FONT_WRITER_TABLES];
};

/* Reads face (the low 16 bits; a named instance of a variable font above
   them) of path; 0, or -1 with the reason in error */
int fontfile_open(struct FontFile *font, const char *path, int face, int fixed_hint, char *error, size_t size);
void fontfile_close(struct FontFile *font);
int fontfile_fixed(const struct FontFile *font);
int fontfile_weight(const struct FontFile *font);
unsigned int fontfile_glyph(const struct FontFile *font, unsigned int code);
unsigned int fontfile_advance(const struct FontFile *font, unsigned int glyph);

/* The pixel em freetype2 renders at ysize with these vertical bounds */
int fontwriter_engine_em(const struct FontMetrics *metrics, int ysize, int ascender, int descender);
/* The smallest YSize whose pixel em reaches em */
int fontwriter_ysize_for(const struct FontMetrics *metrics, int em);
/* One more bitmap row for low glyphs at the same em: the YSize, with the
   bounds that give it in bounds (ascender, descender) */
int fontwriter_padded(const struct FontMetrics *metrics, int ysize, int bounds[2]);
/* tf_XSize in pixels: the cell of a fixed-width font, the mean width of the
   lower-case letters of a proportional one */
int fontwriter_nominal_width(const struct FontFile *font, int em);
/* OT_SpaceWidth for which bullet.c computes tf_XSize = xsize at ysize */
long fontwriter_space_width(int xsize, int ysize);
/* The .otag file (malloc(), *length bytes); host_family is the Fontconfig
   family of the file, or NULL */
unsigned char *fontwriter_otag(const struct FontFile *font,
							   const char *path,
							   int face,
							   const char *family,
							   const char *host_family,
							   int ysize,
							   int em,
							   const int bounds[2],
							   size_t *length);

/* The pixel em of a size in points at dpi */
int fontwriter_em(double points, double dpi);
/* The YSize of a font file at em, as fontwriter_write() makes it; -1 with
   the reason in error */
int fontwriter_ysize(const char *path, int face, int fixed_hint, int em, char *error, size_t size);
/* The smallest em whose YSize (fontwriter_ysize()) reaches ysize: the em
   of a font written before; -1 with the reason in error */
int fontwriter_em_for(const char *path, int face, int fixed_hint, int ysize, char *error, size_t size);
/* Writes dir/name.font and dir/name.otag (dir made when missing); the
   YSize, or -1 with the reason in error. host_family as in fontwriter_otag(). */
int fontwriter_write(const char *dir,
					 const char *name,
					 const char *path,
					 int face,
					 const char *host_family,
					 int fixed_hint,
					 int em,
					 char *error,
					 size_t size);

#endif
