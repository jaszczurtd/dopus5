/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_LISTER_VIEW_H
#define DOPUS_LINUX_LISTER_VIEW_H

/* A lister in Name mode shown by GTK widgets (the look ENVF_LINUX_GTK of
   the environment). Its Intuition window stays open and hidden: the lister
   works on it as ever, and a window of the dialog helper shows its state
   and sends back what the user does (Library/linux_dialog_lister.c). */

/* Does the lister, as it is now, open as such a window? */
BOOL linux_lister_view_wanted(Lister *lister);
/* The tag of OpenWindow() that hides the window of such a lister
   (WA_Hidden), TAG_IGNORE for any other lister */
ULONG linux_lister_view_tag(Lister *lister);
/* After the window opened: starts the view of a hidden one. Without the
   helper the lister is marked (view_failed) and opens again in the frame of
   the desktop. */
void linux_lister_view_open(Lister *lister);
void linux_lister_view_close(Lister *lister);
/* From the loop of the lister: what the user did, then what changed. A
   window that needs another look opens again. */
void linux_lister_view_poll(Lister *lister);
/* The window of the lister, or its view, to the front and active */
void linux_lister_view_activate(Lister *lister);
/* DoPopUpMenu() for a lister: in its view a menu of the desktop */
UWORD linux_lister_view_popup(Lister *lister, struct Window *window, PopUpMenu *menu, PopUpItem **sel_item, UWORD code);

#endif
