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
/* The same at size pixels (the rows of a lister) */
int mimehost_icon_file_at_size(const char *mime, int size, char *out, int outlen);

/* The same for icon names of the theme (the first one the theme has wins,
   theme by theme as GTK looks), e.g. "drive-removable-media-usb",
   "drive-removable-media"; at most 8 names */
int mimehost_named_icon_file(const char *const names[], int count, char *out, int outlen);
int mimehost_named_icon_file_at_size(const char *const names[], int count, int size, char *out, int outlen);
/* The same for the icon of a desktop file (host path of a *.desktop): its
   Icon= key, an icon name of the theme or an image file; 0 when it has none */
int mimehost_desktop_icon(const char *desktop, char *out, int outlen);
/* The program (host path) that draws an icon the search above does not
   find, e.g. one the theme has only as SVG (dopus-dialog --icon); 0: none */
void mimehost_set_renderer(const char *program);
/* Optional preloading. Lookups still run the initialisation on demand if
   the worker could not start. Finish before shutting down the runtime. */
void mimehost_preload(void);
void mimehost_finish_preload(void);
/* Program that reads the same desktop preferences used to draw previews. */
void mimehost_set_thumbnail_helper(const char *program);
/* Has the icon theme changed since the last call? Icon lookups can detect
   changes as well, without consuming this notification. Pass a change of
   the XSettings manager or its serial. previews_changed reports a change
   to the desktop's thumbnail policy. */
int mimehost_theme_changed(int xsettings_changed, int *previews_changed);
/* Did mimehost_theme_changed() find another GTK theme of windows since the
   last call? */
int mimehost_gtk_theme_changed(void);
/* Has the renderer make the skins of the GTK theme (--scrollbar-theme) from
   the skin <source>, in the directory of the skins <beside>; 0: none */
int mimehost_make_skin(const char *source, const char *beside, char *out, size_t outlen);
void mimehost_render_loaded(const char *path);
void mimehost_render_cleanup(void);
/* Theme file behind it (for checks) */
const char *mimehost_theme_file_for(const char *mime, char *out, int outlen);

/* Remember the revision the desktop tried to load, even if its data could
   not be decoded. A missing path clears the previous revision. */
struct DesktopSidecar;
int mimehost_update_sidecar(struct DesktopSidecar **slot, const char *path);

#endif
