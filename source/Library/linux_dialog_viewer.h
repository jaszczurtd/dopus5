/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_VIEWER_H
#define DOPUS_LINUX_DIALOG_VIEWER_H

#include <gtk/gtk.h>
#include "linux_dialog_host.h"

GtkWidget *dialog_viewer_build(const struct DialogViewer *request, const char *charset);

#endif
