/*

Directory Opus 5
AxRT (Linux) port: quitting on the signals of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SESSION_HOST_H
#define LINUX_SESSION_HOST_H

/* Catches SIGTERM, SIGINT and SIGHUP; returns 0 when they are caught */
int session_host_init(void);

/* Waits for one of them; returns its number, or 0 after session_host_stop() */
int session_host_wait(void);

/* Ends a session_host_wait() without a signal */
void session_host_stop(void);

#endif
