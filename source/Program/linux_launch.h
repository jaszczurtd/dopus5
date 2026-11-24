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
