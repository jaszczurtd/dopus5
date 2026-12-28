/*

Directory Opus 5
AxRT (Linux) port: signals and mounts of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SESSION_HOST_H
#define LINUX_SESSION_HOST_H

#include <stddef.h>

/* Holds the per-user start lock until process exit. Returns 1 on success,
   0 when another instance is starting or running, and -1 on error. */
int session_host_claim_instance(void);

/* Catches SIGTERM, SIGINT and SIGHUP and opens the mount table; returns 0
   when the signals are caught */
int session_host_init(void);

/* session_host_wait() for a change of the mount table, and for the end of
   its time */
#define SESSION_HOST_MOUNTS 256
#define SESSION_HOST_TIMEOUT 257
#define SESSION_HOST_CLIPBOARD 258

/* Waits for a signal or a change of the mount table, at most timeout_ms
   milliseconds (-1 for no limit); returns the signal number,
   SESSION_HOST_MOUNTS, SESSION_HOST_TIMEOUT, or 0 after session_host_stop() */
int session_host_wait(int timeout_ms);

/* Ends a session_host_wait() without a signal */
void session_host_stop(void);

// The session beside an Environment, in .sessions/. For a write, reserve a
// unique temporary file in that same directory so publication is atomic.
int session_host_lister_path(const char *profile, char *path, char *temporary, size_t capacity);
int session_host_publish_listers(const char *temporary, const char *path, int complete);

#endif
