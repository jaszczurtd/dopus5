/*

Directory Opus 5
AxRT (Linux) port: dropping files on windows of Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; linux_xdnd.c sees these functions through
 * linux_xdnd_host.h. When a drag ends over the window of another X11
 * program, DOpus plays the source side of XDND version 5
 * (https://www.freedesktop.org/wiki/Specifications/XDND/) on a connection
 * of its own: an unmapped window owns XdndSelection, the target gets
 * XdndEnter, XdndPosition and, once it accepts, XdndDrop, and asks for the
 * text/uri-list of the files. The drag itself stays DOpus's (its image and
 * pointer); the protocol runs after the button is released. libX11 is
 * loaded at run time, as AxRT loads it, so DOpus does not link it.
 */

#define _GNU_SOURCE
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "linux_xdnd_host.h"

#define XDND_VERSION 5
#define WAIT_STAMP_MS 1000	   /* server timestamp */
#define WAIT_ANSWER_MS 3000	   /* XdndStatus, then the data request */
#define WAIT_FINISHED_MS 1000  /* XdndFinished after the data went out */
#define MAX_DEPTH 16

static struct
{
	Display *(*OpenDisplay)(const char *);
	int (*CloseDisplay)(Display *);
	Atom (*InternAtom)(Display *, const char *, Bool);
	Window (*CreateSimpleWindow)(Display *, Window, int, int, unsigned int, unsigned int, unsigned int,
								 unsigned long, unsigned long);
	int (*SelectInput)(Display *, Window, long);
	int (*ChangeProperty)(Display *, Window, Atom, Atom, int, int, const unsigned char *, int);
	int (*GetWindowProperty)(Display *, Window, Atom, long, long, Bool, Atom, Atom *, int *, unsigned long *,
							 unsigned long *, unsigned char **);
	int (*Free)(void *);
	int (*SetSelectionOwner)(Display *, Atom, Window, Time);
	Bool (*TranslateCoordinates)(Display *, Window, Window, int, int, int *, int *, Window *);
	Status (*SendEvent)(Display *, Window, Bool, long, XEvent *);
	int (*Flush)(Display *);
	int (*Pending)(Display *);
	int (*NextEvent)(Display *, XEvent *);
} x;

static pthread_once_t x_once = PTHREAD_ONCE_INIT;
static int x_loaded;

#define LOAD(field) \
	if (!(*(void **)&x.field = dlsym(handle, "X" #field))) \
		return;

static void x_load(void)
{
	void *handle;

	if (!(handle = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL)))
		return;
	LOAD(OpenDisplay)
	LOAD(CloseDisplay)
	LOAD(InternAtom)
	LOAD(CreateSimpleWindow)
	LOAD(SelectInput)
	LOAD(ChangeProperty)
	LOAD(GetWindowProperty)
	LOAD(Free)
	LOAD(SetSelectionOwner)
	LOAD(TranslateCoordinates)
	LOAD(SendEvent)
	LOAD(Flush)
	LOAD(Pending)
	LOAD(NextEvent)
	x_loaded = 1;
}

/********************************** The transfer ***********************************/

typedef struct
{
	Display *d;
	Window root, source;
	Window target, send_to; /* send_to: target, or its XdndProxy */
	Atom enter, position, status, leave, drop, finished, selection, proxy, aware, copy, uri_list, targets, stamp;
} Drag;

static long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

/* Next event, or 0 when none came before the deadline */
static int next_event(Drag *g, XEvent *ev, long deadline)
{
	while (!x.Pending(g->d))
	{
		struct pollfd p = {ConnectionNumber(g->d), POLLIN, 0};
		long left = deadline - now_ms();

		if (left <= 0)
			return 0;
		poll(&p, 1, (int)left);
	}
	x.NextEvent(g->d, ev);
	return 1;
}

static void send_message(Drag *g, Atom type, long l1, long l2, long l3, long l4)
{
	XEvent ev;

	memset(&ev, 0, sizeof(ev));
	ev.xclient.type = ClientMessage;
	ev.xclient.window = g->target;
	ev.xclient.message_type = type;
	ev.xclient.format = 32;
	ev.xclient.data.l[0] = (long)g->source;
	ev.xclient.data.l[1] = l1;
	ev.xclient.data.l[2] = l2;
	ev.xclient.data.l[3] = l3;
	ev.xclient.data.l[4] = l4;
	x.SendEvent(g->d, g->send_to, False, NoEventMask, &ev);
	x.Flush(g->d);
}

/* One 32-bit value of a window property (XdndAware, XdndProxy); 0 if none */
static unsigned long property(Drag *g, Window w, Atom name, Atom type)
{
	Atom actual;
	int format;
	unsigned long count, after, value = 0;
	unsigned char *data = 0;

	if (x.GetWindowProperty(g->d, w, name, 0, 1, False, type, &actual, &format, &count, &after, &data) ==
			Success &&
		data && count == 1 && format == 32)
		value = *(unsigned long *)data;
	if (data)
		x.Free(data);
	return value;
}

/* The drop target at x,y: the topmost window there that takes XDND, or one
   of its children; XDND version, 0 when there is none */
static int find_target(Drag *g, int px, int py)
{
	Window w = g->root, child;
	int dx, dy, depth, version;

	for (depth = 0; depth < MAX_DEPTH; depth++)
	{
		Window proxy;

		if (!x.TranslateCoordinates(g->d, g->root, w, px, py, &dx, &dy, &child) || child == None)
			return 0;
		w = child;

		// A proxy counts when it names itself as proxy too
		g->target = g->send_to = w;
		if ((proxy = (Window)property(g, w, g->proxy, XA_WINDOW)) &&
			(Window)property(g, proxy, g->proxy, XA_WINDOW) == proxy)
			g->send_to = proxy;
		if ((version = (int)property(g, g->send_to, g->aware, XA_ATOM)) >= 3)
			return (version > XDND_VERSION) ? XDND_VERSION : version;
	}
	return 0;
}

/* Answers a request for the selection with the list (or the types it has) */
static void serve(Drag *g, XSelectionRequestEvent *rq, const char *list)
{
	Atom prop = (rq->property != None) ? rq->property : rq->target;
	XEvent reply;

	memset(&reply, 0, sizeof(reply));
	reply.xselection.type = SelectionNotify;
	reply.xselection.requestor = rq->requestor;
	reply.xselection.selection = rq->selection;
	reply.xselection.target = rq->target;
	reply.xselection.time = rq->time;
	reply.xselection.property = None;

	if (rq->selection == g->selection && rq->target == g->uri_list)
	{
		x.ChangeProperty(g->d, rq->requestor, prop, g->uri_list, 8, PropModeReplace, (const unsigned char *)list,
						 (int)strlen(list));
		reply.xselection.property = prop;
	}
	else if (rq->selection == g->selection && rq->target == g->targets)
	{
		Atom types[2] = {g->targets, g->uri_list};

		x.ChangeProperty(g->d, rq->requestor, prop, XA_ATOM, 32, PropModeReplace, (const unsigned char *)types, 2);
		reply.xselection.property = prop;
	}
	x.SendEvent(g->d, rq->requestor, False, NoEventMask, &reply);
	x.Flush(g->d);
}

static int transfer(Drag *g, int px, int py, const char *list)
{
	long deadline;
	int version, accepted = 0, served = 0;
	Time stamp;
	XEvent ev;

	// A timestamp from the server, for the selection and the messages
	g->source = x.CreateSimpleWindow(g->d, g->root, -10, -10, 1, 1, 0, 0, 0);
	x.SelectInput(g->d, g->source, PropertyChangeMask);
	x.ChangeProperty(g->d, g->source, g->stamp, XA_STRING, 8, PropModeReplace, (const unsigned char *)"", 0);
	deadline = now_ms() + WAIT_STAMP_MS;
	do
		if (!next_event(g, &ev, deadline))
			return XDNDHOST_REFUSED;
	while (ev.type != PropertyNotify);
	stamp = ev.xproperty.time;

	if (!(version = find_target(g, px, py)))
		return XDNDHOST_REFUSED;
	x.SetSelectionOwner(g->d, g->selection, g->source, stamp);

	send_message(g, g->enter, (long)version << 24, (long)g->uri_list, None, None);
	send_message(g, g->position, 0, ((long)px << 16) | (py & 0xffff), (long)stamp, (long)g->copy);

	deadline = now_ms() + WAIT_ANSWER_MS;
	while (next_event(g, &ev, deadline))
	{
		if (ev.type == ClientMessage && ev.xclient.message_type == g->status &&
			(Window)ev.xclient.data.l[0] == g->target)
		{
			if (accepted)
				continue;
			if (!(ev.xclient.data.l[1] & 1))
			{
				send_message(g, g->leave, 0, 0, 0, 0);
				return XDNDHOST_REFUSED;
			}
			accepted = 1;
			send_message(g, g->drop, 0, (long)stamp, 0, 0);
		}
		else if (ev.type == SelectionRequest)
		{
			serve(g, &ev.xselectionrequest, list);
			if (ev.xselectionrequest.target == g->uri_list && !served)
			{
				served = 1;
				deadline = now_ms() + WAIT_FINISHED_MS;
			}
		}
		else if (ev.type == ClientMessage && ev.xclient.message_type == g->finished &&
				 (Window)ev.xclient.data.l[0] == g->target)
		{
			// Version 5 says whether the target took the files
			if (version >= 5)
				return (ev.xclient.data.l[1] & 1) ? XDNDHOST_TAKEN : XDNDHOST_REFUSED;
			return served ? XDNDHOST_TAKEN : XDNDHOST_REFUSED;
		}
	}

	// No XdndFinished: the data went out, or the target never answered
	if (!accepted)
		send_message(g, g->leave, 0, 0, 0, 0);
	return served ? XDNDHOST_TAKEN : XDNDHOST_REFUSED;
}

/********************************** The uri-list ***********************************/

/* "file://<path>\r\n" for each path, with the bytes outside the unreserved
   set and '/' percent-encoded */
static char *uri_list(const char *const *paths, int count)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t size = 1, n = 0;
	char *list;
	int i;

	for (i = 0; i < count; i++)
		size += 7 + 3 * strlen(paths[i]) + 2;
	if (!(list = malloc(size)))
		return 0;
	for (i = 0; i < count; i++)
	{
		const unsigned char *p;

		memcpy(list + n, "file://", 7);
		n += 7;
		for (p = (const unsigned char *)paths[i]; *p; p++)
		{
			if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
				strchr("-._~/", *p))
				list[n++] = (char)*p;
			else
			{
				list[n++] = '%';
				list[n++] = hex[*p >> 4];
				list[n++] = hex[*p & 15];
			}
		}
		list[n++] = '\r';
		list[n++] = '\n';
	}
	list[n] = 0;
	return list;
}

int xdndhost_drop(int px, int py, const char *const *paths, int count)
{
	Drag g;
	char *list;
	int result;

	if (pthread_once(&x_once, x_load) != 0 || !x_loaded)
		return XDNDHOST_NO_X11;
	if (count < 1 || !(list = uri_list(paths, count)))
		return XDNDHOST_REFUSED;

	memset(&g, 0, sizeof(g));
	if (!(g.d = x.OpenDisplay(0)))
	{
		free(list);
		return XDNDHOST_NO_X11;
	}
	g.root = DefaultRootWindow(g.d); // Xlib macros, no library calls
	g.enter = x.InternAtom(g.d, "XdndEnter", False);
	g.position = x.InternAtom(g.d, "XdndPosition", False);
	g.status = x.InternAtom(g.d, "XdndStatus", False);
	g.leave = x.InternAtom(g.d, "XdndLeave", False);
	g.drop = x.InternAtom(g.d, "XdndDrop", False);
	g.finished = x.InternAtom(g.d, "XdndFinished", False);
	g.selection = x.InternAtom(g.d, "XdndSelection", False);
	g.proxy = x.InternAtom(g.d, "XdndProxy", False);
	g.aware = x.InternAtom(g.d, "XdndAware", False);
	g.copy = x.InternAtom(g.d, "XdndActionCopy", False);
	g.uri_list = x.InternAtom(g.d, "text/uri-list", False);
	g.targets = x.InternAtom(g.d, "TARGETS", False);
	g.stamp = x.InternAtom(g.d, "DOPUS_XDND_STAMP", False);

	result = transfer(&g, px, py, list);

	// Closing the connection destroys the window and gives up the selection
	x.CloseDisplay(g.d);
	free(list);
	return result;
}
