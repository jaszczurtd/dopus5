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
#include <dos/hostnames.h>
#include <xcb/xcb.h>
#include <stdio.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "linux_xdnd_host.h"

#define XDND_VERSION 5
#define WAIT_STAMP_MS 1000	   /* server timestamp */
#define WAIT_ANSWER_MS 3000	   /* XdndStatus, then the data request */
#define WAIT_FINISHED_MS 1000  /* XdndFinished after the data went out */
#define WAIT_PREVIEW_MS 250	   /* A preliminary refusal can precede SelectionRequest */
#define MAX_DEPTH 16
#define CLIPBOARD_MAX (1024 * 1024)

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
	Window (*GetSelectionOwner)(Display *, Atom);
	int (*ConvertSelection)(Display *, Atom, Atom, Atom, Window, Time);
	Bool (*TranslateCoordinates)(Display *, Window, Window, int, int, int *, int *, Window *);
	Bool (*QueryPointer)(Display *, Window, Window *, Window *, int *, int *, int *, int *, unsigned int *);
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
	LOAD(GetSelectionOwner)
	LOAD(ConvertSelection)
	LOAD(TranslateCoordinates)
	LOAD(QueryPointer)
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
	Atom enter, position, status, leave, drop, finished, selection, proxy, aware, action, actions, uri_list, targets,
		stamp;
} Drag;

static long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

/* Next event, or 0 when none came before the deadline */
static int next_event(Display *display, XEvent *ev, long deadline)
{
	while (now_ms() < deadline)
	{
		struct pollfd p = {ConnectionNumber(display), POLLIN, 0};
		long left = deadline - now_ms();

		if (x.Pending(display))
		{
			x.NextEvent(display, ev);
			return 1;
		}
		if (left > 0)
			poll(&p, 1, (int)left);
	}
	return 0;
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
static int serve(Drag *g, XSelectionRequestEvent *rq, const char *list)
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
	return reply.xselection.property != None && rq->target == g->uri_list;
}

static int transfer(Drag *g, int px, int py, const char *list)
{
	long deadline;
	int version, accepted = 0, served = 0, rejected = 0, preview = 0, retried = 0;
	long coordinates = ((long)(px & 0xffff) << 16) | (py & 0xffff);
	Time stamp;
	XEvent ev;

	// A timestamp from the server, for the selection and the messages
	g->source = x.CreateSimpleWindow(g->d, g->root, -10, -10, 1, 1, 0, 0, 0);
	x.SelectInput(g->d, g->source, PropertyChangeMask);
	x.ChangeProperty(g->d, g->source, g->stamp, XA_STRING, 8, PropModeReplace, (const unsigned char *)"", 0);
	deadline = now_ms() + WAIT_STAMP_MS;
	do
		if (!next_event(g->d, &ev, deadline))
			return XDNDHOST_REFUSED;
	while (ev.type != PropertyNotify);
	stamp = ev.xproperty.time;

	if (!(version = find_target(g, px, py)))
		return XDNDHOST_REFUSED;
	x.SetSelectionOwner(g->d, g->selection, g->source, stamp);
	x.ChangeProperty(g->d, g->source, g->actions, XA_ATOM, 32, PropModeReplace, (const unsigned char *)&g->action, 1);

	send_message(g, g->enter, (long)version << 24, (long)g->uri_list, None, None);
	send_message(g, g->position, 0, coordinates, (long)stamp, (long)g->action);

	deadline = now_ms() + WAIT_ANSWER_MS;
	while (next_event(g->d, &ev, deadline))
	{
		if (ev.type == ClientMessage && ev.xclient.message_type == g->status &&
			(Window)ev.xclient.data.l[0] == g->target)
		{
			if (accepted)
				continue;
			if (ev.xclient.data.l[1] & 1)
			{
				accepted = 1;
				send_message(g, g->drop, 0, (long)stamp, 0, 0);
				deadline = now_ms() + WAIT_ANSWER_MS;
			}
			else
			{
				if (retried)
					break;
				rejected = 1;
				deadline = now_ms() + WAIT_PREVIEW_MS;
			}
		}
		else if (ev.type == SelectionRequest)
		{
			if (serve(g, &ev.xselectionrequest, list))
			{
				if (!accepted)
					preview = 1;
				else if (!served)
				{
					served = 1;
					deadline = now_ms() + WAIT_FINISHED_MS;
				}
			}
		}
		else if (accepted && ev.type == ClientMessage && ev.xclient.message_type == g->finished &&
				 (Window)ev.xclient.data.l[0] == g->target)
		{
			// Version 5 says whether the target took the files
			if (version >= 5)
				return (ev.xclient.data.l[1] & 1) ? XDNDHOST_TAKEN : XDNDHOST_REFUSED;
			return served || preview ? XDNDHOST_TAKEN : XDNDHOST_REFUSED;
		}

		// Caja and other GTK targets can inspect the files during the first
		// position and only accept when they get another position afterwards.
		if (!accepted && rejected && preview && !retried)
		{
			retried = 1;
			send_message(g, g->position, 0, coordinates, (long)stamp, (long)g->action);
			deadline = now_ms() + WAIT_ANSWER_MS;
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
	Window pointer_root, child;
	int root_x, root_y, local_x, local_y;
	unsigned int modifiers;
	int move = x.QueryPointer(g.d, g.root, &pointer_root, &child, &root_x, &root_y, &local_x, &local_y, &modifiers) &&
			   (modifiers & (ShiftMask | ControlMask)) == ShiftMask;

	g.enter = x.InternAtom(g.d, "XdndEnter", False);
	g.position = x.InternAtom(g.d, "XdndPosition", False);
	g.status = x.InternAtom(g.d, "XdndStatus", False);
	g.leave = x.InternAtom(g.d, "XdndLeave", False);
	g.drop = x.InternAtom(g.d, "XdndDrop", False);
	g.finished = x.InternAtom(g.d, "XdndFinished", False);
	g.selection = x.InternAtom(g.d, "XdndSelection", False);
	g.proxy = x.InternAtom(g.d, "XdndProxy", False);
	g.aware = x.InternAtom(g.d, "XdndAware", False);
	g.action = x.InternAtom(g.d, move ? "XdndActionMove" : "XdndActionCopy", False);
	g.actions = x.InternAtom(g.d, "XdndActionList", False);
	g.uri_list = x.InternAtom(g.d, "text/uri-list", False);
	g.targets = x.InternAtom(g.d, "TARGETS", False);
	g.stamp = x.InternAtom(g.d, "DOPUS_XDND_STAMP", False);

	result = transfer(&g, px, py, list);

	// Closing the connection destroys the window and gives up the selection
	x.CloseDisplay(g.d);
	free(list);
	return result;
}

/****************************** The file clipboard ******************************/

static const char *const types[] = {"x-special/gnome-copied-files", "x-special/mate-copied-files", "text/uri-list"};
enum { GNOME_FILES, MATE_FILES, URI_LIST, TARGETS, TARGET_COUNT };

// A different window for every Copy or Cut. An old SelectionClear or a
// Paste already running must never discard a newer selection.
struct FileOffer
{
	xcb_window_t window;
	char *uris, *files, *dir;
	char **names;
	int count;
};

static pthread_mutex_t clipboard_lock = PTHREAD_MUTEX_INITIALIZER;
static xcb_connection_t *connection;
static xcb_window_t root;
static xcb_atom_t selection_atom, targets[TARGET_COUNT];
static struct FileOffer offer;
static int cutting;

static xcb_atom_t clipboard_atom(const char *name)
{
	xcb_intern_atom_reply_t *reply =
		xcb_intern_atom_reply(connection, xcb_intern_atom(connection, 0, strlen(name), name), NULL);
	xcb_atom_t atom = reply ? reply->atom : XCB_NONE;
	free(reply);
	return atom;
}

// Only the session task reads from this connection after startup.
int xdndhost_clipboard_init(void)
{
	connection = xcb_connect(NULL, NULL);
	if (xcb_connection_has_error(connection))
		return -1;
	root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
	selection_atom = clipboard_atom("CLIPBOARD");
	for (int i = 0; i < TARGET_COUNT; ++i)
		targets[i] = clipboard_atom(i == TARGETS ? "TARGETS" : types[i]);
	return xcb_get_file_descriptor(connection);
}

static void free_offer(struct FileOffer *old)
{
	if (old->window)
		xcb_destroy_window(connection, old->window);
	for (int i = 0; i < old->count; ++i)
		free(old->names[i]);
	free(old->names);
	free(old->dir);
	free(old->uris);
	free(old->files);
	memset(old, 0, sizeof(*old));
}

void xdndhost_clipboard_stop(void)
{
	pthread_mutex_lock(&clipboard_lock);
	free_offer(&offer);
	if (connection)
		xcb_disconnect(connection);
	connection = NULL;
	pthread_mutex_unlock(&clipboard_lock);
}

static int compare_names(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

int xdndhost_cut(const char *dir, const char *name)
{
	if (!__atomic_load_n(&cutting, __ATOMIC_ACQUIRE))
		return 0;
	pthread_mutex_lock(&clipboard_lock);
	int cut = offer.count && !strcmp(offer.dir, dir) &&
			  bsearch(&name, offer.names, offer.count, sizeof(char *), compare_names);
	pthread_mutex_unlock(&clipboard_lock);
	return cut;
}

// Preserve the leaf itself, including a symlink. Only the URI needs
// the conversion from the spelling the lister uses for a colon.
static char *entry_uris(const char *dir, const char *const *names, int count)
{
	char **paths = calloc(count, sizeof(*paths));
	const char *sep = dir[strlen(dir) - 1] == '/' ? "" : "/";
	char *list = NULL;
	size_t total = 0;
	if (!paths)
		return NULL;
	int i;
	for (i = 0; i < count; ++i)
	{
		int len = asprintf(&paths[i], "%s%s%s", dir, sep, names[i]);
		if (len < 0)
			break;
		HostNameFromAmiga(paths[i] + len - strlen(names[i]));
		total += len;
		if (total > CLIPBOARD_MAX)
		{
			free(paths[i]);
			break;
		}
	}
	if (i == count)
		list = uri_list((const char *const *)paths, count);
	while (i)
		free(paths[--i]);
	free(paths);
	return list;
}

static int prepare_offer(struct FileOffer *next, const char *dir, const char *const *names, int count, int cut)
{
	if (count < 1 || count > CLIPBOARD_MAX / 9 || !dir || *dir != '/')
		return 0;
	next->uris = entry_uris(dir, names, count);
	if (!next->uris || strlen(next->uris) + 5 > CLIPBOARD_MAX || !(next->files = malloc(strlen(next->uris) + 6)))
		return 0;
	// GNOME and MATE use LF and no final newline, the URI list uses CRLF.
	strcpy(next->files, cut ? "cut\n" : "copy\n");
	char *out = next->files + strlen(next->files);
	for (char *p = next->uris; *p; ++p)
		if (*p != '\r')
			*out++ = *p;
	out[-1] = 0;
	if (!cut)
		return 1;
	if (!(next->dir = strdup(dir)) || !(next->names = calloc(count, sizeof(char *))))
		return 0;
	while (next->count < count)
	{
		if (!(next->names[next->count] = strdup(names[next->count])))
			return 0;
		++next->count;
	}
	qsort(next->names, count, sizeof(char *), compare_names);
	return 1;
}

int xdndhost_offer(const char *dir, const char *const *names, int count, int cut)
{
	struct FileOffer next = {0};
	int ok = 0;
	if (prepare_offer(&next, dir, names, count, cut))
	{
		pthread_mutex_lock(&clipboard_lock);
		if (connection && !xcb_connection_has_error(connection))
		{
			next.window = xcb_generate_id(connection);
			xcb_create_window(connection,
							  XCB_COPY_FROM_PARENT,
							  next.window,
							  root,
							  0,
							  0,
							  1,
							  1,
							  0,
							  XCB_WINDOW_CLASS_INPUT_ONLY,
							  XCB_COPY_FROM_PARENT,
							  0,
							  NULL);
			xcb_set_selection_owner(connection, next.window, selection_atom, XCB_CURRENT_TIME);
			free_offer(&offer);
			offer = next;
			__atomic_store_n(&cutting, cut, __ATOMIC_RELEASE);
			ok = xcb_flush(connection) > 0;
			memset(&next, 0, sizeof(next));
		}
		pthread_mutex_unlock(&clipboard_lock);
	}
	free_offer(&next);
	return ok;
}

static int discard_offer(void)
{
	int redraw = offer.count != 0;
	__atomic_store_n(&cutting, 0, __ATOMIC_RELEASE);
	free_offer(&offer);
	xcb_flush(connection);
	return redraw;
}

int xdndhost_consume(unsigned long owner)
{
	pthread_mutex_lock(&clipboard_lock);
	int redraw = offer.count && offer.window == owner && discard_offer();
	pthread_mutex_unlock(&clipboard_lock);
	return redraw;
}

static void send_files(xcb_selection_request_event_t *request)
{
	xcb_atom_t prop = request->property ? request->property : request->target;
	xcb_selection_notify_event_t reply = {.response_type = XCB_SELECTION_NOTIFY,
										  .time = request->time,
										  .requestor = request->requestor,
										  .selection = request->selection,
										  .target = request->target};
	for (int i = 0; request->owner == offer.window && i < TARGET_COUNT; ++i)
	{
		if (request->target != targets[i])
			continue;
		if (i == TARGETS)
			xcb_change_property(
				connection, XCB_PROP_MODE_REPLACE, request->requestor, prop, XCB_ATOM_ATOM, 32, TARGET_COUNT, targets);
		else
		{
			const char *data = i == URI_LIST ? offer.uris : offer.files;
			size_t left = strlen(data);
			int mode = XCB_PROP_MODE_REPLACE;
			while (left)
			{
				size_t n = left < 65536 ? left : 65536;
				xcb_change_property(connection, mode, request->requestor, prop, targets[i], 8, n, data);
				mode = XCB_PROP_MODE_APPEND;
				left -= n;
				data += n;
			}
		}
		reply.property = prop;
		break;
	}
	// SendEvent always takes a full X event, including the padding.
	xcb_generic_event_t event = {0};
	memcpy(&event, &reply, sizeof(reply));
	xcb_send_event(connection, 0, request->requestor, 0, (const char *)&event);
	xcb_flush(connection);
}

int xdndhost_clipboard_poll(void)
{
	xcb_generic_event_t *event;
	int redraw = 0;
	pthread_mutex_lock(&clipboard_lock);
	while (connection && (event = xcb_poll_for_event(connection)))
	{
		if (event->response_type == XCB_SELECTION_REQUEST)
			send_files((xcb_selection_request_event_t *)event);
		else if (event->response_type == XCB_SELECTION_CLEAR &&
				 ((xcb_selection_clear_event_t *)event)->owner == offer.window)
			redraw |= discard_offer();
		free(event);
	}
	pthread_mutex_unlock(&clipboard_lock);
	return redraw;
}

// The file formats above and the image targets GTK can paste as PNG.
static int can_paste_types(Display *d, const Atom *atoms, unsigned long n)
{
	static const char *const images[] = {"image/png", "image/jpeg", "image/gif", "image/bmp"};
	for (unsigned long i = 0; i < n; ++i)
		if (atoms[i] == targets[GNOME_FILES] || atoms[i] == targets[MATE_FILES] || atoms[i] == targets[URI_LIST])
			return 1;
	for (size_t j = 0; j < sizeof(images) / sizeof(images[0]); ++j)
	{
		Atom image = x.InternAtom(d, images[j], True);
		for (unsigned long i = 0; image && i < n; ++i)
			if (atoms[i] == image)
				return 1;
	}
	return 0;
}

// Asking for TARGETS does not transfer a potentially large image or list.
// Keep a slow or unresponsive clipboard owner from holding up a popup.
static int offered_types(Display *d, Atom selection)
{
	Window w = x.CreateSimpleWindow(d, DefaultRootWindow(d), -10, -10, 1, 1, 0, 0, 0);
	Atom target = x.InternAtom(d, "TARGETS", False);
	XEvent event;
	long deadline = now_ms() + 150;
	x.ConvertSelection(d, selection, target, target, w, CurrentTime);
	x.Flush(d);
	while (next_event(d, &event, deadline))
	{
		if (event.type != SelectionNotify)
			continue;
		if (event.xselection.property != target)
			break;
		Atom type;
		int format, result = 0;
		unsigned long n, remaining;
		unsigned char *bytes = NULL;
		if (x.GetWindowProperty(d, w, target, 0, 1024, True, XA_ATOM, &type, &format, &n, &remaining, &bytes) ==
				Success &&
			type == XA_ATOM && format == 32)
			result = can_paste_types(d, (Atom *)bytes, n);
		if (bytes)
			x.Free(bytes);
		return result;
	}
	return 0;
}

int xdndhost_can_paste(void)
{
	Display *display;
	int kind = 0;
	if (pthread_once(&x_once, x_load) != 0 || !x_loaded || !(display = x.OpenDisplay(NULL)))
		return kind;
	Atom selection = x.InternAtom(display, "CLIPBOARD", False);
	Window owner = x.GetSelectionOwner(display, selection);
	if (owner)
	{
		pthread_mutex_lock(&clipboard_lock);
		int ours = owner == offer.window;
		pthread_mutex_unlock(&clipboard_lock);
		kind = ours || offered_types(display, selection);
	}
	x.CloseDisplay(display);
	return kind;
}

static int hex_digit(unsigned char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c |= 0x20;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// Decode a local file URI in place.
static char *clipboard_path(char *uri)
{
	char *path, *out, *in;

	if (strncasecmp(uri, "file://", 7))
		return NULL;
	path = uri + 7;
	if (!strncasecmp(path, "localhost/", 10))
		path += 9;
	if (path[0] != '/')
		return NULL;

	for (out = in = path; *in; ++in)
	{
		if (*in == '%')
		{
			int high = hex_digit(in[1]), low = high >= 0 ? hex_digit(in[2]) : -1;

			if (low < 0 || (high == 0 && low == 0))
				return NULL;
			*out++ = (char)(high * 16 + low);
			in += 2;
		}
		else
			*out++ = *in;
	}
	while (out > path + 1 && out[-1] == '/')
		--out;
	*out = 0;
	return path;
}

static char *
read_clipboard(Display *display, Window window, Atom selection, Atom target, Atom property, Atom incr, long deadline)
{
	XEvent event;
	char *list = NULL;
	size_t length = 0;
	int incremental = 0;

	x.ConvertSelection(display, selection, target, property, window, CurrentTime);
	x.Flush(display);
	while (next_event(display, &event, deadline))
	{
		Atom type;
		int format;
		unsigned long count, remaining;
		unsigned char *chunk = NULL;

		if (incremental)
		{
			if (event.type != PropertyNotify || event.xproperty.atom != property ||
				event.xproperty.state != PropertyNewValue)
				continue;
		}
		else
		{
			if (event.type != SelectionNotify || event.xselection.selection != selection ||
				event.xselection.target != target || event.xselection.requestor != window)
				continue;
			if (event.xselection.property != property)
				break;
		}

		int status = x.GetWindowProperty(display,
										 window,
										 property,
										 0,
										 CLIPBOARD_MAX / 4,
										 True,
										 AnyPropertyType,
										 &type,
										 &format,
										 &count,
										 &remaining,
										 &chunk);
		if (status != Success || remaining || !chunk)
		{
			if (chunk)
				x.Free(chunk);
			break;
		}
		if (!incremental && type == incr && format == 32)
		{
			x.Free(chunk);
			if (!(list = malloc(CLIPBOARD_MAX + 1)))
				break;
			incremental = 1;
			continue;
		}
		if (type != target || format != 8 || count > CLIPBOARD_MAX - length || memchr(chunk, 0, count))
		{
			x.Free(chunk);
			break;
		}
		if (!incremental)
			list = malloc(count + 1);
		if (list)
			memcpy(list + length, chunk, count);
		x.Free(chunk);
		length += count;
		if (!incremental || !count)
		{
			if (list)
				list[length] = 0;
			return list;
		}
	}
	free(list);
	return NULL;
}

int xdndhost_clipboard_files(ClipboardFile add, void *data, unsigned long *owner)
{
	Display *display;
	char *list = NULL, *next, *line;
	int move = 0;
	size_t type;

	if (pthread_once(&x_once, x_load) != 0 || !x_loaded || !(display = x.OpenDisplay(NULL)))
		return -1;

	Atom selection = x.InternAtom(display, "CLIPBOARD", False);
	if ((*owner = x.GetSelectionOwner(display, selection)) != None)
	{
		Window window = x.CreateSimpleWindow(display, DefaultRootWindow(display), -10, -10, 1, 1, 0, 0, 0);
		Atom property = x.InternAtom(display, "DOPUS_CLIPBOARD_FILES", False);
		Atom incr = x.InternAtom(display, "INCR", False);
		long deadline = now_ms() + WAIT_ANSWER_MS;

		x.SelectInput(display, window, PropertyChangeMask);
		for (type = 0; type < sizeof(types) / sizeof(types[0]) && now_ms() < deadline; ++type)
			if ((list = read_clipboard(
					 display, window, selection, x.InternAtom(display, types[type], False), property, incr, deadline)))
				break;
	}
	x.CloseDisplay(display);
	if (!list)
		return -1;

	next = list;
	if (type < sizeof(types) / sizeof(types[0]) - 1)
	{
		line = strsep(&next, "\r\n");
		if (!strcmp(line, "cut"))
			move = 1;
		else if (strcmp(line, "copy"))
			next = NULL;
	}
	while ((line = strsep(&next, "\r\n")))
	{
		char *path = clipboard_path(line);
		struct stat info, target;

		if (path && path[1] && lstat(path, &info) == 0)
		{
			int link = S_ISLNK(info.st_mode);
			int directory = S_ISDIR(info.st_mode) || (link && stat(path, &target) == 0 && S_ISDIR(target.st_mode));

			add(path, directory, link, data);
		}
	}
	free(list);
	return move;
}
