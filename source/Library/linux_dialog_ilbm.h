/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_ILBM_H
#define DOPUS_LINUX_DIALOG_ILBM_H

#include <gdk-pixbuf/gdk-pixbuf.h>

/* A standalone IFF ILBM for the GTK viewer. The returned RGBA pixbuf owns
   its pixels. NULL leaves other formats (including ANIM) to Show. */
GdkPixbuf *dialog_ilbm_decode(const guint8 *file, gsize length);

#endif
