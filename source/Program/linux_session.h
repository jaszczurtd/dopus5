/*

Directory Opus 5
AxRT (Linux) port: signals and mounts of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SESSION_H
#define LINUX_SESSION_H

/* Catches the signals; as early as possible, before the start-up picture */
void session_init_signals(void);

/* Starts the task that turns them into a quit command and changes of the
   mount table into a refresh of places and desktop disks (after the IPC
   set-up); a signal that came before waits for it. Patches AslRequest(), so
   that after a signal no ASL requester keeps a process from quitting. */
void session_init(void);

/* Ends the task and removes the patch (before asl.library closes) */
void session_cleanup(void);

#endif
