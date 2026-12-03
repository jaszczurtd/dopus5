/* Read or own the UTF-8 X11 clipboard of the test display. */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <string.h>

static int read_clipboard(Display *display, Window window, Atom clipboard, Atom utf8)
{
	Atom property = XInternAtom(display, "DOPUS_TEST_CLIPBOARD", False);
	XEvent event;
	Atom type;
	int format;
	unsigned long length, remaining;
	unsigned char *data = NULL;
	int result = 1;

	XConvertSelection(display, clipboard, utf8, property, window, CurrentTime);
	XFlush(display);
	do
	{
		XNextEvent(display, &event);
	} while (event.type != SelectionNotify);
	if (event.xselection.property == None)
		return 1;
	if (XGetWindowProperty(
			display, window, property, 0, 16384, True, utf8, &type, &format, &length, &remaining, &data) == Success)
	{
		if (type == utf8 && format == 8 && !remaining && fwrite(data, 1, length, stdout) == length)
			result = 0;
		XFree(data);
	}
	return result;
}

static int own_clipboard(Display *display, Window window, Atom clipboard, Atom utf8, const char *text)
{
	Atom targets = XInternAtom(display, "TARGETS", False);
	Atom supported[] = {targets, utf8, XA_STRING};

	XSetSelectionOwner(display, clipboard, window, CurrentTime);
	if (XGetSelectionOwner(display, clipboard) != window)
		return 1;
	puts("ready");
	fflush(stdout);

	for (;;)
	{
		XEvent event, reply = {0};
		XSelectionRequestEvent *request = &event.xselectionrequest;
		Atom property;

		XNextEvent(display, &event);
		if (event.type == SelectionClear)
			return 0;
		if (event.type != SelectionRequest)
			continue;

		property = request->property == None ? request->target : request->property;
		if (request->target == targets)
			XChangeProperty(display,
							request->requestor,
							property,
							XA_ATOM,
							32,
							PropModeReplace,
							(const unsigned char *)supported,
							3);
		else if (request->target == utf8 || request->target == XA_STRING)
			XChangeProperty(display,
							request->requestor,
							property,
							request->target,
							8,
							PropModeReplace,
							(const unsigned char *)text,
							strlen(text));
		else
			property = None;

		reply.xselection.type = SelectionNotify;
		reply.xselection.display = display;
		reply.xselection.requestor = request->requestor;
		reply.xselection.selection = request->selection;
		reply.xselection.target = request->target;
		reply.xselection.property = property;
		reply.xselection.time = request->time;
		XSendEvent(display, request->requestor, False, 0, &reply);
		XFlush(display);
	}
}

int main(int argc, char **argv)
{
	Display *display;
	Window window;
	Atom clipboard, utf8;
	int result;

	if (!((argc == 2 && strcmp(argv[1], "read") == 0) || (argc == 3 && strcmp(argv[1], "write") == 0)))
		return 2;
	if (!(display = XOpenDisplay(NULL)))
		return 1;

	window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
	clipboard = XInternAtom(display, "CLIPBOARD", False);
	utf8 = XInternAtom(display, "UTF8_STRING", False);
	result = argc == 2 ? read_clipboard(display, window, clipboard, utf8)
					   : own_clipboard(display, window, clipboard, utf8, argv[2]);
	XCloseDisplay(display);
	return result;
}
