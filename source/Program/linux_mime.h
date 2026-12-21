/*

Directory Opus 5
AxRT (Linux) port: icons of the Linux desktop for files without an icon

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_MIME_H
#define LINUX_MIME_H

void mime_icons_preload(void);
void mime_icons_init(void);
void mime_icons_cleanup(void);

/* The icon (a default or filetype icon for name, owned by the caller) with
   the image of the Linux icon theme for the file's MIME type: a new icon
   that replaces it (the old one is freed), or the icon itself when the
   theme has no image for the type. */
struct DiskObject *mime_icon_apply(char *name, struct DiskObject *icon);
/* The system folder image for this drawer, assign or cached directory. */
struct DiskObject *directory_icon_apply(const char *name, struct DiskObject *icon);
#ifdef DOPUS_AXRT
struct MimeIconPixels
{
	ULONG *argb;
	ULONG width, height;
};

/* The themed folder image at lister row size, owned by the shared image cache. */
const struct MimeIconPixels *mime_list_icon(short size, BOOL drive);
/* The assign image at lister row size: the folder with the link emblem of
   the theme in its corner (the folder alone when the theme has no emblem);
   kept until DOpus quits. */
const struct MimeIconPixels *mime_list_assign_icon(short size);
/* Can the text view show theme icons at all? */
BOOL mime_list_icons_available(void);
/* The MIME type of a file by its name alone (no file is read, so a lister
   can ask for every row): a static string of the MIME database. exec: the
   file is executable, for a name without a known pattern. */
const char *mime_name_type(const char *name, BOOL exec);
/* The theme image of a MIME type at lister row size, like mime_list_icon(). */
const struct MimeIconPixels *mime_list_type_icon(const char *mime, short size);
void lister_update_thumbnails(Lister *lister, BOOL scan);
BOOL backdrop_sidecar_changed(BackdropObject *object);
BOOL backdrop_thumbnail_update(BackdropInfo *info, BackdropObject *object, BOOL show);
#endif
/* The same with the image of the first of these icon names the Linux icon
   theme has (e.g. "drive-harddisk", "folder"); at most 8 names */
struct DiskObject *named_icon_apply(struct DiskObject *icon, const char *const names[], int count);

#endif
