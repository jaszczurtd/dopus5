/*
Directory Opus 5
AxRT (Linux) port: the desktop entry of the launcher: start at login (XDG
autostart) and the program for folders, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_AUTOSTART_HOST_H
#define LINUX_AUTOSTART_HOST_H

/* Start at login of the desktop entry that run-dopus names in
   DOPUS_AUTOSTART_ENTRY: an absolute path to a readable .desktop file, the
   menu entry of a system installation or the entry of a run directory. The
   session starts an entry of that file name from the user's autostart
   directory, $XDG_CONFIG_HOME/autostart (else $HOME/.config/autostart), or
   else from the first autostart directory of $XDG_CONFIG_DIRS (else
   /etc/xdg) that has one, where the package puts it. Hidden=true or
   X-<desktop>-Autostart-enabled=false in its [Desktop Entry] group (the
   Startup Applications of MATE and GNOME write the latter) turns it off. */

/* 1 when the session starts the entry, 0 when it does not, -1 when no
   entry is named (DOpus did not start through run-dopus) */
int autostarthost_state(void);

/* Makes on (1) or off (0) the user's choice: a copy of the entry in the
   user's autostart directory, made atomically; for off, the copy has
   Hidden=true when a system directory would start the entry, otherwise the
   user's copy goes. 1 on success; otherwise 0 and the reason in error
   (len bytes, cut to fit). */
int autostarthost_set(int on, char *error, int len);

/* The program for folders: Linux Opus opens the folders of the programs of
   the desktop (type inode/directory) when its entry comes first in the
   value of the type in the group [Default Applications] of the user's
   mimeapps.list ($XDG_CONFIG_HOME, else $HOME/.config). The entry is the
   one DOPUS_AUTOSTART_ENTRY names: by its file name when it lies in an
   applications directory of the desktop ($XDG_DATA_HOME, $XDG_DATA_DIRS),
   else (a run directory) through a copy in the user's applications
   directory that the menus do not show (NoDisplay=true). */

/* 1 when Linux Opus opens folders, 0 when it does not, -1 when no entry is
   named */
int foldershost_state(void);

/* Makes Linux Opus the program for folders (on 1) or not (0). On keeps the
   value the type had in dopus5/folders-previous of the configuration
   directory; off puts that value back while the type still names Linux
   Opus (no value: no key) and removes the copy of a run directory. 1 on
   success; otherwise 0 and the reason in error (len bytes, cut to fit). */
int foldershost_set(int on, char *error, int len);

#endif
