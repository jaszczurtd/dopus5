#ifndef DOPUS_LINUX_WINDOW_HOST_H
#define DOPUS_LINUX_WINDOW_HOST_H

#include <stdint.h>

int linux_window_has_focus(uint32_t xid);
/* The work area of the current desktop: the screen without the panels of
   the desktop, as the window manager publishes it on the root window
   (_NET_WORKAREA). 0 without one (no window manager); the rectangle may
   reach beyond the screen. */
int linux_window_work_area(int *left, int *top, int *width, int *height);
void linux_window_set_transient(uintptr_t window, uintptr_t parent);
/* Where the X window of this Intuition window is on the screen; the window
   manager may have moved it, which Intuition gets to know a little later.
   0 when it is not found */
int linux_window_box(uintptr_t window, int *left, int *top, int *width, int *height);
/* Has the window manager maximised this Intuition window, in height, in
   width or both (_NET_WM_STATE)? */
int linux_window_maximised(uintptr_t window);
struct xcb_connection_t;
struct xcb_connection_t *linux_window_resize_pointer(struct xcb_connection_t *connection,
													 uintptr_t window,
													 int size_gadget_active,
													 int host_frame);
void linux_window_end_resize(struct xcb_connection_t *connection);

struct LinuxXSettings
{
	struct xcb_connection_t *connection;
	uint32_t selection, property;
	uint64_t stamp;
};
int linux_window_xsettings_changed(struct LinuxXSettings *settings);
void linux_window_end_xsettings(struct LinuxXSettings *settings);

#endif
