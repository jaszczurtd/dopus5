/*

Directory Opus 5
AxRT (Linux) port: environment of the Linux programs DOpus starts

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_HOST_ENV_H
#define LINUX_HOST_ENV_H

#include <sys/types.h>

/* Host code shared by the program (Program/linux_launch_host.c,
   Program/linux_mime_host.c), the library (linux_dialog_host.c) and the
   modules that start Linux programs (Play: play_host.c); each builds this
   file.

   Environment for programs started from DOpus. run-dopus changes some
   variables for DOpus itself (LC_ALL, LD_LIBRARY_PATH ...) and keeps the
   session's values in DOPUS_HOST_<name>: "+value" when the variable was set,
   "-" when it was not. Programs get those values back, without the
   DOPUS_HOST_ variables, and a sanitizer build never passes LD_PRELOAD on.
   Returns 0 when out of memory; free with hostenv_free(). */
char **hostenv_environ(void);
void hostenv_free(char **env);

/* hostenv_environ() with vars ("NAME=value", a list ending with 0, or 0)
   set in it, in place of variables of the same names */
char **hostenv_with(char *const vars[]);

/* Collects the exit status of a started program in a thread of its own, so
   that no zombie stays behind */
void hostenv_reap(pid_t pid);

#endif
