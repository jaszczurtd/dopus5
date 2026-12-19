/*

Directory Opus 5
AxRT (Linux) port: the icons of network shares on the desktop, host side

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SHARE_HOST_H
#define LINUX_SHARE_HOST_H

#include <stddef.h>

/* The Disk.info at root, the top of a network share on the desktop, as a
   thread of its own last found it: when there was one, the number of its
   copy in the cache of DOpus (1 or more, another one for each new copy),
   with file (len bytes, may be NULL) the host path of the copy; 0 when there
   was none, none was looked for yet or file is too short. With look, the
   thread looks again (unless it will) and copies a Disk.info that is new or
   changed. No task of DOpus waits for the share: each look of a task goes
   through the one task of the file system of the runtime, which a slow
   share holds.
   sharehost_icons_changed() is 1 once after a look found another answer
   for a root than before (also a first Disk.info), else 0: the desktop
   then takes the icons of the shares again */
unsigned int sharehost_icon(const char *root, int look, char *file, size_t len);
int sharehost_icons_changed(void);

#endif
