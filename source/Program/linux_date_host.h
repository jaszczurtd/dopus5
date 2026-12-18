/* Directory Opus 5, AxRT (Linux) port. */
#ifndef LINUX_DATE_HOST_H
#define LINUX_DATE_HOST_H

#include <stddef.h>
#include <stdint.h>

#include <time.h>

/* The stamp contains local calendar time, counted from 1 January 1978.
   subst, when not NULL, holds the words for yesterday, today and tomorrow
   (Date format "Today" of Environment): a stamp of one of these days shows
   as the word and the time. */
int linux_date_format(char *buffer, size_t size, int64_t seconds, const char *const subst[3]);

/* The same at the moment now (seconds since 1970, UTC) instead of the
   present one, for the tests. */
int linux_date_format_at(char *buffer, size_t size, int64_t seconds, const char *const subst[3], time_t now);

/* The same for a time of the host: seconds since 1970 (UTC), shown in the
   host's timezone. Both use the date and time format of the session. */
int linux_date_format_host(char *buffer, size_t size, int64_t seconds);

/* A time of the host (seconds since 1970, UTC) as a stamp: the local
   calendar time in the host's timezone, counted in seconds from 1 January
   1978, as AxRT gives the date of a file. */
int64_t linux_date_stamp_host(int64_t seconds);

#endif
