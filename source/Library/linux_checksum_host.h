/*

Directory Opus 5
AxRT (Linux) port: checksums of files (dopus-dialog --checksum), host code

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_CHECKSUM_HOST_H
#define LINUX_CHECKSUM_HOST_H

#include <glib.h>

/* The sums of a file, in the order of the window's Algorithm list */
enum { CHECKSUM_MD5, CHECKSUM_SHA1, CHECKSUM_SHA256, CHECKSUM_SHA512, CHECKSUM_KINDS };

/* Lower-case hex digits of each sum (SHA-512 has 128) */
typedef struct
{
	char sum[CHECKSUM_KINDS][129];
} ChecksumSet;

/* Reads the file at path once and fills every sum of out. progress (may be
   NULL) gets the bytes read so far after each block; a non-zero *cancel
   (cancel may be NULL) stops the reading. Returns 0, ECANCELED, EISDIR for
   a directory, or the errno of the failed open or read. */
int checksum_file(const char *path,
				  ChecksumSet *out,
				  volatile gint *cancel,
				  void (*progress)(void *data, guint64 done),
				  void *data);

/* The line of a sum as sha256sum prints it and sha256sum -c reads it:
   "<sum>  <name>\n"; a name with a backslash or a new line gets a backslash
   before the sum and those characters escaped (\\, \n). Free with g_free. */
char *checksum_line(const char *sum, const char *name);

/* The kind of sum a text is (its length in hex digits; spaces around it
   and upper case allowed), -1 when it is none */
int checksum_kind_of(const char *text);

/* The name of a kind of sum ("SHA-256"), and its program ("sha256sum") */
const char *checksum_kind_name(int kind);
const char *checksum_kind_program(int kind);

#endif
