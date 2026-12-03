/*
Directory Opus 5
AxRT (Linux) port: start at login (XDG autostart), host side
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

#endif
