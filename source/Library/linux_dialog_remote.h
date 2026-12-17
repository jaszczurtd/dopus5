/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_REMOTE_H
#define DOPUS_LINUX_DIALOG_REMOTE_H

/* The folders and commands of other programs for the running DOpus:
   listens on the socket of linux_remote_host.c and writes each line it
   takes to standard output as "remote <word> <hex>". While Linux Opus is
   the program for folders (foldershost_state()), it also owns
   org.freedesktop.FileManager1 on the session bus, and checks again when
   the user's mimeapps.list changes. Runs until standard input ends or says
   "quit". Returns the exit code of the helper (1 when it cannot listen). */
int dialog_remote_run(void);

/* dopus-dialog --send: sends its arguments to the running DOpus. "--open
   <path>" opens a folder, "--show <path>" shows an item selected in its
   folder, "--command <text>" runs a command of DOpus; any other argument
   is a path or a URI of a local file, opened when it is a folder and else
   shown. Returns 0 when DOpus took everything, 1 when no DOpus listens or
   it took less, 2 when an argument is not valid (the others go). */
int dialog_remote_send(int argc, char **argv);

#endif
