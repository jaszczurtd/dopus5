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

/* Runs a command line through /bin/sh -c in directory dir (the home
   directory when dir is 0 or empty), as launchhost_spawn() does. args: 0, or
   a list ending with 0 of the arguments of the command line ($1, $2 ...,
   "$@"); they never pass through the shell as text. vars: 0, or a list
   ending with 0 of variables ("NAME=value") to set for it. Returns 0, or
   the errno of the failed start. */
int launchhost_shell(const char *dir, const char *command, char *const args[], char *const vars[]);

/* Opens a terminal in directory dir (as above): program is the terminal of
   the settings, "<program> <option that runs a command>" (e.g. "xterm -e",
   "gnome-terminal --"); 0, "" or "CON:" take the terminal of the desktop
   (x-terminal-emulator, then xdg-terminal-exec and known terminals). With a
   command, the terminal runs it through /bin/sh with args and vars (as
   above); with keep_open it then shows the exit status and stays open until
   Enter is pressed, also after a syntax error in the command. Returns 0,
   ENOENT when there is no terminal, or the errno of the failed start. */
int launchhost_terminal(const char *program,
						const char *dir,
						const char *command,
						char *const args[],
						char *const vars[],
						int keep_open);

/* Runs a shell script (/bin/sh <script>) with vars (as above): in the
   background with stdin from /dev/null, or with terminal in a terminal (as
   launchhost_terminal() with program and keep_open). With wait it returns
   when the script (or the terminal program) has ended. Returns 0, ENOENT
   when there is no terminal, or the errno of the failed start. */
int launchhost_script(const char *program,
					  const char *script,
					  char *const vars[],
					  int terminal,
					  int keep_open,
					  int wait);

#endif
