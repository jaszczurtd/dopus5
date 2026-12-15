/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_CONSOLE_H
#define DOPUS_LINUX_DIALOG_CONSOLE_H

#include <gtk/gtk.h>

/* The console of the DOpus CLI (Eliza): a dialog with one text view that
   shows text (UTF-8) and takes the line typed after it. Return or Enter
   sends that line to DOpus as "line <hex>" (at most CONSOLE_LINE_MAX bytes
   of UTF-8, as the CLI keeps). */
#define CONSOLE_LINE_MAX 255
GtkWidget *dialog_console_build(const char *title, const char *text);

/* "console-text <hex>" from DOpus: text it writes, before the line being
   typed; utf8 converts it from the code page of DOpus's fonts */
void dialog_console_write(const char *hex, char *(*utf8)(const char *));

#endif
