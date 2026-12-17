/*

Directory Opus 5
AxRT (Linux) port: folders and commands that other programs send to the
running DOpus

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_REMOTE_H
#define LINUX_REMOTE_H

/* Starts the task that takes the folders and commands of other programs
   (after the display opened) */
void remote_init(void);

/* Ends the task (at quit, before the listers close) */
void remote_cleanup(void);

#endif
