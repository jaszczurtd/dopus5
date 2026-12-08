/*

Directory Opus 5
AxRT (Linux) port: icons of the Linux desktop for files without an icon

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_MIME_H
#define LINUX_MIME_H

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
void lister_update_thumbnails(Lister *lister, BOOL scan);
BOOL backdrop_sidecar_changed(BackdropObject *object);
BOOL backdrop_thumbnail_update(BackdropInfo *info, BackdropObject *object, BOOL show);
#endif
/* The same with the image of the first of these icon names the Linux icon
   theme has (e.g. "drive-harddisk", "folder"); at most 8 names */
struct DiskObject *named_icon_apply(struct DiskObject *icon, const char *const names[], int count);

#endif
