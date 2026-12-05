/* Directory Opus 5, AxRT (Linux) port. */
#define _GNU_SOURCE
#include "linux_date_host.h"

#include <locale.h>
#include <pthread.h>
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

int linux_date_format(char *buffer, size_t size, int64_t seconds)
{
	time_t wall_clock = seconds + 2922LL * 86400;
	struct tm date;

	/* AxRT already applied the host timezone when it read the timestamp.
	   Use gmtime_r to recover the calendar fields without applying it again. */
	pthread_once(&date_locale_once, init_date_locale);
	return date_locale && gmtime_r(&wall_clock, &date) && strftime_l(buffer, size, "%x %X", &date, date_locale);
}

int linux_date_format_host(char *buffer, size_t size, int64_t seconds)
{
	time_t wall_clock = seconds;
	struct tm date;

	pthread_once(&date_locale_once, init_date_locale);
	return date_locale && localtime_r(&wall_clock, &date) && strftime_l(buffer, size, "%x %X", &date, date_locale);
}
