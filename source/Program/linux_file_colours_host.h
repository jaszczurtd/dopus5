/*
Directory Opus 5
AxRT (Linux) port: colours of files and folders, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_FILE_COLOURS_HOST_H
#define LINUX_FILE_COLOURS_HOST_H

/* The colours the user gave to files and folders: absolute host paths
   (without a trailing "/") and colours 0xRRGGBB. The file of the table has
   one "RRGGBB path" line for each path, sorted by path; "#" starts a
   comment line. */
typedef struct ColourTable ColourTable;

ColourTable *colourhost_new(void);
void colourhost_free(ColourTable *table);
int colourhost_count(const ColourTable *table);

/* The colour of name in the host directory dir, -1 for none */
long colourhost_get(const ColourTable *table, const char *dir, const char *name);

/* Gives path the colour rgb: 1 when the table changed, 0 when path had that
   colour, -1 for a path that is not absolute or has a new line, and
   without memory */
int colourhost_set(ColourTable *table, const char *path, unsigned long rgb);

/* Clear Colour: forgets the colour of path alone; 1 when it had one */
int colourhost_unset(ColourTable *table, const char *path);

/* Forgets path and the paths below it: the number of paths forgotten */
int colourhost_remove(ColourTable *table, const char *path);

/* A rename: path from and the paths below it become to and the paths
   below to; the colours that to and the paths below it had go away. The
   number of paths moved, -1 without memory (the table stays). */
int colourhost_move(ColourTable *table, const char *from, const char *to);

/* After a whole read of the host directory dir: forgets the paths in dir,
   and below them, whose name exists() does not know (exists() returns 0
   for a name that is not in dir). The number of paths forgotten. */
int colourhost_prune(ColourTable *table, const char *dir, int (*exists)(const char *name, void *data), void *data);

/* Adds the lines of file to the table: 1 when read, also when the file is
   not there, 0 when it could not be read */
int colourhost_load(ColourTable *table, const char *file);

/* Writes the table to file through a new file in the same directory, which
   replaces it; removes file when the table is empty. 1 when written. */
int colourhost_save(const ColourTable *table, const char *file);

#endif
