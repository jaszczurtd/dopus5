/* Linux window manager hints for AxRuntime windows. */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include "linux_window_host.h"

/* A desktop can publish its new theme through XSettings after it writes
   dconf. Observe the manager and its serial independently of either file. */
int linux_window_xsettings_changed(struct LinuxXSettings *settings)
{
	if (!settings->connection)
	{
		char selection[40];
		int screen;
		settings->connection = xcb_connect(NULL, &screen);
		if (xcb_connection_has_error(settings->connection))
			return 0;
		snprintf(selection, sizeof(selection), "_XSETTINGS_S%d", screen);
		static const char property[] = "_XSETTINGS_SETTINGS";
		xcb_intern_atom_cookie_t sc = xcb_intern_atom(settings->connection, 0, strlen(selection), selection);
		xcb_intern_atom_cookie_t pc = xcb_intern_atom(settings->connection, 0, sizeof(property) - 1, property);
		xcb_intern_atom_reply_t *sel = xcb_intern_atom_reply(settings->connection, sc, NULL);
		xcb_intern_atom_reply_t *prop = xcb_intern_atom_reply(settings->connection, pc, NULL);
		settings->selection = sel ? sel->atom : XCB_ATOM_NONE;
		settings->property = prop ? prop->atom : XCB_ATOM_NONE;
		free(sel);
		free(prop);
	}
	if (!settings->selection || !settings->property)
		return 0;
	xcb_connection_t *c = settings->connection;
	xcb_get_selection_owner_reply_t *owner =
		xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, settings->selection), NULL);
	if (!owner)
		return 0;
	uint64_t stamp = (uint64_t)owner->owner << 32;
	if (owner->owner)
	{
		xcb_get_property_reply_t *rep = xcb_get_property_reply(
			c, xcb_get_property(c, 0, owner->owner, settings->property, settings->property, 0, 2), NULL);
		if (rep && rep->format == 8 && xcb_get_property_value_length(rep) == 8)
		{
			/* Compare the four serial bytes as written by the manager. */
			uint32_t serial;
			memcpy(&serial, (const char *)xcb_get_property_value(rep) + 4, sizeof(serial));
			stamp |= serial;
		}
		free(rep);
	}
	free(owner);
	int changed = stamp != settings->stamp;
	settings->stamp = stamp;
	return changed;
}

void linux_window_end_xsettings(struct LinuxXSettings *settings)
{
	if (settings->connection)
		xcb_disconnect(settings->connection);
}

/* The atom of that name, none when no client made it yet */
static xcb_atom_t existing_atom(xcb_connection_t *connection, const char *name)
{
	xcb_intern_atom_reply_t *atom =
		xcb_intern_atom_reply(connection, xcb_intern_atom(connection, 1, strlen(name), name), NULL);
	xcb_atom_t result = atom ? atom->atom : XCB_ATOM_NONE;
	free(atom);
	return result;
}

static xcb_atom_t window_address_atom(xcb_connection_t *connection)
{
	return existing_atom(connection, "_AXRT_WINDOW");
}

/* count CARDINAL values of a property of the window from the index first;
   0 when the window does not have that many */
static int cardinals(xcb_connection_t *connection,
					 xcb_window_t window,
					 xcb_atom_t atom,
					 uint32_t first,
					 uint32_t count,
					 uint32_t *values)
{
	xcb_get_property_reply_t *property = xcb_get_property_reply(
		connection, xcb_get_property(connection, 0, window, atom, XCB_ATOM_CARDINAL, first, count), NULL);
	int ok = property && property->type == XCB_ATOM_CARDINAL && property->format == 32 && property->value_len == count;

	if (ok)
		memcpy(values, xcb_get_property_value(property), count * sizeof(uint32_t));
	free(property);
	return ok;
}

int linux_window_work_area(int *left, int *top, int *width, int *height)
{
	int screen_number, found = 0;
	xcb_connection_t *connection = xcb_connect(NULL, &screen_number);

	if (!xcb_connection_has_error(connection))
	{
		xcb_screen_iterator_t screen = xcb_setup_roots_iterator(xcb_get_setup(connection));
		xcb_atom_t area = existing_atom(connection, "_NET_WORKAREA");
		uint32_t desktop = 0, value[4];

		for (int i = 0; i < screen_number && screen.rem; i++)
			xcb_screen_next(&screen);
		if (screen.rem && area)
		{
			xcb_window_t root = screen.data->root;
			xcb_atom_t current = existing_atom(connection, "_NET_CURRENT_DESKTOP");

			/* Four values (x, y, width, height) for each desktop; the first
			   when the list is shorter */
			if (!current || !cardinals(connection, root, current, 0, 1, &desktop) || desktop > 1024)
				desktop = 0;
			found = cardinals(connection, root, area, desktop * 4, 4, value) ||
					(desktop && cardinals(connection, root, area, 0, 4, value));
			if (found)
			{
				*left = (int)value[0];
				*top = (int)value[1];
				*width = (int)value[2];
				*height = (int)value[3];
			}
		}
	}
	xcb_disconnect(connection);
	return found;
}

struct WindowHint
{
	uint32_t address[3];
	xcb_window_t xid;
};

static int hints_found(const struct WindowHint *hints, unsigned int hint_count)
{
	for (unsigned int i = 0; i < hint_count; i++)
		if (!hints[i].xid)
			return 0;
	return 1;
}

/* AxRT identifies its windows by PID and the Intuition window address.
   Look below the root as the window manager may have reparented the windows. */
static void find_windows(xcb_connection_t *connection,
						 xcb_window_t window,
						 xcb_atom_t atom,
						 struct WindowHint *hints,
						 unsigned int hint_count,
						 unsigned int depth)
{
	xcb_get_property_reply_t *property;
	xcb_query_tree_reply_t *tree;
	xcb_window_t *children;
	int count;

	property = xcb_get_property_reply(
		connection, xcb_get_property(connection, 0, window, atom, XCB_ATOM_CARDINAL, 0, 3), NULL);
	if (property && property->type == XCB_ATOM_CARDINAL && property->format == 32 && property->value_len == 3 &&
		!property->bytes_after)
	{
		const uint32_t *value = xcb_get_property_value(property);

		for (unsigned int i = 0; i < hint_count; i++)
		{
			if (value[0] == hints[i].address[0] && value[1] == hints[i].address[1] && value[2] == hints[i].address[2])
				hints[i].xid = window;
		}
	}
	free(property);
	if (hints_found(hints, hint_count) || depth == 4)
		return;

	tree = xcb_query_tree_reply(connection, xcb_query_tree(connection, window), NULL);
	if (!tree)
		return;
	children = xcb_query_tree_children(tree);
	count = xcb_query_tree_children_length(tree);
	for (int i = count - 1; i >= 0 && !hints_found(hints, hint_count); i--)
		find_windows(connection, children[i], atom, hints, hint_count, depth + 1);
	free(tree);
}

static struct WindowHint window_hint(uintptr_t window)
{
	struct WindowHint hint = {{(uint32_t)getpid(), (uint32_t)window, (uint32_t)((uint64_t)window >> 32)},
							  XCB_WINDOW_NONE};

	return hint;
}

/* The X windows of these windows on the screen of the connection; 0 unless
   all of them are there */
static int find_on_screen(xcb_connection_t *connection,
						  int screen_number,
						  struct WindowHint *hints,
						  unsigned int hint_count)
{
	xcb_screen_iterator_t screen;
	xcb_atom_t atom;

	if (xcb_connection_has_error(connection) || !(atom = window_address_atom(connection)))
		return 0;
	screen = xcb_setup_roots_iterator(xcb_get_setup(connection));
	for (int i = 0; i < screen_number && screen.rem; i++)
		xcb_screen_next(&screen);
	if (!screen.rem)
		return 0;
	find_windows(connection, screen.data->root, atom, hints, hint_count, 0);
	return hints_found(hints, hint_count);
}

void linux_window_set_transient(uintptr_t window, uintptr_t parent)
{
	struct WindowHint hints[] = {window_hint(window), window_hint(parent)};
	int screen_number;
	xcb_connection_t *connection = xcb_connect(NULL, &screen_number);

	if (find_on_screen(connection, screen_number, hints, 2))
	{
		xcb_void_cookie_t change = xcb_change_property_checked(connection,
															   XCB_PROP_MODE_REPLACE,
															   hints[0].xid,
															   XCB_ATOM_WM_TRANSIENT_FOR,
															   XCB_ATOM_WINDOW,
															   32,
															   1,
															   &hints[1].xid);

		free(xcb_request_check(connection, change));
	}
	xcb_disconnect(connection);
}

/* A connection of its own and the X window of this window, XCB_WINDOW_NONE
   without one */
static xcb_connection_t *connect_to_window(uintptr_t window, xcb_window_t *xid)
{
	struct WindowHint hint = window_hint(window);
	int screen_number;
	xcb_connection_t *connection = xcb_connect(NULL, &screen_number);

	*xid = find_on_screen(connection, screen_number, &hint, 1) ? hint.xid : XCB_WINDOW_NONE;
	return connection;
}

int linux_window_box(uintptr_t window, int *left, int *top, int *width, int *height)
{
	xcb_window_t xid;
	xcb_connection_t *connection = connect_to_window(window, &xid);
	xcb_get_geometry_reply_t *size = NULL;
	xcb_translate_coordinates_reply_t *place = NULL;
	int found;

	if (xid)
		size = xcb_get_geometry_reply(connection, xcb_get_geometry(connection, xid), NULL);
	if (size)
		place = xcb_translate_coordinates_reply(
			connection, xcb_translate_coordinates(connection, xid, size->root, 0, 0), NULL);
	if ((found = place != NULL))
	{
		*left = place->dst_x;
		*top = place->dst_y;
		*width = size->width;
		*height = size->height;
	}
	free(place);
	free(size);
	xcb_disconnect(connection);
	return found;
}

int linux_window_maximised(uintptr_t window)
{
	int maximised = 0;
	xcb_window_t xid;
	xcb_connection_t *connection = connect_to_window(window, &xid);

	if (xid)
	{
		xcb_atom_t state = existing_atom(connection, "_NET_WM_STATE");
		xcb_atom_t height = existing_atom(connection, "_NET_WM_STATE_MAXIMIZED_VERT");
		xcb_atom_t width = existing_atom(connection, "_NET_WM_STATE_MAXIMIZED_HORZ");
		xcb_get_property_reply_t *property =
			xcb_get_property_reply(connection, xcb_get_property(connection, 0, xid, state, XCB_ATOM_ATOM, 0, 64), NULL);

		if (property && property->type == XCB_ATOM_ATOM && property->format == 32)
		{
			const xcb_atom_t *states = xcb_get_property_value(property);

			for (uint32_t i = 0; i < property->value_len; i++)
				maximised |= states[i] == height || states[i] == width;
		}
		free(property);
	}
	xcb_disconnect(connection);
	return maximised;
}

/* The window with keyboard focus can be a child of the GTK toplevel. */
int linux_window_has_focus(uint32_t xid)
{
	xcb_connection_t *connection = xcb_connect(NULL, NULL);
	xcb_get_input_focus_reply_t *focus = xcb_get_input_focus_reply(connection, xcb_get_input_focus(connection), NULL);
	xcb_window_t window = focus ? focus->focus : XCB_WINDOW_NONE;
	free(focus);
	while (window > XCB_INPUT_FOCUS_POINTER_ROOT && window != xid)
	{
		xcb_query_tree_reply_t *tree = xcb_query_tree_reply(connection, xcb_query_tree(connection, window), NULL);
		window = tree ? tree->parent : XCB_WINDOW_NONE;
		free(tree);
	}
	xcb_disconnect(connection);
	return window == xid;
}

/* A native frame receives the press itself. Match the top-level under the
   pointer to this client and distinguish its resize borders from its title bar. */
static int on_window_resize_border(xcb_connection_t *connection,
								   uintptr_t window,
								   const xcb_query_pointer_reply_t *pointer)
{
	if (!pointer->child)
		return 0;
	xcb_atom_t atom = window_address_atom(connection);
	struct WindowHint hint = window_hint(window);
	if (!atom)
		return 0;
	find_windows(connection, pointer->child, atom, &hint, 1, 0);
	xcb_window_t client = hint.xid;
	if (!client || client == pointer->child)
		return 0;

	xcb_translate_coordinates_cookie_t position_cookie =
		xcb_translate_coordinates(connection, pointer->root, client, pointer->root_x, pointer->root_y);
	xcb_get_geometry_cookie_t geometry_cookie = xcb_get_geometry(connection, client);
	xcb_get_geometry_cookie_t frame_cookie = xcb_get_geometry(connection, pointer->child);
	xcb_translate_coordinates_reply_t *position = xcb_translate_coordinates_reply(connection, position_cookie, NULL);
	xcb_get_geometry_reply_t *geometry = xcb_get_geometry_reply(connection, geometry_cookie, NULL);
	xcb_get_geometry_reply_t *frame = xcb_get_geometry_reply(connection, frame_cookie, NULL);
	int border = 0;
	if (position && geometry && frame)
	{
		int client_left = pointer->root_x - position->dst_x - frame->x;
		int client_top = pointer->root_y - position->dst_y - frame->y;
		/* The top extent includes the title. Use the frame's other resize
		   borders to identify the narrow strip above that title. */
		int top_border = frame->width - client_left - geometry->width;
		int bottom_border = frame->height - client_top - geometry->height;
		if (client_left > top_border)
			top_border = client_left;
		if (bottom_border > top_border)
			top_border = bottom_border;
		border = position->dst_x < 0 || position->dst_x >= geometry->width || position->dst_y >= geometry->height ||
				 (position->dst_y < 0 && pointer->root_y - frame->y < top_border);
	}
	free(position);
	free(geometry);
	free(frame);
	return border;
}

/* Once a size gadget or the client's own frame has started the drag, watch
   the primary button until the WM releases it. */
struct xcb_connection_t *linux_window_resize_pointer(struct xcb_connection_t *connection,
													 uintptr_t window,
													 int size_gadget_active,
													 int host_frame)
{
	int tracking = connection != NULL;
	if (!tracking && !size_gadget_active && !host_frame)
		return NULL;
	if (!connection)
		connection = xcb_connect(NULL, NULL);
	if (!xcb_connection_has_error(connection))
	{
		for (xcb_screen_iterator_t screen = xcb_setup_roots_iterator(xcb_get_setup(connection)); screen.rem;
			 xcb_screen_next(&screen))
		{
			xcb_query_pointer_reply_t *pointer =
				xcb_query_pointer_reply(connection, xcb_query_pointer(connection, screen.data->root), NULL);
			int dragging = pointer && pointer->same_screen && (pointer->mask & XCB_BUTTON_MASK_1) &&
						   (tracking || size_gadget_active || on_window_resize_border(connection, window, pointer));
			free(pointer);
			if (dragging)
				return connection;
		}
	}
	xcb_disconnect(connection);
	return NULL;
}

void linux_window_end_resize(struct xcb_connection_t *connection)
{
	if (connection)
		xcb_disconnect(connection);
}
