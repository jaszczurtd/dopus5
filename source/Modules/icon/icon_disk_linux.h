#ifndef DOPUS_ICON_DISK_LINUX_H
#define DOPUS_ICON_DISK_LINUX_H

#include <stddef.h>

/* Format the filesystem's creation time in local time, if available. */
void icon_linux_disk_date(const char *mountpoint, const char *device, const char *fstype, char *date, size_t size);

#endif
