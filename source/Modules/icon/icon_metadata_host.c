/*
Directory Opus 5
AxRT (Linux) port: editing metadata in Workbench icons
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#define _GNU_SOURCE
#include <endian.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include "icon_metadata_host.h"
#include "../../Library/linux_dialog_tooltypes.h"

/* DiskObjectDesc and IconDesc in AxRuntime's icon/diskobjio.c describe a
   32-bit big-endian file, independent of the host's pointers and padding. */
enum {
	GADGET_FLAGS = 16,
	RENDER = 22,
	SELECT_RENDER = 26,
	USER_DATA = 44,
	DEFAULT_TOOL = 50,
	TOOL_TYPES = 54,
	DRAWER = 66,
	TOOL_WINDOW = 70,
	STACK = 74,
	HEADER_SIZE = 78
};

static const unsigned char png_signature[] = "\x89PNG\r\n\x1a\n";

int iconhost_is_png(const char *file)
{
	unsigned char header[sizeof(png_signature) - 1];
	FILE *in = fopen(file, "re");
	if (!in)
		return 0;
	int png = fread(header, 1, sizeof(header), in) == sizeof(header) && !memcmp(header, png_signature, sizeof(header));
	fclose(in);
	return png;
}

static uint16_t word(const unsigned char *p)
{
	return ((uint16_t)p[0] << 8) | p[1];
}

static uint32_t number(const unsigned char *p)
{
	return ((uint32_t)word(p) << 16) | word(p + 2);
}

static void put_number(unsigned char *p, uint32_t n)
{
	n = htobe32(n);
	memcpy(p, &n, sizeof(n));
}

/* The old pointer values are presence flags. Keep the original bytes of
   a pointer which remains present. */
static void present(unsigned char *p, int value)
{
	if (!!number(p) != !!value)
		put_number(p, value ? 1 : 0);
}

static int invalid(void)
{
	errno = EBADMSG;
	return 0;
}

static int read_bytes(FILE *in, void *data, size_t size)
{
	if (fread(data, 1, size, in) == size)
		return 1;
	return ferror(in) ? 0 : invalid();
}

static int transfer(FILE *in, FILE *out, uint64_t size)
{
	unsigned char buffer[4096];
	while (size)
	{
		size_t n = size < sizeof(buffer) ? (size_t)size : sizeof(buffer);
		if (!read_bytes(in, buffer, n) || (out && fwrite(buffer, 1, n, out) != n))
			return 0;
		size -= n;
	}
	return 1;
}

static int planar_image(FILE *in, FILE *out)
{
	unsigned char image[20];
	if (!read_bytes(in, image, sizeof(image)))
		return 0;
	unsigned int width = word(image + 4), height = word(image + 6), depth = word(image + 8);
	if (width > INT16_MAX || height > INT16_MAX || depth > INT16_MAX)
		return invalid();
	uint64_t bytes = ((width + 15) / 16) * 2ULL * height * depth;
	return fwrite(image, 1, sizeof(image), out) == sizeof(image) && transfer(in, out, bytes);
}

static int write_string(FILE *out, const char *text)
{
	size_t n = strlen(text) + 1;
	if (n > UINT32_MAX)
		return invalid();
	uint32_t size = htobe32(n);
	return fwrite(&size, sizeof(size), 1, out) && fwrite(text, 1, n, out) == n;
}

/* Strings include the final NUL. A small prefix identifies image lines
   even in icons without a marker. Never allocate a file-supplied length. */
static int old_string(FILE *in, FILE *out, uint32_t *images)
{
	uint32_t size;
	char prefix[sizeof(NEWICONS_MARKER) + 1];
	if (!read_bytes(in, &size, sizeof(size)))
		return 0;
	if (!size)
		return invalid();
	uint32_t n = be32toh(size) - 1;
	size_t sample = n < sizeof(NEWICONS_MARKER) ? n : sizeof(NEWICONS_MARKER);
	if (!read_bytes(in, prefix, sample))
		return 0;
	prefix[sample] = 0;
	if (images)
	{
		/* The editor hides everything from the first image line on. */
		if (*images || icon_tool_is_image(prefix))
			++*images;
		else
			out = NULL;
	}
	if (out && (!fwrite(&size, sizeof(size), 1, out) || fwrite(prefix, 1, sample, out) != sample))
		return 0;
	if (!transfer(in, out, n - sample))
		return 0;
	if (fgetc(in) != 0)
		return invalid();
	return !out || fputc(0, out) != EOF;
}

static int tool_count(FILE *in, uint32_t *count)
{
	uint32_t size;
	if (!read_bytes(in, &size, sizeof(size)))
		return 0;
	size = be32toh(size);
	if (size < 4 || size % 4)
		return invalid();
	*count = size / 4 - 1;
	return 1;
}

static int finish_tool_array(FILE *out, off_t start, uint64_t count)
{
	if (count >= UINT32_MAX / 4)
		return invalid();
	uint32_t size = htobe32((count + 1) * 4);
	off_t end = ftello(out);
	return end >= 0 && !fseeko(out, start, SEEK_SET) && fwrite(&size, sizeof(size), 1, out) &&
		   !fseeko(out, end, SEEK_SET);
}

static int tool_types(FILE *in, FILE *out, unsigned char *field, const char *const *tools)
{
	uint32_t old = 0, images = 0;
	uint64_t count = 0;
	if (number(field))
	{
		if (!tool_count(in, &old))
			return 0;
	}
	else if (!tools)
		return 1;

	/* Reserve the array size until we have counted the image lines. */
	off_t start = ftello(out);
	if (start < 0 || fseeko(out, 4, SEEK_CUR))
		return 0;
	while (tools && tools[count])
		if (!write_string(out, tools[count++]))
			return 0;
	for (uint32_t i = 0; i < old; ++i)
		if (!old_string(in, out, tools ? &images : NULL))
			return 0;
	count += tools ? images : old;
	if (!count && tools)
	{
		present(field, 0);
		return !fseeko(out, start, SEEK_SET);
	}
	present(field, 1);
	return finish_tool_array(out, start, count);
}

static int copy_images(FILE *in, FILE *out, const unsigned char *header)
{
	unsigned int flags = word(header + GADGET_FLAGS);
	if (number(header + DRAWER) && !transfer(in, out, 56))
		return 0;
	if ((number(header + RENDER) || (flags & 4)) && !planar_image(in, out))
		return 0;
	if ((number(header + SELECT_RENDER) || (flags & 3) == 2) && !planar_image(in, out))
		return 0;
	return 1;
}

static int default_tool(FILE *in, FILE *out, unsigned char *field, const char *tool)
{
	if (number(field) && !old_string(in, tool ? NULL : out, NULL))
		return 0;
	if (!tool)
		return 1;
	present(field, *tool);
	return !*tool || write_string(out, tool);
}

/* Leave the planar images, tool window, drawer extension, FORM ICON and
   any further vendor data in their original representation. */
static int rewrite(FILE *in, FILE *out, off_t length, unsigned char *header, const struct IconMetadata *change)
{
	uint32_t user = number(header + USER_DATA);
	if (fseeko(out, HEADER_SIZE, SEEK_SET) || !copy_images(in, out, header) ||
		!default_tool(in, out, header + DEFAULT_TOOL, change->default_tool) ||
		!tool_types(in, out, header + TOOL_TYPES, change->tools))
		return 0;
	if ((number(header + TOOL_WINDOW) && !old_string(in, out, NULL)) ||
		(number(header + DRAWER) && (user & 255) == 1 && !transfer(in, out, 6)))
		return 0;

	off_t pos = ftello(in);
	if (pos > length)
		return invalid();
	if (pos < 0 || !transfer(in, out, length - pos))
		return 0;
	put_number(header + USER_DATA, (user & ~change->mask) | (change->flags & change->mask));
	if (change->set_stack)
		put_number(header + STACK, change->stack);
	return !fseeko(out, 0, SEEK_SET) && fwrite(header, 1, HEADER_SIZE, out) == HEADER_SIZE;
}

static int copy_xattrs(int from, int to)
{
	ssize_t size = flistxattr(from, NULL, 0);
	if (size <= 0)
		return !size || errno == ENOTSUP;
	char *names = malloc(size + XATTR_SIZE_MAX);
	if (!names)
		return 0;
	char *value = names + size;
	size = flistxattr(from, names, size);
	int ok = size >= 0;
	for (char *name = names; ok && name < names + size; name += strlen(name) + 1)
	{
		ssize_t n = fgetxattr(from, name, value, XATTR_SIZE_MAX);
		ok = n >= 0 && !fsetxattr(to, name, value, n, 0);
	}
	free(names);
	return ok;
}

/* Remove any ACL inherited from the directory before restoring the mode
   and ACL of the original file. */
static int attributes(int from, int to, const struct stat *st)
{
	struct stat temp;
	if (fstat(to, &temp))
		return 0;
	if ((temp.st_uid != st->st_uid || temp.st_gid != st->st_gid) && fchown(to, st->st_uid, st->st_gid))
		return 0;
	if (fremovexattr(to, "system.posix_acl_access") && errno != ENODATA && errno != ENOTSUP)
		return 0;
	return !fchmod(to, st->st_mode & 07777) && copy_xattrs(from, to);
}

static int unchanged(const char *file, const struct stat *original)
{
	struct stat now;
	if (lstat(file, &now))
		return 0;
	if (now.st_dev == original->st_dev && now.st_ino == original->st_ino &&
		now.st_ctim.tv_sec == original->st_ctim.tv_sec && now.st_ctim.tv_nsec == original->st_ctim.tv_nsec)
		return 1;
	errno = ESTALE;
	return 0;
}

static int write_temp(FILE *in, int fd, const struct stat *st, unsigned char *header, const struct IconMetadata *change)
{
	FILE *out = fdopen(fd, "wb");
	if (!out)
	{
		close(fd);
		return 0;
	}
	int ok =
		rewrite(in, out, st->st_size, header, change) && !fflush(out) && attributes(fileno(in), fd, st) && !fsync(fd);
	int reason = errno;
	if (fclose(out) && ok)
		return 0;
	errno = reason;
	return ok;
}

static int save_icon(FILE *in, const char *path, const struct IconMetadata *change)
{
	unsigned char header[HEADER_SIZE];
	struct stat st;
	if (fstat(fileno(in), &st))
		return 0;
	if (!S_ISREG(st.st_mode) || !read_bytes(in, header, 8))
		return invalid();
	if (!memcmp(header, png_signature, sizeof(png_signature) - 1))
		return -1;
	if (word(header) != 0xe310 || !read_bytes(in, header + 8, HEADER_SIZE - 8))
		return invalid();

	char *temp;
	if (asprintf(&temp, "%.*s.dopus-icon-XXXXXX", (int)(strrchr(path, '/') + 1 - path), path) < 0)
		return 0;
	int fd = mkostemp(temp, O_CLOEXEC);
	int ok = fd >= 0 && write_temp(in, fd, &st, header, change) && unchanged(path, &st) && !rename(temp, path);
	int reason = errno;
	if (!ok && fd >= 0)
		unlink(temp);
	free(temp);
	errno = reason;
	return ok;
}

int iconhost_write_metadata(const char *file, const struct IconMetadata *change, char *error, int capacity)
{
	/* Follow a symbolic link to the icon. Replace the target in its own
	   directory and require write access to the existing file. */
	char *path = realpath(file, NULL);
	FILE *in = path ? fopen(path, "r+e") : NULL;
	int result = in ? save_icon(in, path, change) : 0;
	if (!result && error && capacity > 0)
		snprintf(error, capacity, "%s", errno == EBADMSG ? "Invalid or incomplete Workbench icon." : strerror(errno));
	if (in)
		fclose(in);
	free(path);
	return result;
}
