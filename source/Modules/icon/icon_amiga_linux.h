/* Directory Opus 5, AxRT (Linux) port. */
#ifndef ICON_AMIGA_LINUX_H
#define ICON_AMIGA_LINUX_H

#include "../../Library/linux_dialog_host.h"

short icon_info_amiga(icon_data *data, const char *name, BOOL next);
void native_text(struct DialogField *field, const char *label, const char *text);
int native_ipc(DialogHost *dialog, void *context);
BOOL native_message(icon_data *data, const char *program, const char *title, const char *message, BOOL latin2);
BOOL icon_form_image(struct DiskObject *icon, BOOL selected, struct DialogField *field, UBYTE **pixels, ULONG **argb);

#endif
