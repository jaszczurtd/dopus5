/* The Linux parts of XADopus. AROS Public License 1.1. */
#ifndef XADOPUS_LINUX_H
#define XADOPUS_LINUX_H

/* XADopus_linux.c: archives that libarchive reads */
xadERROR xad_linux_open(struct xadArchiveInfo *info, const char *path);
ULONG xad_linux_protection(const struct xadFileInfo *file, BOOL directory);
/* Reading the archive fails once stop(arg) is TRUE, also while it skips the
   entries before the wanted one, which the output hook does not see. */
void xad_linux_stop(struct xadArchiveInfo *info, BOOL (*stop)(void *arg), void *arg);

/* XADopus_preview.c: the entries that Preview of the lister asks for */
struct xoData;
struct Message *xad_next_message(struct xoData *data);
void xad_wait_message(struct xoData *data);
void xad_end_previews(struct xoData *data);

#endif
