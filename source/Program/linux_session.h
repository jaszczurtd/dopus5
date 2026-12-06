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

struct SessionPanel
{
	UBYTE active;
	UBYTE view;
	char path[sizeof(((DirBuffer *)0)->buf_Path)];
};

// Last lister session of the current Environment. Each lister records its
// own window before it closes. The main task publishes the completed file.
void session_restore_listers(Cfg_Environment *env, struct MinList *listers);
void lister_new_from_session(Cfg_Lister *cfg, struct SessionPanel *panel);
ULONG session_init_panels(Lister *lister, ULONG flags);
BOOL session_restore_panel(Lister *lister);
void session_begin_listers(Cfg_Environment *env);
void session_record_lister(Lister *lister);
void session_end_listers(void);

/* Ends the task and removes the patch (before asl.library closes) */
void session_cleanup(void);

#endif
