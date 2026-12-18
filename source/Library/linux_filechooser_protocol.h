/* File names in the line protocol carry raw filesystem bytes as hex. */
#ifndef DOPUS_LINUX_FILECHOOSER_PROTOCOL_H
#define DOPUS_LINUX_FILECHOOSER_PROTOCOL_H

#include <string.h>

/* Include room for ROOT: in place of the leading slash in a Linux path. */
#define CHOOSER_PATH_BYTES 4100
#define CHOOSER_PATH_HEX (2 * CHOOSER_PATH_BYTES + 1)
#define CHOOSER_PATTERN_BYTES 257

/* Does the Linux path fit capacity bytes as DOpus gets it: ROOT: for the
   initial slash, each ':' of a name as U+F03A (three bytes)? */
static inline int chooser_path_fits(const char *path, unsigned int capacity, int folder)
{
	unsigned long length = strlen(path), amiga = length;
	unsigned int separator = folder && length > 1 && path[length - 1] != '/';
	const char *colon;

	for (colon = strchr(path, ':'); colon; colon = strchr(colon + 1, ':'))
		amiga += 2;
	return path[0] == '/' && length < CHOOSER_PATH_BYTES && amiga + 4 + separator < capacity;
}

static inline void chooser_encode(char *out, const char *path)
{
	static const char hex[] = "0123456789abcdef";
	const unsigned char *byte = (const unsigned char *)path;

	for (; *byte; byte++)
	{
		*out++ = hex[*byte >> 4];
		*out++ = hex[*byte & 15];
	}
	*out = 0;
}

static inline int chooser_digit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

static inline int chooser_decode(char *out, const char *hex, unsigned long capacity)
{
	while (*hex)
	{
		int hi = chooser_digit(*hex++);
		int lo = hi >= 0 ? chooser_digit(*hex) : -1;

		if (lo < 0 || (hi == 0 && lo == 0) || capacity <= 1)
			return 0;
		*out++ = hi * 16 + lo;
		hex++;
		capacity--;
	}
	*out = 0;
	return 1;
}

#endif
