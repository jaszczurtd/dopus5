/* date-host: checks Program/linux_date_host.c, a host program. The date
   column of a lister shows a stamp (local calendar time from 1978) in the
   date and time format of the session; with the words of yesterday, today
   and tomorrow (Date format "Today" of Environment) a stamp of one of these
   local days shows as the word and the time. Day boundaries follow the local
   calendar, also across a year, a change of summer time and a timezone west
   of UTC. A time of the host becomes the stamp of its local calendar time
   (the date of an item of the Trash). Prints "result: PASS" when every
   check passes. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "linux_date_host.h"

static int failed;
static const char *const words[3] = {"Yesterday", "Today", "Tomorrow"};

static void check(int ok, const char *what, const char *got)
{
	printf("%s %s (%s)\n", ok ? "PASS" : "FAIL", what, got);
	if (!ok)
		failed = 1;
}

static void zone(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

/* The stamp of a local wall clock time, as AxRT reads it */
static int64_t stamp(int year, int month, int day, int hour, int min, int sec)
{
	struct tm tm = {0};

	tm.tm_year = year - 1900;
	tm.tm_mon = month - 1;
	tm.tm_mday = day;
	tm.tm_hour = hour;
	tm.tm_min = min;
	tm.tm_sec = sec;
	return (int64_t)timegm(&tm) - 2922LL * 86400;
}

/* A moment of the host given as local time in the current zone */
static time_t local_now(int year, int month, int day, int hour, int min)
{
	struct tm tm = {0};

	tm.tm_year = year - 1900;
	tm.tm_mon = month - 1;
	tm.tm_mday = day;
	tm.tm_hour = hour;
	tm.tm_min = min;
	tm.tm_isdst = -1;
	return mktime(&tm);
}

static void shows(const char *what, int64_t seconds, const char *const *subst, time_t now, const char *expected)
{
	char out[128];
	int ok = linux_date_format_at(out, sizeof(out), seconds, subst, now);

	if (!ok)
		strcpy(out, "nothing");
	check(ok && !strcmp(out, expected), what, out);
}

int main(void)
{
	static const char *const no_today[3] = {"Yesterday", "", "Tomorrow"};
	char tiny[8];
	time_t now;

	// The format of the session: C, so the date is %x of C
	setenv("LC_ALL", "C", 1);
	unsetenv("DOPUS_HOST_LC_ALL");

	zone("Europe/Warsaw");
	now = local_now(2026, 12, 17, 10, 0);
	shows("today", stamp(2026, 12, 17, 8, 5, 0), words, now, "Today 08:05:00");
	shows("the first second of today", stamp(2026, 12, 17, 0, 0, 0), words, now, "Today 00:00:00");
	shows("the last second of yesterday", stamp(2026, 12, 16, 23, 59, 59), words, now, "Yesterday 23:59:59");
	shows("tomorrow", stamp(2026, 12, 18, 7, 30, 0), words, now, "Tomorrow 07:30:00");
	shows("two days ago is a date", stamp(2026, 12, 15, 12, 0, 0), words, now, "12/15/26 12:00:00");
	shows("in two days is a date", stamp(2026, 12, 19, 12, 0, 0), words, now, "12/19/26 12:00:00");
	shows("without the words today is a date", stamp(2026, 12, 17, 8, 5, 0), NULL, now, "12/17/26 08:05:00");
	shows("an empty word leaves the date", stamp(2026, 12, 17, 8, 5, 0), no_today, now, "12/17/26 08:05:00");

	now = local_now(2027, 1, 1, 0, 30);
	shows("yesterday across the year", stamp(2026, 12, 31, 23, 0, 0), words, now, "Yesterday 23:00:00");
	shows("today in the new year", stamp(2027, 1, 1, 0, 10, 0), words, now, "Today 00:10:00");

	// Summer time starts on 29 March 2026 at 2:00
	now = local_now(2026, 3, 29, 12, 0);
	shows("yesterday before summer time", stamp(2026, 3, 28, 23, 30, 0), words, now, "Yesterday 23:30:00");
	shows("today after summer time", stamp(2026, 3, 29, 3, 0, 0), words, now, "Today 03:00:00");
	now = local_now(2026, 3, 29, 23, 50);
	shows("late on the day of the change", stamp(2026, 3, 30, 0, 5, 0), words, now, "Tomorrow 00:05:00");

	// West of UTC the UTC day is ahead of the local one
	zone("America/New_York");
	now = local_now(2026, 12, 17, 0, 10);
	shows("west: yesterday by the local day", stamp(2026, 12, 16, 23, 59, 0), words, now, "Yesterday 23:59:00");
	shows("west: today by the local day", stamp(2026, 12, 17, 0, 0, 0), words, now, "Today 00:00:00");

	// A stamp before 1970 still has its day
	zone("UTC");
	now = local_now(2026, 12, 17, 10, 0);
	shows("a date before 1970", stamp(1969, 12, 31, 23, 0, 0), words, now, "12/31/69 23:00:00");

	// A time of the host as the stamp of its local calendar time
	zone("Europe/Warsaw");
	now = local_now(2026, 12, 17, 10, 0);
	check(linux_date_stamp_host(now) == stamp(2026, 12, 17, 10, 0, 0), "a time of the host as a stamp (winter)", "");
	now = local_now(2026, 7, 1, 10, 0);
	check(linux_date_stamp_host(now) == stamp(2026, 7, 1, 10, 0, 0), "a time of the host as a stamp (summer)", "");
	zone("America/New_York");
	now = local_now(2026, 12, 17, 22, 30);
	check(linux_date_stamp_host(now) == stamp(2026, 12, 17, 22, 30, 0), "a time of the host as a stamp (west)", "");
	zone("UTC");
	now = local_now(2026, 12, 17, 10, 0);

	check(!linux_date_format_at(tiny, sizeof(tiny), stamp(2026, 12, 17, 8, 5, 0), words, now),
		  "a word and time that do not fit give nothing",
		  "8 bytes");

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
