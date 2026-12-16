/*

Directory Opus 5
AxRT (Linux) port: the space of a disk as a pie, in the forms of dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_DIALOG_PIE_H
#define DOPUS_LINUX_DIALOG_PIE_H

#include <gtk/gtk.h>

/* A pie as one flat solid seen from above at a slant, with the colours of
   the Disk Info of DOpus: the used part red, the free part a blue slice of
   it towards the viewer. Beside it a key: a square of each colour, the name
   of the part and its amount as text that can be selected and copied.
   used_permille is the used part in tenths of a percent, 0 to 1000; a part
   that is not 0 shows as at least 1%. used_text and free_text (UTF-8) are
   "<name>\t<amount>"; without a tab the whole text is the name. */
GtkWidget *dialog_pie_new(int used_permille, const char *used_text, const char *free_text);

/* A value shown as text, not in a field: it can be selected and copied
   (Tab reaches it, Ctrl+A selects it), and a long value wraps (UTF-8). The
   labels of the helper no longer select their text when they get the
   keyboard. */
GtkWidget *dialog_value_label(const char *text);

#endif
