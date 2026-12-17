/*

Directory Opus 5
AxRT (Linux) port: Select by size and kind of file, host code

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <ctype.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include "linux_select_host.h"
#include "linux_mime_host.h"

int selecthost_size(const char *text, unsigned long long *bytes)
{
	unsigned long long whole = 0, fraction = 0, scale = 1, unit = 1, value;
	int digits = 0;

	if (!text)
		return 0;
	while (isspace((unsigned char)*text))
		++text;
	for (; isdigit((unsigned char)*text); ++text, ++digits)
	{
		if (whole > (~0ULL - 9) / 10)
			return 0;
		whole = whole * 10 + (unsigned long long)(*text - '0');
	}
	if (*text == '.' || *text == ',')
	{
		// Up to six places of a fraction
		for (++text; isdigit((unsigned char)*text); ++text, ++digits)
			if (scale < 1000000)
			{
				fraction = fraction * 10 + (unsigned long long)(*text - '0');
				scale *= 10;
			}
	}
	if (!digits)
		return 0;
	while (isspace((unsigned char)*text))
		++text;
	switch (toupper((unsigned char)*text))
	{
	case 'T':
		unit <<= 10;
		/* fall through */
	case 'G':
		unit <<= 10;
		/* fall through */
	case 'M':
		unit <<= 10;
		/* fall through */
	case 'K':
		unit <<= 10;
		++text;
		if (toupper((unsigned char)*text) == 'B')
			++text;
		break;
	case 'B':
		++text;
		break;
	}
	while (isspace((unsigned char)*text))
		++text;
	if (*text || (whole && unit > ~0ULL / whole))
		return 0;
	value = whole * unit;
	if (fraction && value + fraction * unit / scale < value)
		return 0;
	*bytes = value + fraction * unit / scale;
	return 1;
}

int selecthost_kind_of_type(const char *mime)
{
	static const char *const archives[] = {
		"application/zip",
		"application/x-tar",
		"application/x-compressed-tar",
		"application/x-bzip-compressed-tar",
		"application/x-xz-compressed-tar",
		"application/x-zstd-compressed-tar",
		"application/gzip",
		"application/x-gzip",
		"application/x-bzip",
		"application/x-bzip2",
		"application/x-xz",
		"application/zstd",
		"application/x-7z-compressed",
		"application/vnd.rar",
		"application/x-rar",
		"application/x-rar-compressed",
		"application/x-lha",
		"application/x-lzh-compressed",
		"application/x-lzma",
		"application/x-cpio",
		"application/x-archive",
		"application/x-iso9660-image",
		"application/vnd.debian.binary-package",
		"application/x-rpm",
		"application/java-archive",
	};
	static const char *const documents[] = {
		"application/pdf",
		"application/postscript",
		"application/rtf",
		"application/msword",
		"application/vnd.ms-excel",
		"application/vnd.ms-powerpoint",
		"application/epub+zip",
		"application/x-mobipocket-ebook",
		"application/vnd.amazon.mobi8-ebook",
		"application/x-fictionbook+xml",
		"text/rtf",
	};
	size_t i;

	if (!mime)
		return SELECT_KIND_ANY;
	if (!strncmp(mime, "image/", 6))
		return SELECT_KIND_IMAGE;
	if (!strncmp(mime, "audio/", 6))
		return SELECT_KIND_AUDIO;
	if (!strncmp(mime, "video/", 6))
		return SELECT_KIND_VIDEO;
	for (i = 0; i < sizeof(documents) / sizeof(documents[0]); ++i)
		if (!strcmp(mime, documents[i]))
			return SELECT_KIND_DOCUMENT;
	// Office documents of OpenDocument and Office Open XML
	if (!strncmp(mime, "application/vnd.oasis.opendocument.", 35) ||
		!strncmp(mime, "application/vnd.openxmlformats-officedocument.", 46))
		return SELECT_KIND_DOCUMENT;
	for (i = 0; i < sizeof(archives) / sizeof(archives[0]); ++i)
		if (!strcmp(mime, archives[i]))
			return SELECT_KIND_ARCHIVE;
	if (!strncmp(mime, "text/", 5))
		return SELECT_KIND_TEXT;
	return SELECT_KIND_ANY;
}

int selecthost_kind_of_name(const char *name)
{
	const char *supers[8];
	int count, i, kind;

	// By the name alone (no contents): size 1 keeps an empty file out
	if (!name || !*name)
		return SELECT_KIND_ANY;
	count = mimehost_supertypes(mimehost_type(name, 0, 0, 1, NULL, -1), supers, 8);
	for (i = 0; i < count; ++i)
		if ((kind = selecthost_kind_of_type(supers[i])) != SELECT_KIND_ANY)
			return kind;
	return SELECT_KIND_ANY;
}

int selecthost_kind_word(const char *word)
{
	static const char *const words[SELECT_KIND_COUNT] = {
		"any", "image", "audio", "video", "text", "archive", "document"};
	size_t len;
	int i;

	if (!word)
		return -1;
	len = strlen(word);
	// A plural: images, archives
	if (len > 1 && (word[len - 1] == 's' || word[len - 1] == 'S'))
		--len;
	for (i = 0; i < SELECT_KIND_COUNT; ++i)
		if ((len == strlen(words[i]) && !strncasecmp(word, words[i], len)) || !strcasecmp(word, words[i]))
			return i;
	return -1;
}
