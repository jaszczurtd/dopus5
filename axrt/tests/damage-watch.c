/* damage-watch <window> <seconds> <x> <y> <width> <height>: counts the
   drawing into a rectangle of an X window (window coordinates) over that
   time, through the DAMAGE extension: a part drawn again with the same
   pixels counts too, which a comparison of screenshots cannot see.
   Prints "damage <count>" and each rectangle inside the area (one that
   reaches beyond it, such as the whole window when it is exposed, does
   not count) with the milliseconds since "ready": "rect <x> <y> <width>
   <height> <ms>"; with a width of 0 every rectangle counts. Exit status 2
   without the extension. */
#include <X11/Xlib.h>
#include <X11/extensions/Xdamage.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <poll.h>

static long now_ms(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return tv.tv_sec * 1000L + tv.tv_usec / 1000;
}

int main(int argc, char **argv)
{
	Display *dpy;
	Window win;
	Damage damage;
	int event_base, error_base, count = 0;
	long start, end;
	int ax, ay, aw, ah;

	if (argc != 7)
	{
		fprintf(stderr, "usage: damage-watch <window> <seconds> <x> <y> <width> <height>\n");
		return 1;
	}
	win = strtoul(argv[1], NULL, 0);
	end = now_ms() + (long)(atof(argv[2]) * 1000);
	ax = atoi(argv[3]);
	ay = atoi(argv[4]);
	aw = atoi(argv[5]);
	ah = atoi(argv[6]);
	if (!(dpy = XOpenDisplay(NULL)) || !XDamageQueryExtension(dpy, &event_base, &error_base))
		return 2;
	damage = XDamageCreate(dpy, win, XDamageReportRawRectangles);
	XSync(dpy, False);
	start = now_ms();
	printf("ready\n");
	fflush(stdout);

	while (now_ms() < end)
	{
		struct pollfd p = {ConnectionNumber(dpy), POLLIN, 0};

		if (!XPending(dpy) && poll(&p, 1, 50) <= 0)
			continue;
		while (XPending(dpy))
		{
			XEvent ev;

			XNextEvent(dpy, &ev);
			if (ev.type == event_base + XDamageNotify)
			{
				XDamageNotifyEvent *d = (XDamageNotifyEvent *)&ev;
				XRectangle *r = &d->area;

				if (!aw || (r->x >= ax && r->x + r->width <= ax + aw && r->y >= ay && r->y + r->height <= ay + ah))
				{
					count++;
					printf("rect %d %d %d %d %ld\n", r->x, r->y, r->width, r->height, now_ms() - start);
				}
			}
		}
	}
	printf("damage %d\n", count);
	XDamageDestroy(dpy, damage);
	XCloseDisplay(dpy);
	return 0;
}
