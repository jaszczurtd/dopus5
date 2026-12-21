/*

Directory Opus 5
AxRT (Linux) port: places of the desktop's file managers (bookmarks of GTK,
mounts of GVfs, recently used files), host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_PLACES_DESKTOP_HOST_H
#define LINUX_PLACES_DESKTOP_HOST_H

/* Called with the name and the host path of each place found */
typedef void (*PlacesHostAdd)(void *data, const char *name, const char *path);

/* The bookmarks of the GTK file chooser and of Caja, Nemo and Nautilus:
   file, or with NULL $XDG_CONFIG_HOME/gtk-3.0/bookmarks (else
   $HOME/.config/gtk-3.0/bookmarks). Each local one ("file:///path label")
   gives its label, or the last part of its path, with a dash for a colon or
   slash, and its path, decoded; other locations (sftp:// ...) are left out.
   Returns the count. */
int placeshost_bookmarks(const char *file, PlacesHostAdd add, void *data);

/* The network locations GVfs mounted (FUSE directories in dir, or with NULL
   in $XDG_RUNTIME_DIR/gvfs, else /run/user/<uid>/gvfs): each gives a name
   of its kind and server and its path. Returns the count. */
int placeshost_gvfs(const char *dir, PlacesHostAdd add, void *data);

/* The name of a mount of GVfs: "sftp example.com" for
   "sftp:host=example.com,user=bob", "smb nas photos" for
   "smb-share:server=nas,share=photos"; the directory name itself when it
   has no kind. */
void placeshost_gvfs_name(const char *mount, char *out, int len);

/* Prepare the directory for the assign without reading the XBEL file or
   checking the targets of its links. */
int placeshost_recent_dir(const char *dir, char *out, int len);

/* Recently used files: dir (made, with NULL $XDG_CACHE_HOME/dopus5/recent,
   else $HOME/.cache/dopus5/recent; it has to belong to the user) holds a symbolic link to each of the newest local
   files (at most max) that the desktop's xbel file (with NULL $XDG_DATA_HOME/recently-used.xbel, else
   $HOME/.local/share/recently-used.xbel) names and that exist, under the
   file's name (" (2)" ... for a name taken). Made again only when the xbel
   file changed. Writes the directory to out; returns 1 when it is there. */
int placeshost_recent(const char *xbel, const char *dir, int max, char *out, int len);

#endif
