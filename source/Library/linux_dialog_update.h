/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_UPDATE_H
#define DOPUS_LINUX_DIALOG_UPDATE_H

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>

/* The check for a new version of Linux Opus in the helper of the tray icon:
   GitHub's list of releases at the start and once a day, and a bubble of
   the desktop (org.freedesktop.Notifications on bus) once for each newer
   release, open for 30 s; a click on it opens the page of the release with
   xdg-open. running is the version of DOpus, state the host path of the
   file of the check (DOpus5:System/update-check); on starts it or leaves it
   off, icon (may be NULL) is the picture of the bubble. Does nothing
   without running or state, or while DOPUS_UPDATE_URL is empty or not
   https:// (http://127.0.0.1 for the tests). */
void dialog_update_start(GDBusConnection *bus, const char *running, const char *state, gboolean on, GdkPixbuf *icon);

/* The check turned on or off (Environment); off stops a request that runs */
void dialog_update_switch(gboolean on);

/* Stops the check and closes the bubble */
void dialog_update_stop(void);

#endif
