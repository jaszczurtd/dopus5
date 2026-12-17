/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_RATE_H
#define DOPUS_LINUX_DIALOG_RATE_H

#include <glib.h>

#define PROGRESS_RATE_SAMPLES 32

/* The bytes of an operation as its progress window sees them come: times
   in microseconds of g_get_monotonic_time() */
struct ProgressRate
{
	guint64 bytes;
	gint64 start;		 /* of the first bytes, 0 before */
	gint64 paused_since; /* while paused, else 0 */
	gint64 paused_time;	 /* all the time paused before */
	gint64 time[PROGRESS_RATE_SAMPLES];
	guint64 done[PROGRESS_RATE_SAMPLES];
	int samples, next;
};

/* The bytes done so far, at now */
void progress_rate_add(struct ProgressRate *rate, gint64 now, guint64 bytes);

/* The operation stops (paused TRUE) or goes on at now */
void progress_rate_pause(struct ProgressRate *rate, gint64 now, gboolean paused);

/* The line of the window, to g_free(): the bytes done (of total, when it
   is not 0), the speed of the last 3 s and the average, and the time left
   while the total is known; "Paused" while paused. NULL before any bytes
   and without a total. */
char *progress_rate_text(const struct ProgressRate *rate, gint64 now, guint64 total);

#endif
