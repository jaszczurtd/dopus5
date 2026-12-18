/* Directory Opus 5, AxRT (Linux) port. */
#define _GNU_SOURCE
#include "linux_date_host.h"

#include <locale.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static locale_t date_locale;
static pthread_once_t date_locale_once = PTHREAD_ONCE_INIT;

static void init_date_locale(void)
{
	const char *saved = getenv("DOPUS_HOST_LC_ALL");
	const char *name = saved ? (saved[0] == '+' ? saved + 1 : NULL) : getenv("LC_ALL");

	/* run-dopus sets its own LC_ALL. Use the session's settings here. */
	if (!name || !*name)
		name = getenv("LC_TIME");
	if (!name || !*name)
		name = getenv("LANG");
	date_locale = newlocale(LC_TIME_MASK, name && *name ? name : "C", NULL);
	if (!date_locale)
		date_locale = newlocale(LC_TIME_MASK, "C", NULL);
}

/* The day of a local wall clock time (seconds since 1970), rounded down */
static int64_t wall_day(int64_t wall_clock)
{
	return wall_clock >= 0 ? wall_clock / 86400 : -((-wall_clock + 86399) / 86400);
}

int linux_date_format_at(char *buffer, size_t size, int64_t seconds, const char *const subst[3], time_t now)
{
	time_t wall_clock = seconds + 2922LL * 86400;
	struct tm date, local;
	int64_t offset;
	char time_part[64];

	/* AxRT already applied the host timezone when it read the timestamp.
	   Use gmtime_r to recover the calendar fields without applying it again. */
	pthread_once(&date_locale_once, init_date_locale);
	if (!date_locale || !gmtime_r(&wall_clock, &date))
		return 0;
	if (subst && localtime_r(&now, &local))
	{
		// The day of the stamp against the local day of now
		offset = wall_day(wall_clock) - wall_day((int64_t)now + local.tm_gmtoff);
		if (offset >= -1 && offset <= 1 && subst[offset + 1] && *subst[offset + 1] &&
			strftime_l(time_part, sizeof(time_part), "%X", &date, date_locale))
		{
			int length = snprintf(buffer, size, "%s %s", subst[offset + 1], time_part);
			return length > 0 && (size_t)length < size;
		}
	}
	return strftime_l(buffer, size, "%x %X", &date, date_locale) != 0;
}

int linux_date_format(char *buffer, size_t size, int64_t seconds, const char *const subst[3])
{
	return linux_date_format_at(buffer, size, seconds, subst, time(NULL));
}

int linux_date_format_host(char *buffer, size_t size, int64_t seconds)
{
	time_t wall_clock = seconds;
	struct tm date;

	pthread_once(&date_locale_once, init_date_locale);
	return date_locale && localtime_r(&wall_clock, &date) && strftime_l(buffer, size, "%x %X", &date, date_locale);
}

int64_t linux_date_stamp_host(int64_t seconds)
{
	time_t moment = seconds;
	struct tm local;

	if (!localtime_r(&moment, &local))
		return seconds - 2922LL * 86400;
	return seconds + local.tm_gmtoff - 2922LL * 86400;
}
