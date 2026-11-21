/*

Directory Opus 5
AxRT (Linux) port: places of the Linux desktop as assigns

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_PLACES_H
#define DOPUS_LINUX_PLACES_H

#ifdef DOPUS_AXRT
// Call once from the main process before other processes start
void places_init(void);

// Make assigns for the XDG user directories and mounted media, remove stale ones
void places_sync(void);

// Assign shown in the device list (name without the colon)?
BOOL places_is_place(const char *name);
#endif

#endif
