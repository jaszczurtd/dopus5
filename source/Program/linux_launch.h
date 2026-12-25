/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_LAUNCH_H
#define DOPUS_LINUX_LAUNCH_H

#ifdef DOPUS_AXRT
	#include <dopus/linux_names.h>

// Host path of a file or drawer on the Linux file system (ROOT:); FALSE for
// one elsewhere (RAM Disk:) or a path longer than len
BOOL linux_host_path(const char *name, char *out, LONG len);

// The full name of a directory entry that came in a FileInfoBlock: the
// runtime cuts names there at 107 characters (MAXFILENAMELENGTH - 1), Linux
// names are up to 255 bytes. Use the position from ExNext when available.
// 1: expanded into out, 0: name is whole, -1: cannot identify the entry.
int linux_full_name(BPTR dir, const char *dir_name, const char *name, IPTR position, char *out, LONG size);

// A path from NameFromLock() made whole: NameFromLock() takes the names of
// the drawers from FileInfoBlocks, cut at 107 characters, and each name of
// that length becomes the longer name of its drawer on the host that starts
// with it. 1: expanded, 0: unchanged, -1: not resolvable or does not fit.
int linux_whole_path(char *path, LONG size);
BOOL linux_existing_directory(const char *name);

// The Linux directory that a buffer shows, "" when it shows something else.
// root is of the size of buf_ExpandedPath. Neither needs a file system lock
const char *linux_buffer_dir(const DirBuffer *buffer, char *root);

// Host path of a DOpus name: the host path of its drawer and the name, so a
// soft link stays the link and a name that does not exist (yet) has one; a
// trailing "/" stays. FALSE for "" or a drawer without a host path
BOOL linux_host_name(const char *name, char *out, LONG len);

// Sets the permissions of Linux (07777) of a DOpus name, which SetProtection()
// cannot do with the set-ID bits. FALSE with the error in IoErr()
BOOL linux_set_mode(const char *name, UWORD mode);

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
// holds the texts (2 * DOPUS_PATH_SIZE + 32 bytes)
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
// Windows program runs with Wine when it is installed, a file of a type that
// the desktop has a program for goes to it (xdg-open).
// LINUX_OPEN_ELSEWHERE for a file that is not on the Linux file system or
// is not a plain file, an AxRT program, and a file that could not be handed
// over.
short linux_open_file(const char *name);

// Open a Linux video. Other files are left to the Play module.
short linux_open_video(const char *name);

// Runs a Linux program or script as a Linux process, a Windows program with
// Wine when it is installed; FALSE for anything else (an AxRT program, a
// document) and when it could not be started
BOOL linux_run_native(const char *name);

// Execute Command: runs a command line of the Linux shell (/bin/sh -c) in
// the directory of the source lister (the home directory without a source
// lister), in the background, or with terminal in the terminal of the
// desktop, which stays open with the output. $DOPUS_SOURCE and $DOPUS_DEST
// hold the host directories of the source and destination listers. FALSE
// (and a beep) when it could not start, and when the source lister shows
// no host directory (an FTP site, a RAM Disk: in memory)
BOOL linux_execute(const char *command, BOOL terminal);

// NewShell of the menu of the screen: the terminal of the desktop in the
// home directory, with $DOPUS_SOURCE and $DOPUS_DEST as with
// linux_execute() (the CLI of listers and buttons starts in the directory of
// the source lister). FALSE (and a beep) when it could not start
BOOL linux_new_shell(void);

// The directory of a lister in the same terminal, or in Visual Studio Code
// ("code ." in it). Only for a lister that shows a directory of Linux, and
// the second when the command is installed
BOOL linux_terminal_available(Lister *lister);
void linux_open_terminal(Lister *lister);
BOOL linux_vscode_available(Lister *lister);
void linux_open_vscode(Lister *lister);

// A page of the help (an HTML file, AmigaDOS name) in the browser of the
// desktop (xdg-open); FALSE when it did not start
BOOL linux_open_page(const char *name);

// Print and PrintDir: the file (AmigaDOS name) to the printing program of the
// desktop (lp); with wait, returns once lp has taken it (the caller may then
// delete it). A requester when lp is not there. FALSE when it did not start
BOOL linux_print(const char *name);

// Format and Diskcopy: the disk program of the desktop (gnome-disks). With a
// medium of the desktop (device_name: its assign with the colon), its block
// device from /proc/self/mounts (--block-device), for Format also its format
// dialog (--format-device); else the program alone. A requester when it is
// not there. Returns 1 when it started
short linux_disks(BOOL format, const char *device_name);

// Eject of a medium of the desktop (device_name: its assign with the colon,
// e.g. "STICK:"): gio mount -e on its directory under /media, /run/media or
// /mnt. FALSE when the name is no medium or gio could not start
BOOL linux_eject(const char *device_name);
BOOL linux_eject_available(const char *device_name);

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
