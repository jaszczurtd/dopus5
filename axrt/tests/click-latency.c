/* click-latency <window> <x> <y> <width> <height> <clicks> <gap ms>: how
   long a program takes to answer a click. Clicks where the pointer is
   (XTEST), as often as told and with that time in between, and prints the
   median of the milliseconds until something is drawn into the rectangle of
   the X window (window coordinates; the DAMAGE extension). A click without
   an answer counts as the whole gap. Exit status 2 without the extensions. */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xdamage.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { CLICKS_MAX = 50 };

static Display *display;
static int damage_event;
static XRectangle area;

static double now(void)
{
	struct timespec time;

	clock_gettime(CLOCK_MONOTONIC, &time);
	return time.tv_sec * 1e3 + time.tv_nsec / 1e6;
}

static int is_answer(const XEvent *event)
{
	const XRectangle *drawn = &((const XDamageNotifyEvent *)event)->area;

	return event->type == damage_event && drawn->x < area.x + area.width && drawn->x + drawn->width > area.x &&
		   drawn->y < area.y + area.height && drawn->y + drawn->height > area.y;
}

/* Milliseconds until the first answer; takes all events of that time */
static double answer(double gap)
{
	double start = now(), first = gap;

	for (double left = gap; left > 0; left = start + gap - now())
	{
		struct pollfd server = {ConnectionNumber(display), POLLIN, 0};

		if (!XPending(display))
			poll(&server, 1, (int)left + 1);
		while (XPending(display))
		{
			XEvent event;

			XNextEvent(display, &event);
			if (first == gap && is_answer(&event))
				first = now() - start;
		}
	}
	return first;
}

static int by_size(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;

	return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
	double times[CLICKS_MAX];
	int clicks, gap, unused;

	if (argc != 8 || (clicks = atoi(argv[6])) < 1 || clicks > CLICKS_MAX || (gap = atoi(argv[7])) < 1)
	{
		fprintf(stderr, "usage: click-latency <window> <x> <y> <width> <height> <clicks> <gap ms>\n");
		return 1;
	}
	area = (XRectangle){atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5])};
	if (!(display = XOpenDisplay(NULL)) || !XDamageQueryExtension(display, &damage_event, &unused) ||
		!XTestQueryExtension(display, &unused, &unused, &unused, &unused))
		return 2;
	damage_event += XDamageNotify;
	XDamageCreate(display, strtoul(argv[1], NULL, 0), XDamageReportRawRectangles);
	XSync(display, False);
	answer(gap);
	for (int n = 0; n < clicks; ++n)
	{
		XTestFakeButtonEvent(display, 1, True, 0);
		XTestFakeButtonEvent(display, 1, False, 0);
		XFlush(display);
		times[n] = answer(gap);
	}
	qsort(times, clicks, sizeof(*times), by_size);
	printf("%.0f\n", times[clicks / 2]);
	XCloseDisplay(display);
	return 0;
}
