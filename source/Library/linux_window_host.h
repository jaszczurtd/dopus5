#ifndef DOPUS_LINUX_WINDOW_HOST_H
#define DOPUS_LINUX_WINDOW_HOST_H

#include <stdint.h>

int linux_window_has_focus(uint32_t xid);
void linux_window_set_transient(uintptr_t window, uintptr_t parent);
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
