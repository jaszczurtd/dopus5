/*

Directory Opus 5
AxRT (Linux) port: checksums of files (dopus-dialog --checksum), host code

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_checksum_host.h"

static const GChecksumType types[CHECKSUM_KINDS] = {G_CHECKSUM_MD5,
													G_CHECKSUM_SHA1,
													G_CHECKSUM_SHA256,
													G_CHECKSUM_SHA512};
static const char *const names[CHECKSUM_KINDS] = {"MD5", "SHA-1", "SHA-256", "SHA-512"};
static const char *const programs[CHECKSUM_KINDS] = {"md5sum", "sha1sum", "sha256sum", "sha512sum"};

int checksum_file(const char *path,
				  ChecksumSet *out,
				  volatile gint *cancel,
				  void (*progress)(void *data, guint64 done),
				  void *data)
{
	GChecksum *sums[CHECKSUM_KINDS] = {0};
	struct stat st;
	guchar *buffer;
	guint64 done = 0;
	int fd, error = 0, kind;
	ssize_t got;

	memset(out, 0, sizeof(*out));
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return errno;
	if (fstat(fd, &st) < 0)
		error = errno;
	else if (S_ISDIR(st.st_mode))
		error = EISDIR;
	if (error)
	{
		close(fd);
		return error;
	}
	buffer = g_malloc(1 << 20);
	for (kind = 0; kind < CHECKSUM_KINDS; kind++)
		sums[kind] = g_checksum_new(types[kind]);
	for (;;)
	{
		if (cancel && g_atomic_int_get(cancel))
		{
			error = ECANCELED;
			break;
		}
		got = read(fd, buffer, 1 << 20);
		if (got < 0 && errno == EINTR)
			continue;
		if (got < 0)
		{
			error = errno;
			break;
		}
		if (got == 0)
			break;
		for (kind = 0; kind < CHECKSUM_KINDS; kind++)
			g_checksum_update(sums[kind], buffer, (gssize)got);
		done += (guint64)got;
		if (progress)
			progress(data, done);
	}
	close(fd);
	for (kind = 0; kind < CHECKSUM_KINDS; kind++)
	{
		if (!error)
			g_strlcpy(out->sum[kind], g_checksum_get_string(sums[kind]), sizeof(out->sum[kind]));
		g_checksum_free(sums[kind]);
	}
	g_free(buffer);
	return error;
}

char *checksum_line(const char *sum, const char *name)
{
	GString *line = g_string_new(0);
	const char *c;

	if (strpbrk(name, "\\\n"))
		g_string_append_c(line, '\\');
	g_string_append(line, sum);
	g_string_append(line, "  ");
	for (c = name; *c; c++)
	{
		if (*c == '\\')
			g_string_append(line, "\\\\");
		else if (*c == '\n')
			g_string_append(line, "\\n");
		else
			g_string_append_c(line, *c);
	}
	g_string_append_c(line, '\n');
	return g_string_free(line, FALSE);
}

int checksum_kind_of(const char *text)
{
	static const size_t lengths[CHECKSUM_KINDS] = {32, 40, 64, 128};
	size_t len = 0, start, rest;
	int kind;

	if (!text)
		return -1;
	while (g_ascii_isspace(text[len]))
		len++;
	start = len;
	while (g_ascii_isxdigit(text[len]))
		len++;
	for (rest = len; text[rest]; rest++)
		if (!g_ascii_isspace(text[rest]))
			return -1;
	for (kind = 0; kind < CHECKSUM_KINDS; kind++)
		if (len - start == lengths[kind])
			return kind;
	return -1;
}

const char *checksum_kind_name(int kind)
{
	return (kind >= 0 && kind < CHECKSUM_KINDS) ? names[kind] : "";
}

const char *checksum_kind_program(int kind)
{
	return (kind >= 0 && kind < CHECKSUM_KINDS) ? programs[kind] : "";
}
