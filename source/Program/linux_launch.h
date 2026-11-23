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

// Opens a file with the Linux desktop: a Linux program or script runs,
// anything else goes to the program the desktop has for its type
// (xdg-open). FALSE when the file is not on the Linux file system, is an
// AxRT program, or could not be handed over.
BOOL linux_open_file(const char *name);

// Runs a Linux program or script as a Linux process; FALSE for anything
// else (an AxRT program, a document) and when it could not be started
BOOL linux_run_native(const char *name);
#endif

#endif
