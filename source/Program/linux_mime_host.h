/*

Directory Opus 5
AxRT (Linux) port: MIME types and icons of the Linux desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_MIME_HOST_H
#define LINUX_MIME_HOST_H

/* MIME type as GIO gives it: a directory, an empty file, the name's
   pattern, refined by the contents when they name a subclass of it, else
   the contents (magic, then a text or binary guess). data/len are the first
   bytes of the file; len < 0 when it could not be read. */
const char *mimehost_type(const char *name, int is_dir, int is_exec, long size, const unsigned char *data, int len);

/* The type and the types it is a kind of (shared-mime-info subclasses, and
   plain text for any text type), the type first; at most max, returns the
   count. The strings stay valid. */
int mimehost_supertypes(const char *mime, const char **out, int max);
/* Host path of a PNG copy, named *.info, of the theme icon for the type;
   returns 0 when the theme has no PNG icon for it */
int mimehost_icon_file(const char *mime, char *out, int outlen);

/* Theme file behind it (for checks) */
const char *mimehost_theme_file_for(const char *mime, char *out, int outlen);

#endif
