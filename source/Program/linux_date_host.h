/* Directory Opus 5, AxRT (Linux) port. */
#ifndef LINUX_DATE_HOST_H
#define LINUX_DATE_HOST_H

#include <stddef.h>
#include <stdint.h>

/* The stamp contains local calendar time, counted from 1 January 1978. */
int linux_date_format(char *buffer, size_t size, int64_t seconds);

#endif
