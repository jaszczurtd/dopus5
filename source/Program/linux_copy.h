/*

Directory Opus 5
AxRT (Linux) port: names on the Linux file system as Copy and Move see them

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_COPY_H
#define DOPUS_LINUX_COPY_H

#ifdef DOPUS_AXRT
	#include "linux_copy_host.h"

// What is at a DOpus name on the host (COPYHOST_*), the link itself for a
// soft link. Lock() finds a name that differs only in case too: Linux keeps
// such names apart, so only COPYHOST_NONE means the name is free
int linux_name_kind(const char *name);

// Whether two DOpus names lead to the same object of the host
// (copyhost_same()): 1, 0, or -1 when it cannot be told. SameLock() compares
// the paths without regard to case: it takes Makefile and makefile for one
// and misses a drawer reached through a link
int linux_same_object(const char *source, const char *dest, BOOL follow);

// Makes dest (a DOpus name) a soft link with the target of the soft link
// source, as cp -a does: the target is not followed, so a relative link, a
// link that leads nowhere and one to itself copy as they are. FALSE with
// IoErr() on failure (0 for a fault AmigaDOS has no code for)
BOOL linux_copy_link(const char *source, const char *dest);

// The entry leaf of the drawer lock (named dir_name, or 0): the exact
// spelling, else, unless exact, the one entry that differs only in case.
// A soft link is examined itself. Its information goes to fib, its whole
// name to full (MAX_FILENAME_LEN bytes: a FileInfoBlock holds the first
// 107 characters). 0 or an AmigaDOS error code
LONG linux_examine_child(BPTR lock,
						 const char *dir_name,
						 const char *leaf,
						 struct FileInfoBlock *fib,
						 char *full,
						 BOOL exact);

// Examines the object of exactly this DOpus name itself, a soft link as the
// link, in its drawer; *parent, when given, gets a lock on the drawer.
// FALSE when it is not there
BOOL linux_examine_name(const char *name, struct FileInfoBlock *fib, BPTR *parent);
#endif

#endif
