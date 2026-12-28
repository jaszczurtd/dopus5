/* Key Finder's capture field in the GTK helper. */
#ifndef DOPUS_LINUX_DIALOG_KEY_H
#define DOPUS_LINUX_DIALOG_KEY_H

#include <gtk/gtk.h>

void finder_key_focus(GtkWidget *entry);
int finder_key_event(GdkEventKey *event);
/* The Amiga raw code of the key of the event, -1 for none */
int dialog_key_rawcode(GdkEventKey *event);

#endif
