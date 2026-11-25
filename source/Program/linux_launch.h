/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_LAUNCH_H
#define DOPUS_LINUX_LAUNCH_H

#ifdef DOPUS_AXRT
// Host path of a file or drawer on the Linux file system (ROOT:); FALSE for
// one elsewhere (RAM Disk:) or a path longer than len
BOOL linux_host_path(const char *name, char *out, LONG len);

// Host path of a DOpus name: the host path of its drawer and the name, so a
// soft link stays the link and a name that does not exist (yet) has one; a
// trailing "/" stays. FALSE for "" or a drawer without a host path
BOOL linux_host_name(const char *name, char *out, LONG len);

// Appends text to a command line of the Linux shell, quoted for the place in
// buf where it lands (outside quotes: '...'; in '...': ' escaped; in
// "...": " \ $ ` escaped; within a command substitution, $(...) or `...`,
// as outside quotes again). Returns the length added, or -1 (buf unchanged)
// when buf would pass max characters. start receives where the text begins,
// closed whether a closing quote follows it
int linux_shell_quote(char *buf, int max, const char *text, short *start, BOOL *closed);

// Shell instructions (function_parse.c): appends a name or path that a
// function code puts into a command line of the Linux shell, quoted as with
// linux_shell_quote(). path (or 0) and name (or 0) form a DOpus name; with
// path, or with a volume in the name, its host path goes in, a name alone
// stays relative ("./" before a leading "-"); slash adds "/". Returns the
// length added, -1 (buf unchanged) when buf would pass max characters, -2
// when the name is empty or has no host path
int linux_shell_add(char *buf, int max, const char *path, const char *name, BOOL slash, short *start, BOOL *closed);

// Variables of a command line of the shell: DOPUS_SOURCE and DOPUS_DEST,
// host directories ("" without one). vars gets the list, ending with 0; buf
// holds the texts (2 * 1024 + 32 bytes)
void linux_command_vars(char **vars, char *buf, const char *source, const char *dest);

// The terminal of the settings (Environment, Terminal): its command, copied
// into program (empty or "CON:": the terminal of the desktop), and whether
// it stays open after a command
void linux_terminal_setting(char *program, LONG len, BOOL *keep_open);

	// Results of linux_open_file()
	#define LINUX_OPEN_ELSEWHERE 0	// not handed over: DOpus reads the file
	#define LINUX_OPEN_STARTED 1	// a Linux program has it
	#define LINUX_OPEN_UNKNOWN 2	// the desktop has no program for its type

// Opens a file with the Linux desktop: a Linux program or script runs, a
// file of a type that the desktop has a program for goes to it (xdg-open).
// LINUX_OPEN_ELSEWHERE for a file that is not on the Linux file system or
// is not a plain file, an AxRT program, and a file that could not be handed
// over.
short linux_open_file(const char *name);

// Runs a Linux program or script as a Linux process; FALSE for anything
// else (an AxRT program, a document) and when it could not be started
BOOL linux_run_native(const char *name);

// Execute Command: runs a command line of the Linux shell (/bin/sh -c) in
// the directory of the source lister (the home directory without a source
// lister), in the background, or with terminal in the terminal of the
// desktop, which stays open with the output. $DOPUS_SOURCE and $DOPUS_DEST
// hold the host directories of the source and destination listers. FALSE
// (and a beep) when it could not start, and when the source lister shows
// no host directory (an FTP site, a RAM Disk: in memory)
BOOL linux_execute(const char *command, BOOL terminal);

// NewShell: the terminal of the desktop, in the directory of the source
// lister as with linux_execute()
BOOL linux_new_shell(void);

	// Results of linux_open_with()
	#define LINUX_OPENWITH_OTHER 0	// ask for another program (the file requester)
	#define LINUX_OPENWITH_DONE 1	// started, or cancelled

// "Open With" on a file of the Linux file system, as a Linux file manager
// offers it: the applications the Linux desktop has for its type, the
// default one first, then "More applications..." and "Other..."; without
// such applications (or for "More applications...") all the applications
// that open files, sorted, and "Other...". A chosen application starts on
// the file in its drawer and joins the Open With list as its desktop file.
// LINUX_OPENWITH_OTHER for "Other...", for a file elsewhere and when the
// desktop has no application at all.
short linux_open_with(struct Window *window, const char *name, const char *title);

// Label of an Open With list entry that is the desktop file of an
// application: its name, allocated from memory (a memory handle); 0 for
// other entries
char *linux_open_with_label(const char *program, APTR memory);

// Opens a file with a program from the Open With list or the requester when
// it is a Linux program or the desktop file of an application; FALSE for an
// AxRT program and when it could not be started
BOOL linux_open_with_app(const char *program, const char *name);
#endif

#endif
