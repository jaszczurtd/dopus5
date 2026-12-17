/* Directory Opus 5, AxRT (Linux) port.
 *
 * The speed of an operation in its progress window (linux_dialog_helper.c):
 * DOpus gives the bytes of the whole operation done so far and, when it
 * counted them first, their total. The window shows the speed of the last
 * seconds, the average without the time paused and, with a total, the time
 * left at the average speed.
 */
#include "linux_dialog_rate.h"

#define RATE_WINDOW (3 * G_USEC_PER_SEC)   /* the time of the current speed */
#define RATE_SHORTEST (G_USEC_PER_SEC / 2) /* a shorter one gives no speed */

void progress_rate_add(struct ProgressRate *rate, gint64 now, guint64 bytes)
{
	// Fewer bytes: the count starts again
	if (bytes < rate->bytes)
		*rate = (struct ProgressRate){0};
	// The time runs from the last report without bytes
	if (!bytes || !rate->start)
		rate->start = now;
	rate->bytes = bytes;
	rate->time[rate->next] = now;
	rate->done[rate->next] = bytes;
	rate->next = (rate->next + 1) % PROGRESS_RATE_SAMPLES;
	if (rate->samples < PROGRESS_RATE_SAMPLES)
		++rate->samples;
}

void progress_rate_pause(struct ProgressRate *rate, gint64 now, gboolean paused)
{
	if (paused && !rate->paused_since)
		rate->paused_since = now;
	else if (!paused && rate->paused_since)
	{
		rate->paused_time += now - rate->paused_since;
		rate->paused_since = 0;
		// The current speed starts again
		rate->samples = 0;
	}
}

/* Bytes per second over the last seconds, -1 for too short a time */
static double current_speed(const struct ProgressRate *rate, gint64 now)
{
	int oldest = -1;

	for (int i = 0; i < rate->samples; i++)
	{
		int at = (rate->next - 1 - i + 2 * PROGRESS_RATE_SAMPLES) % PROGRESS_RATE_SAMPLES;
		if (rate->time[at] < now - RATE_WINDOW)
			break;
		oldest = at;
	}
	if (oldest < 0)
		return rate->samples ? 0 : -1;
	if (now - rate->time[oldest] < RATE_SHORTEST)
		return -1;
	return (double)(rate->bytes - rate->done[oldest]) * G_USEC_PER_SEC / (now - rate->time[oldest]);
}

static void add_size(GString *text, const char *format, guint64 size)
{
	char *shown = g_format_size(size);
	g_string_append_printf(text, format, shown);
	g_free(shown);
}

static void add_time_left(GString *text, guint64 seconds)
{
	if (seconds < 60)
		g_string_append_printf(text, ", %u s left", (unsigned)seconds);
	else if (seconds < 3600)
		g_string_append_printf(text, ", %u min %u s left", (unsigned)(seconds / 60), (unsigned)(seconds % 60));
	else
		g_string_append_printf(
			text, ", %" G_GUINT64_FORMAT " h %u min left", seconds / 3600, (unsigned)(seconds % 3600 / 60));
}

char *progress_rate_text(const struct ProgressRate *rate, gint64 now, guint64 total)
{
	GString *text;
	gint64 running;
	double speed, average = 0;

	if (!rate->bytes && !total)
		return NULL;
	text = g_string_new(NULL);
	add_size(text, "%s", rate->bytes);
	if (total)
		add_size(text, " of %s", total);
	if (rate->paused_since)
	{
		g_string_append(text, ", paused");
		return g_string_free(text, FALSE);
	}

	running = now - rate->start - rate->paused_time;
	if (rate->bytes && running >= RATE_SHORTEST)
		average = (double)rate->bytes * G_USEC_PER_SEC / running;
	if ((speed = current_speed(rate, now)) >= 0)
		add_size(text, ", %s/s", (guint64)speed);
	if (average > 0)
	{
		add_size(text, speed >= 0 ? " (average %s/s)" : ", average %s/s", (guint64)average);
		if (total > rate->bytes)
			add_time_left(text, (guint64)((total - rate->bytes) / average) + 1);
	}
	return g_string_free(text, FALSE);
}
