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
#define LAUNCH_WINDOWS 4  /* a Windows program (PE executable), for Wine */

int launchhost_kind(const char *path);

/* Is there a program of this name where launchhost_spawn() looks for
   argv[0] (PATH)? 1 for an executable regular file */
int launchhost_has_program(const char *name);

/* Starts argv[0] (searched in PATH) in directory dir, in its own session,
   with stdin from /dev/null and the environment of hostenv_environ()
   (Library/linux_host_env.h);
   nothing waits for it. Returns 0, or the errno of the failed start. The
   program is the user's: it runs with the priority and cgroup the session
   would give it (hostenv_user_argv()), as do the programs of the starts
   below. */
int launchhost_spawn(const char *dir, char *const argv[]);

/* As launchhost_spawn() for a helper of DOpus (dopus-dialog), which keeps
   the priority and cgroup of DOpus */
int launchhost_spawn_helper(const char *dir, char *const argv[]);

/* As launchhost_spawn(), waiting for completion. exit_ok is set to 1
   only if the child exits with status zero. */
int launchhost_spawn_wait(const char *dir, char *const argv[], int *exit_ok);

/* Is err, from one of the starts here, "no such program"? */
int launchhost_missing(int err);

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

/* Resolve a FileInfoBlock name using its AxRT directory position, when
   available. cut and out are names as AmigaDOS has them, each ':' of a
   Linux name as U+F03A (<dos/hostnames.h>). Returns 1 and fills out for a
   longer name, 0 for an exact match or a name too long for out (the entry
   keeps cut, which the handler takes back to the whole name), -1 when the
   entry cannot be identified uniquely. */
int launchhost_full_name(const char *dir, const char *cut, long position, char *out, int size);
int launchhost_directory_exists(const char *path);

#endif
