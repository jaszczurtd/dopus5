/* Read or own the X11 clipboard of the test display. read TARGETS prints
   the names of the owner's targets, one a line. read exits with 1 when the
   owner refuses the target and with 3 when it gives data of another type. */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int print_targets(Display *display, const unsigned char *data, unsigned long count)
{
	const Atom *atoms = (const Atom *)data;
	unsigned long i;

	for (i = 0; i < count; ++i)
	{
		char *name = XGetAtomName(display, atoms[i]);

		if (!name)
			return 1;
		puts(name);
		XFree(name);
	}
	return 0;
}

static int read_clipboard(Display *display, Window window, Atom clipboard, Atom target)
{
	Atom targets = XInternAtom(display, "TARGETS", False);
	Atom property = XInternAtom(display, "DOPUS_TEST_CLIPBOARD", False);
	XEvent event;
	Atom type;
	int format;
	unsigned long length, remaining;
	unsigned char *data = NULL;
	int result = 1;

	XConvertSelection(display, clipboard, target, property, window, CurrentTime);
	XFlush(display);
	do
	{
		XNextEvent(display, &event);
	} while (event.type != SelectionNotify);
	if (event.xselection.property == None)
		return 1;
	if (XGetWindowProperty(
			display, window, property, 0, 16384, True, AnyPropertyType, &type, &format, &length, &remaining, &data) ==
		Success)
	{
		if (target == targets && type == XA_ATOM && format == 32 && !remaining)
			result = print_targets(display, data, length);
		else if (type == target && format == 8 && !remaining && fwrite(data, 1, length, stdout) == length)
			result = 0;
		else if (type != target)
			result = 3;
		XFree(data);
	}
	return result;
}

static int
own_clipboard(Display *display, Window window, Atom clipboard, Atom type, int text_mode, const void *bytes, int length)
{
	Atom targets = XInternAtom(display, "TARGETS", False);
	Atom supported[] = {targets, type, XA_STRING};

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
		if (type == None)
		{
			/* The owner exits before sending SelectionNotify. */
			puts("requested");
			return 0;
		}

		property = request->property == None ? request->target : request->property;
		if (request->target == targets)
			XChangeProperty(display,
							request->requestor,
							property,
							XA_ATOM,
							32,
							PropModeReplace,
							(const unsigned char *)supported,
							text_mode ? 3 : 2);
		else if (request->target == type || (text_mode && request->target == XA_STRING))
			XChangeProperty(display, request->requestor, property, request->target, 8, PropModeReplace, bytes, length);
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

/* Keep the fixture within one X11 property request. */
static unsigned char *read_image(const char *path, size_t *length)
{
	const size_t limit = 64 * 1024;
	FILE *file = fopen(path, "rb");
	if (!file)
		return NULL;
	unsigned char *image = malloc(limit);
	if (image)
		*length = fread(image, 1, limit, file);
	if (!*length || *length == limit || !feof(file) || ferror(file))
	{
		free(image);
		image = NULL;
	}
	fclose(file);
	return image;
}

// The command line is a command of the peer with its arguments
static int known_command(int argc, char **argv)
{
	static const struct
	{
		const char *name;
		int min, max;
	} commands[] = {{"drop", 2, 2}, {"read", 2, 3}, {"write", 3, 3}, {"write-type", 4, 4}, {"write-image", 3, 3}};
	unsigned i;

	for (i = 0; argc >= 2 && i < sizeof(commands) / sizeof(commands[0]); ++i)
		if (!strcmp(argv[1], commands[i].name))
			return argc >= commands[i].min && argc <= commands[i].max;
	return 0;
}

int main(int argc, char **argv)
{
	Display *display;
	Window window;
	Atom clipboard, utf8;
	int result, drop, reading, image_mode;
	unsigned char *image = NULL;
	size_t length = 0;

	if (!known_command(argc, argv))
		return 2;
	drop = !strcmp(argv[1], "drop");
	reading = !strcmp(argv[1], "read");
	image_mode = !strcmp(argv[1], "write-image");
	if (!(display = XOpenDisplay(NULL)))
		return 1;
	if (image_mode && !(image = read_image(argv[2], &length)))
	{
		XCloseDisplay(display);
		return 1;
	}

	window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
	clipboard = XInternAtom(display, "CLIPBOARD", False);
	utf8 = XInternAtom(display, "UTF8_STRING", False);
	if (drop)
		result = own_clipboard(display, window, clipboard, None, 0, NULL, 0);
	else if (reading)
		result = read_clipboard(display, window, clipboard, argc == 3 ? XInternAtom(display, argv[2], False) : utf8);
	else if (image_mode)
		result = own_clipboard(display, window, clipboard, XInternAtom(display, "image/png", False), 0, image, length);
	else
		result = own_clipboard(display,
							   window,
							   clipboard,
							   argc == 3 ? utf8 : XInternAtom(display, argv[2], False),
							   argc == 3,
							   argv[argc - 1],
							   strlen(argv[argc - 1]));
	free(image);
	XCloseDisplay(display);
	return result;
}
