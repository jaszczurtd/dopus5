/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_NAMECELL_H
#define DOPUS_LINUX_DIALOG_NAMECELL_H

#include <gtk/gtk.h>

/* The cell of a text in a lister of GTK widgets, for columns of a fixed
   width: a text cell that tells its height fast. The text of a name breaks
   into up to a number of rows and ends in an ellipsis when it is longer. */
GtkCellRenderer *dialog_name_cell_new(void);
/* The most rows of a name and the width of the cell they break at, in
   pixels. One row, or no width, is the text cell of GTK. */
void dialog_name_cell_wrap(GtkCellRenderer *cell, int rows, int width);

#endif
