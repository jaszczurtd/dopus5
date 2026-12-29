/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_SKIN_H
#define DOPUS_LINUX_SKIN_H

/* The skins of the window frames and scroll bars, which dopus-dialog
   --scrollbar-theme makes from the GTK theme: one for the looks Amiga and
   Mixed, one for the look GTK. run-dopus starts the runtime with the first;
   DOpus changes to the other with the look, and to new ones with the theme.
   With a skin chosen by the user (AXRT_THEME) nothing here does anything. */

/* Main process, before the first display_open() */
void linux_skin_init(void);

/* Main process: shows the skin of the look the listers have now. TRUE when
   it was another one until now. */
BOOL linux_skin_show(void);

/* The path of System/Config in the newest skin for the look GTK */
BOOL linux_skin_colours(char *path, ULONG size);

/* The session task, every 2 s: has the skins of a new theme made and
   MAINCMD_NEW_SKIN sent to the main process, which calls linux_skin_change() */
void linux_skin_poll(void);
void linux_skin_change(void);

#endif
