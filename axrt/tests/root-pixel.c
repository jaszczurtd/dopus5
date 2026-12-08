/* Sample one visible X11 pixel. A full-screen XWD can mask the pixels
 * behind a shaped window with black even where the desktop shows through. */
#include <stdio.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

int main(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	Display *display = XOpenDisplay(NULL);
	if (!display)
		return 1;
	int screen = DefaultScreen(display);
	int x = atoi(argv[1]), y = atoi(argv[2]);
	XImage *image = NULL;
	if (x >= 0 && y >= 0 && x < DisplayWidth(display, screen) && y < DisplayHeight(display, screen))
		image = XGetImage(display, RootWindow(display, screen), x, y, 1, 1, AllPlanes, ZPixmap);
	int ok = 0;
	if (image)
	{
		XColor colour = {.pixel = XGetPixel(image, 0, 0)};
		ok = XQueryColor(display, DefaultColormap(display, screen), &colour);
		if (ok)
			printf("%02x%02x%02x\n", colour.red >> 8, colour.green >> 8, colour.blue >> 8);
		XDestroyImage(image);
	}
	XCloseDisplay(display);
	return ok ? 0 : 1;
}
