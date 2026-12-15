/* xdnd-peer: the Linux side of drag and drop (XDND) for the GUI tests, a
   host program.

	 xdnd-peer target|preview <x> <y> <width> <height> <out file>
		 a window at that root position that takes dropped files, like a
		 Linux program: writes the text/uri-list it gets to <out file>,
		 prints "ready" once the window is mapped and ends after the first
		 drop (status 0) or after 60 s (status 1); it stays above other
		 windows, so a drop at its position lands on it
		 In preview mode the first position is refused until the URI list
		 has been read, as in Caja's icon view.
	 xdnd-peer source <x> <y> <host path>...
		 drops the files on the window at root position x,y, like a Linux
		 file manager: status 0 when the target took them, 2 when it
		 refused, 3 when it finished without taking them, 4 on a timeout
*/
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define XDND_VERSION 5

static Display *dpy;
static Atom a_aware, a_enter, a_position, a_status, a_leave, a_drop, a_finished, a_selection, a_copy, a_uri_list,
	a_targets, a_data;

static void atoms(void)
{
	a_aware = XInternAtom(dpy, "XdndAware", False);
	a_enter = XInternAtom(dpy, "XdndEnter", False);
	a_position = XInternAtom(dpy, "XdndPosition", False);
	a_status = XInternAtom(dpy, "XdndStatus", False);
	a_leave = XInternAtom(dpy, "XdndLeave", False);
	a_drop = XInternAtom(dpy, "XdndDrop", False);
	a_finished = XInternAtom(dpy, "XdndFinished", False);
	a_selection = XInternAtom(dpy, "XdndSelection", False);
	a_copy = XInternAtom(dpy, "XdndActionCopy", False);
	a_uri_list = XInternAtom(dpy, "text/uri-list", False);
	a_targets = XInternAtom(dpy, "TARGETS", False);
	a_data = XInternAtom(dpy, "XDND_PEER_DATA", False);
}

static long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

/* Next event, or 0 when none came before the deadline */
static int next_event(XEvent *ev, long deadline)
{
	while (!XPending(dpy))
	{
		struct pollfd p = {ConnectionNumber(dpy), POLLIN, 0};
		long left = deadline - now_ms();

		if (left <= 0)
			return 0;
		poll(&p, 1, (int)left);
	}
	XNextEvent(dpy, ev);
	return 1;
}

static void send_message(Window to, Atom type, long l0, long l1, long l2, long l3, long l4)
{
	XEvent ev;

	memset(&ev, 0, sizeof(ev));
	ev.xclient.type = ClientMessage;
	ev.xclient.window = to;
	ev.xclient.message_type = type;
	ev.xclient.format = 32;
	ev.xclient.data.l[0] = l0;
	ev.xclient.data.l[1] = l1;
	ev.xclient.data.l[2] = l2;
	ev.xclient.data.l[3] = l3;
	ev.xclient.data.l[4] = l4;
	XSendEvent(dpy, to, False, NoEventMask, &ev);
	XFlush(dpy);
}

/* XDND version a window takes, 0 when it is no drop target */
static int aware(Window w)
{
	Atom type;
	int format, version = 0;
	unsigned long count, after;
	unsigned char *data = 0;

	if (XGetWindowProperty(dpy, w, a_aware, 0, 1, False, XA_ATOM, &type, &format, &count, &after, &data) ==
			Success &&
		data && count == 1 && format == 32)
		version = (int)*(unsigned long *)data;
	if (data)
		XFree(data);
	return version;
}

static int target(int x, int y, int width, int height, const char *out, int preview)
{
	XSetWindowAttributes attr;
	XSizeHints hints;
	Window win, source = None;
	unsigned long version = XDND_VERSION;
	long deadline = now_ms() + 60000;
	XEvent ev;
	int previewed = 0, dropped = 0;

	// An ordinary window at the position asked for: under a window manager the
	// source finds it inside the manager's frame
	attr.background_pixel = WhitePixel(dpy, DefaultScreen(dpy));
	win = XCreateWindow(dpy, DefaultRootWindow(dpy), x, y, width, height, 0, CopyFromParent, InputOutput,
						CopyFromParent, CWBackPixel, &attr);
	hints.flags = USPosition | USSize;
	hints.x = x;
	hints.y = y;
	hints.width = width;
	hints.height = height;
	XSetWMNormalHints(dpy, win, &hints);
	XChangeProperty(dpy, win, a_aware, XA_ATOM, 32, PropModeReplace, (unsigned char *)&version, 1);
	XStoreName(dpy, win, "xdnd-peer target");
	XSelectInput(dpy, win, VisibilityChangeMask);
	XMapRaised(dpy, win);
	XSync(dpy, False);
	printf("ready\n");
	fflush(stdout);

	while (next_event(&ev, deadline))
	{
		if (ev.type == VisibilityNotify && ev.xvisibility.state != VisibilityUnobscured)
		{
			XRaiseWindow(dpy, win);
			XFlush(dpy);
		}
		else if (ev.type == ClientMessage && ev.xclient.message_type == a_position)
		{
			source = (Window)ev.xclient.data.l[0];
			if (preview && !previewed)
			{
				XConvertSelection(dpy, a_selection, a_uri_list, a_data, win, (Time)ev.xclient.data.l[3]);
				send_message(source, a_status, (long)win, 0, 0, 0, 0);
			}
			else
				send_message(source, a_status, (long)win, 1, 0, 0, (long)a_copy);
		}
		else if (ev.type == ClientMessage && ev.xclient.message_type == a_drop)
		{
			dropped = 1;
			source = (Window)ev.xclient.data.l[0];
			XConvertSelection(dpy, a_selection, a_uri_list, a_data, win, (Time)ev.xclient.data.l[2]);
			XFlush(dpy);
		}
		else if (ev.type == SelectionNotify && ev.xselection.property == a_data)
		{
			Atom type;
			int format;
			unsigned long count, after;
			unsigned char *data = 0;
			FILE *f;
			int ok = 0;

			if (!dropped)
			{
				previewed = 1;
				continue;
			}
			if (XGetWindowProperty(dpy, win, a_data, 0, 1 << 20, True, AnyPropertyType, &type, &format, &count, &after,
								   &data) == Success &&
				data && format == 8 && (f = fopen(out, "w")))
			{
				fwrite(data, 1, count, f);
				ok = (fclose(f) == 0);
			}
			if (data)
				XFree(data);
			send_message(source, a_finished, (long)win, ok, ok ? (long)a_copy : 0, 0, 0);
			return ok ? 0 : 1;
		}
		else if (ev.type == SelectionNotify)
		{
			send_message(source, a_finished, (long)win, 0, 0, 0, 0);
			return 1;
		}
		else if (ev.type == ClientMessage && ev.xclient.message_type == a_leave)
			return 1;
	}
	return 1;
}

/* file:// URI of a host path */
static void uri(char *out, size_t size, const char *path)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t n = strlen(out);

	n += snprintf(out + n, size - n, "file://");
	for (; *path && n + 4 < size; path++)
	{
		unsigned char c = (unsigned char)*path;

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~/", c))
			out[n++] = (char)c;
		else
		{
			out[n++] = '%';
			out[n++] = hex[c >> 4];
			out[n++] = hex[c & 15];
		}
	}
	if (n + 3 <= size)
		memcpy(out + n, "\r\n", 3);
}

static int source(int x, int y, char **paths, int count)
{
	Window root = DefaultRootWindow(dpy), src, w, child;
	char list[16384] = "";
	int dx, dy, version, accepted = 0, i;
	long deadline;
	Time stamp;
	XEvent ev;

	for (i = 0; i < count; i++)
		uri(list, sizeof(list), paths[i]);

	// a timestamp from the server, for the selection
	src = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XSelectInput(dpy, src, PropertyChangeMask);
	XChangeProperty(dpy, src, a_data, XA_STRING, 8, PropModeReplace, (unsigned char *)"", 0);
	deadline = now_ms() + 5000;
	do
		if (!next_event(&ev, deadline))
			return 4;
	while (ev.type != PropertyNotify);
	stamp = ev.xproperty.time;
	XSetSelectionOwner(dpy, a_selection, src, stamp);

	// the drop target: the window at x,y or one of its children
	w = None;
	child = root;
	while (child != None && !(version = aware(child)))
	{
		Window parent = child;

		if (!XTranslateCoordinates(dpy, root, parent, x, y, &dx, &dy, &child))
			child = None;
	}
	if (child == None)
	{
		fprintf(stderr, "xdnd-peer: no drop target at %d,%d\n", x, y);
		return 2;
	}
	w = child;
	if (version > XDND_VERSION)
		version = XDND_VERSION;

	send_message(w, a_enter, (long)src, (long)version << 24, (long)a_uri_list, None, None);
	send_message(w, a_position, (long)src, 0, ((long)x << 16) | (y & 0xffff), (long)stamp, (long)a_copy);

	deadline = now_ms() + 10000;
	while (next_event(&ev, deadline))
	{
		if (ev.type == ClientMessage && ev.xclient.message_type == a_status)
		{
			if (!(ev.xclient.data.l[1] & 1))
			{
				send_message(w, a_leave, (long)src, 0, 0, 0, 0);
				return 2;
			}
			if (!accepted)
				send_message(w, a_drop, (long)src, 0, (long)stamp, 0, 0);
			accepted = 1;
		}
		else if (ev.type == SelectionRequest)
		{
			XSelectionRequestEvent *rq = &ev.xselectionrequest;
			XEvent reply;

			memset(&reply, 0, sizeof(reply));
			reply.xselection.type = SelectionNotify;
			reply.xselection.requestor = rq->requestor;
			reply.xselection.selection = rq->selection;
			reply.xselection.target = rq->target;
			reply.xselection.time = rq->time;
			reply.xselection.property = None;
			if (rq->target == a_uri_list)
			{
				XChangeProperty(dpy, rq->requestor, rq->property, a_uri_list, 8, PropModeReplace,
								(unsigned char *)list, (int)strlen(list));
				reply.xselection.property = rq->property;
			}
			else if (rq->target == a_targets)
			{
				Atom targets[2] = {a_targets, a_uri_list};

				XChangeProperty(dpy, rq->requestor, rq->property, XA_ATOM, 32, PropModeReplace,
								(unsigned char *)targets, 2);
				reply.xselection.property = rq->property;
			}
			XSendEvent(dpy, rq->requestor, False, NoEventMask, &reply);
			XFlush(dpy);
		}
		else if (ev.type == ClientMessage && ev.xclient.message_type == a_finished)
			return (ev.xclient.data.l[1] & 1) ? 0 : 3;
	}
	return 4;
}

int main(int argc, char **argv)
{
	if (!(dpy = XOpenDisplay(0)))
	{
		fprintf(stderr, "xdnd-peer: no X display\n");
		return 1;
	}
	atoms();
	if (argc == 7 && (!strcmp(argv[1], "target") || !strcmp(argv[1], "preview")))
		return target(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), argv[6], !strcmp(argv[1], "preview"));
	if (argc >= 5 && !strcmp(argv[1], "source"))
		return source(atoi(argv[2]), atoi(argv[3]), argv + 4, argc - 4);
	fprintf(stderr,
			"usage: xdnd-peer target|preview <x> <y> <width> <height> <out file>\n"
			"       xdnd-peer source <x> <y> <host path>...\n");
	return 2;
}
