/*

Directory Opus 5
AxRT (Linux) port: the permissions of Linux that Protect and the Access
column of the listers change

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <errno.h>
#include <sys/stat.h>
#include "linux_mode_host.h"

/* SetProtection() of the runtime knows no set-ID bits and clears them */
int modehost_set(const char *path, unsigned int mode)
{
	return chmod(path, mode & 07777) ? errno : 0;
}
