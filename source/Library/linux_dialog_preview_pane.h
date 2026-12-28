/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_PREVIEW_PANE_H
#define DOPUS_LINUX_DIALOG_PREVIEW_PANE_H

#include <gtk/gtk.h>

/* The preview of the selected files of a lister of GTK widgets: a section
   for each file or folder with its picture, film, text sample or folder
   counts above its details. The program dopus-preview reads the files, as
   it does for the preview of a lister of DOpus. */
typedef void (*DialogPreviewChanged)(gpointer data, gboolean row_icons);
GtkWidget *dialog_preview_pane_new(DialogPreviewChanged changed, gpointer data);
/* Icons for visible rows use the same workers even with the pane hidden.
   The caller owns the returned surface. NULL leaves the theme icon in place. */
cairo_surface_t *dialog_preview_pane_icon(GtkWidget *pane, const char *path, int size, guint64 revision);
void dialog_preview_pane_reset_icons(GtkWidget *pane);
/* The words of the pane in the language of DOpus, in the order of
   DialogPreviewWord; the pane copies them */
void dialog_preview_pane_words(GtkWidget *pane, char **words);
/* The files to show: host paths up to a NULL, of count selected ones. A
   file shown already keeps its section. */
void dialog_preview_pane_show(GtkWidget *pane, char **paths, unsigned int count);
/* What the pane shows, for the state of the lister: the number of its
   sections, how many of them have a picture, and the type of the first */
void dialog_preview_pane_state(GtkWidget *pane, GString *state);

#endif
