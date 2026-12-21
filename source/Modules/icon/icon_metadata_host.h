/*
Directory Opus 5
AxRT (Linux) port: editing metadata in Workbench icons
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef ICON_METADATA_HOST_H
#define ICON_METADATA_HOST_H

struct IconMetadata
{
	const char *default_tool; /* NULL keeps the old tool, "" removes it */
	const char *const *tools; /* NULL keeps the old list, otherwise NULL-terminated */
	unsigned int stack, mask, flags;
	int set_stack;
};

/* PNG icons cannot store the Workbench border and label flags. */
int iconhost_is_png(const char *file);

/* file is the host path including .info. Returns 1 on success, -1 for a
   PNG icon or 0 on error, with the reason in error (capacity bytes). */
int iconhost_write_metadata(const char *file, const struct IconMetadata *change, char *error, int capacity);

#endif
