/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_LISTER_H
#define DOPUS_LINUX_DIALOG_LISTER_H

#include <gtk/gtk.h>
#include "linux_dialog_host.h"

/* A lister of GTK widgets (a panel of the kind DIALOG_PANEL_LISTER) for the
   Intuition window the request names as its parent, which stays unmapped
   and follows the place and size of this window. */
GtkWidget *dialog_lister_build(const struct DialogPanel *request);
/* One "panel-..." line of DOpus for it */
void dialog_lister_update(GtkWidget *window, const char *line);
/* The X window of the Intuition window the helper was started for, 0 for
   none (linux_dialog_helper.c) */
unsigned long dialog_parent_window(GdkDisplay *display);

#endif
