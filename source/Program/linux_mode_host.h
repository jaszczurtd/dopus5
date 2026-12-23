/*

Directory Opus 5
AxRT (Linux) port: the permissions of Linux that Protect and the Access
column of the listers change

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_MODE_HOST_H
#define DOPUS_LINUX_MODE_HOST_H

/* Sets the permissions (07777) of a host path, of the target of a soft link
   as chmod(1) does. 0, or the errno of the failure */
int modehost_set(const char *path, unsigned int mode);

#endif
