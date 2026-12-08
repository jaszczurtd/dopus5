/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_PANEL_H
#define DOPUS_LINUX_DIALOG_PANEL_H

#include <gtk/gtk.h>
#include "linux_dialog_host.h"

GtkWidget *dialog_panel_build(const struct DialogPanel *request);
void dialog_panel_update(GtkWidget *window, const char *line, char *(*utf8)(const char *));
gboolean dialog_request_drop(GtkWidget *widget, GdkDragContext *drag, gint x, gint y, guint time, gpointer unused);

#endif
