/*

Directory Opus 5
AxRT (Linux) port: the scroll bars of the GTK theme in the skin of AxRT

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SCROLLBAR_THEME_H
#define LINUX_SCROLLBAR_THEME_H

/* dopus-dialog --scrollbar-theme <cache directory> <source skin>: a copy of
   the skin of the AxRT decorator <source skin> (a host directory with
   System/Config) whose scroll bars, arrows and size gadget the current GTK
   theme draws. The copy goes to <cache directory>/scrollbars-<hash> and its
   path to standard output. Its SCROLLBAR_THEME_GTK is a second skin, for the
   look GTK. Exit status 0 when written, 1 on failure, 2 for
   bad arguments. Host code (no AxRT); needs a display for GTK. */
int scrollbar_theme_main(int argc, char **argv);

/* The key of System/Config that tells DOpus whether the scroll bars in the
   borders of its windows have arrows: "Yes" or "No". A skin without it (the
   skin of AxRT) has arrows. */
#define SCROLLBAR_THEME_ARROWS_KEY "ScrollArrows"

/* The skin of the look GTK, below the other one: the same scroll bars, and
   window frames in the colour the theme gives a window */
#define SCROLLBAR_THEME_GTK "GTK"

/* The key of its System/Config with the colours of the theme for the listers
   DOpus draws: RRGGBB of the list, its text, a selected row, its text, the
   window, its text, a border, the column titles, a button, a tooltip and its
   text */
#define LISTER_THEME_COLOURS_KEY "ListerColours"

#endif
