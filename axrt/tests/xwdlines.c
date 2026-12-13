/* xwdlines <file.xwd> <x> <y> <w> <h> [all] [pos|cols|bar|hist|flat|rules]: prints the number
   of text lines in a rectangle of an X window dump with 32 bits per pixel. A
   pixel row holds text when one of its pixels differs from white and from the
   most common colour of the rectangle (the lister background); with "all"
   white is text too (a file requester draws some names in white). A line is
   a run of such rows. With "pos" it prints "<top> <bottom>" (rows of the
   dump) of each line instead. "cols" scans vertically and prints the left
   and right coordinates of each run of ink columns. With "bar" it prints how full a progress bar
   of GTK is, in percent: the row with the most pixels of the accent colour
   (blue in the GTK themes) holds the bar, and its trough is the run of
   pixels on that row that differ from the most common colour (the window
   background). With "hist" it prints each colour of the rectangle as
   "<rrggbb> <pixels>", the most common first. With "flat" it prints
   "<columns> <rows>", how many columns and rows of the rectangle are all
   white or all black: the colours of a window the X server clears and of a
   pixmap nobody drew into, which no drawn lister has across its whole
   window. With "rules" it prints "<top> <bottom>" of each run of rows that
   hold a black line at least half as wide as the rectangle (the border of a
   string field). Built and run on the host by run-tests.sh. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INK_DIFF 60
#define ACCENT_DIFF 50 /* blue above red and green: the filled bar */
#define TROUGH_DIFF 8  /* the trough of the bar against the background */

static uint32_t be32(const unsigned char *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int shift_of(uint32_t mask)
{
	int s = 0;

	while (mask && !(mask & 1))
	{
		mask >>= 1;
		s++;
	}
	return s;
}

static int cmp_u32(const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
	return (x > y) - (x < y);
}

// A colour and its pixels, for "hist"
struct Count
{
	uint32_t colour;
	long pixels;
};

static int cmp_count(const void *a, const void *b)
{
	const struct Count *x = a, *y = b;

	if (x->pixels != y->pixels)
		return (x->pixels < y->pixels) - (x->pixels > y->pixels);
	return (x->colour > y->colour) - (x->colour < y->colour);
}

static int channel_diff(uint32_t a, uint32_t b)
{
	int max = 0, i;

	for (i = 0; i < 3; i++)
	{
		int d = (int)((a >> (8 * i)) & 0xff) - (int)((b >> (8 * i)) & 0xff);
		if (d < 0)
			d = -d;
		if (d > max)
			max = d;
	}
	return max;
}

int main(int argc, char **argv)
{
	unsigned char *data;
	uint32_t *rgb, *sorted, header_size, width, height, order, bpp, bpl, rmask, gmask, bmask, ncolors;
	uint32_t common = 0;
	long size, x0, y0, w, h, x, y, best = 0, run = 0, lines = 0, i;
	int rs, gs, bs, in_line = 0, white_ink = 0, positions = 0, columns = 0, bar = 0, hist = 0, flat = 0, rules = 0;
	long top = 0;
	FILE *file;

	for (i = 6; i < argc; i++)
	{
		if (!strcmp(argv[i], "all"))
			white_ink = 1;
		else if (!strcmp(argv[i], "pos"))
			positions = 1;
		else if (!strcmp(argv[i], "cols"))
			columns = positions = 1;
		else if (!strcmp(argv[i], "bar"))
			bar = 1;
		else if (!strcmp(argv[i], "hist"))
			hist = 1;
		else if (!strcmp(argv[i], "flat"))
			flat = 1;
		else if (!strcmp(argv[i], "rules"))
			rules = 1;
		else
			argc = 0;
	}
	if (argc < 6)
	{
		fprintf(stderr, "usage: xwdlines <file.xwd> <x> <y> <w> <h> [all] [pos|cols|bar|hist|flat|rules]\n");
		return 2;
	}
	if (!(file = fopen(argv[1], "rb")) || fseek(file, 0, SEEK_END) || (size = ftell(file)) < 100 ||
		fseek(file, 0, SEEK_SET) || !(data = malloc(size)) || fread(data, 1, size, file) != (size_t)size)
	{
		fprintf(stderr, "xwdlines: cannot read %s\n", argv[1]);
		return 2;
	}
	fclose(file);

	header_size = be32(data);
	width = be32(data + 16);
	height = be32(data + 20);
	order = be32(data + 28);
	bpp = be32(data + 44);
	bpl = be32(data + 48);
	rmask = be32(data + 56);
	gmask = be32(data + 60);
	bmask = be32(data + 64);
	ncolors = be32(data + 76);
	if (bpp != 32 || (long)header_size + (long)ncolors * 12 + (long)bpl * height > size)
	{
		fprintf(stderr, "xwdlines: %u bits per pixel or short file, only 32 is handled\n", bpp);
		return 2;
	}

	x0 = atol(argv[2]);
	y0 = atol(argv[3]);
	w = atol(argv[4]);
	h = atol(argv[5]);
	if (x0 < 0 || y0 < 0 || w <= 0 || h <= 0 || x0 + w > (long)width || y0 + h > (long)height)
	{
		fprintf(stderr, "xwdlines: rectangle outside the %ux%u image\n", width, height);
		return 2;
	}

	// The rectangle as 0xRRGGBB values
	rs = shift_of(rmask);
	gs = shift_of(gmask);
	bs = shift_of(bmask);
	if (!(rgb = malloc(w * h * sizeof(*rgb))) || !(sorted = malloc(w * h * sizeof(*sorted))))
		return 2;
	for (y = 0; y < h; y++)
	{
		const unsigned char *row = data + header_size + ncolors * 12 + (y0 + y) * bpl;

		for (x = 0; x < w; x++)
		{
			const unsigned char *p = row + (x0 + x) * 4;
			uint32_t v = order ? be32(p) : ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];

			rgb[y * w + x] = (((v & rmask) >> rs) & 0xff) << 16 | (((v & gmask) >> gs) & 0xff) << 8 | (((v & bmask) >> bs) & 0xff);
		}
	}

	// Columns and rows all white or all black
	if (flat)
	{
		long flat_columns = 0, flat_rows = 0;

		for (x = 0; x < w; x++)
		{
			uint32_t first = rgb[x];

			for (y = 1; y < h && rgb[y * w + x] == first; y++)
				;
			flat_columns += y == h && (first == 0xffffff || first == 0);
		}
		for (y = 0; y < h; y++)
		{
			uint32_t first = rgb[y * w];

			for (x = 1; x < w && rgb[y * w + x] == first; x++)
				;
			flat_rows += x == w && (first == 0xffffff || first == 0);
		}
		printf("%ld %ld\n", flat_columns, flat_rows);
		free(sorted);
		free(rgb);
		free(data);
		return 0;
	}

	// Runs of rows with a long black line
	if (rules)
	{
		for (y = 0; y < h; y++)
		{
			long longest = 0, black = 0;

			for (x = 0; x < w; x++)
			{
				black = rgb[y * w + x] == 0 ? black + 1 : 0;
				if (black > longest)
					longest = black;
			}
			if (2 * longest >= w && !in_line)
				top = y0 + y;
			if (2 * longest < w && in_line)
				printf("%ld %ld\n", top, y0 + y - 1);
			in_line = 2 * longest >= w;
		}
		if (in_line)
			printf("%ld %ld\n", top, y0 + h - 1);
		free(sorted);
		free(rgb);
		free(data);
		return 0;
	}

	// Most common colour
	memcpy(sorted, rgb, w * h * sizeof(*rgb));
	qsort(sorted, w * h, sizeof(*sorted), cmp_u32);
	for (i = 0; i < w * h; i++)
	{
		run = (i && sorted[i] == sorted[i - 1]) ? run + 1 : 1;
		if (run > best)
		{
			best = run;
			common = sorted[i];
		}
	}

	// The colours and their pixels, the most common first
	if (hist)
	{
		struct Count *counts = malloc(w * h * sizeof(*counts));
		long n = 0;

		if (!counts)
			return 2;
		for (i = 0; i < w * h; i++)
		{
			if (i && sorted[i] == sorted[i - 1])
				counts[n - 1].pixels++;
			else
			{
				counts[n].colour = sorted[i];
				counts[n++].pixels = 1;
			}
		}
		qsort(counts, n, sizeof(*counts), cmp_count);
		for (i = 0; i < n; i++)
			printf("%06x %ld\n", counts[i].colour, counts[i].pixels);
		free(counts);
		free(sorted);
		free(rgb);
		free(data);
		return 0;
	}

	// A progress bar: the filled part of the row with the most accent pixels
	if (bar)
	{
		long bar_row = 0, filled = 0, left = -1, right = -1;

		for (y = 0; y < h; y++)
		{
			long n = 0;

			for (x = 0; x < w; x++)
			{
				uint32_t v = rgb[y * w + x];
				int r = (v >> 16) & 0xff, g = (v >> 8) & 0xff, b = v & 0xff;

				n += b - (r > g ? r : g) > ACCENT_DIFF;
			}
			if (n > filled)
			{
				filled = n;
				bar_row = y;
			}
		}
		for (x = 0; filled && x < w; x++)
			if (channel_diff(rgb[bar_row * w + x], common) > TROUGH_DIFF)
			{
				if (left < 0)
					left = x;
				right = x;
			}
		printf("%ld\n", filled ? (200 * filled / (right - left + 1) + 1) / 2 : 0);
		free(sorted);
		free(rgb);
		free(data);
		return 0;
	}

	// Runs of rows or columns with text
	long scans = columns ? w : h, samples = columns ? h : w, origin = columns ? x0 : y0;
	for (y = 0; y < scans; y++)
	{
		int ink = 0;

		for (x = 0; x < samples && !ink; x++)
		{
			uint32_t v = rgb[columns ? x * w + y : y * w + x];
			ink = (white_ink || channel_diff(v, 0xffffff) > INK_DIFF) && channel_diff(v, common) > INK_DIFF;
		}
		if (ink && !in_line)
		{
			lines++;
			top = origin + y;
		}
		if (!ink && in_line && positions)
			printf("%ld %ld\n", top, origin + y - 1);
		in_line = ink;
	}
	if (in_line && positions)
		printf("%ld %ld\n", top, origin + scans - 1);

	if (!positions)
		printf("%ld\n", lines);
	free(sorted);
	free(rgb);
	free(data);
	return 0;
}
