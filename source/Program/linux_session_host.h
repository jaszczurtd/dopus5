/*

Directory Opus 5
AxRT (Linux) port: signals and mounts of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SESSION_HOST_H
#define LINUX_SESSION_HOST_H

/* Catches SIGTERM, SIGINT and SIGHUP and opens the mount table; returns 0
   when the signals are caught */
int session_host_init(void);

/* session_host_wait() for a change of the mount table */
#define SESSION_HOST_MOUNTS 256

/* Waits for a signal or a change of the mount table; returns the signal
   number, SESSION_HOST_MOUNTS, or 0 after session_host_stop() */
int session_host_wait(void);

/* Ends a session_host_wait() without a signal */
void session_host_stop(void);

#endif
