/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_LAUNCH_HOST_H
#define LINUX_LAUNCH_HOST_H

/* What a host file is to a double-click */
#define LAUNCH_NONE 0	  /* missing, or not a regular file */
#define LAUNCH_DOCUMENT 1 /* opened by the desktop's program for its type */
#define LAUNCH_NATIVE 2	  /* a Linux program or #! script the user may run */
#define LAUNCH_AXRT 3	  /* an AxRT program, which LoadSeg() runs */

int launchhost_kind(const char *path);

/* Starts argv[0] (searched in PATH) in directory dir, in its own session,
   with stdin from /dev/null and the environment of launchhost_environ();
   nothing waits for it. Returns 0, or the errno of the failed start. */
int launchhost_spawn(const char *dir, char *const argv[]);

/* Environment for programs started from DOpus. run-dopus changes some
   variables for DOpus itself (LC_ALL, LD_LIBRARY_PATH ...) and keeps the
   session's values in DOPUS_HOST_<name>: "+value" when the variable was set,
   "-" when it was not. Programs get those values back, without the
   DOPUS_HOST_ variables, and a sanitizer build never passes LD_PRELOAD on.
   Returns 0 when out of memory; free with launchhost_environ_free(). */
char **launchhost_environ(void);
void launchhost_environ_free(char **env);

#endif
