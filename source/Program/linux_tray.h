/*

Directory Opus 5
AxRT (Linux) port: the icon of DOpus in the tray of the desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_TRAY_H
#define LINUX_TRAY_H

/* Starts the task of the icon (after the display opened): the entries of its
   menu run the items of the same name in the menus of the screen, a click
   on it MENU_SHOW_LISTERS */
void tray_init(void);

/* Ends the task and takes the icon away (first thing at quit) */
void tray_cleanup(void);

/* The check for a new version in the helper of the icon follows the
   environment (ENVF_LINUX_NO_UPDATE_CHECK); main process */
void tray_update_check(void);

#endif
