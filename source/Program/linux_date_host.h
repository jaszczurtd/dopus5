/* Directory Opus 5, AxRT (Linux) port. */
#ifndef LINUX_DATE_HOST_H
#define LINUX_DATE_HOST_H

#include <stddef.h>
#include <stdint.h>

/* The stamp contains local calendar time, counted from 1 January 1978. */
int linux_date_format(char *buffer, size_t size, int64_t seconds);

/* The same for a time of the host: seconds since 1970 (UTC), shown in the
   host's timezone. Both use the date and time format of the session. */
int linux_date_format_host(char *buffer, size_t size, int64_t seconds);

#endif
