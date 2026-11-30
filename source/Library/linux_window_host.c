/* Linux window manager hints for AxRuntime windows. */

#include <stdlib.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include "linux_window_host.h"

struct WindowHint
{
	uint32_t address[3];
	xcb_window_t xid;
};

/* AxRT identifies its windows by PID and the Intuition window address.
   Look below the root as the window manager may have reparented the windows. */
static void find_windows(xcb_connection_t *connection,
						 xcb_window_t window,
						 xcb_atom_t atom,
						 struct WindowHint *hints,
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

		for (int i = 0; i < 2; i++)
		{
			if (value[0] == hints[i].address[0] && value[1] == hints[i].address[1] && value[2] == hints[i].address[2])
				hints[i].xid = window;
		}
	}
	free(property);
	if ((hints[0].xid && hints[1].xid) || depth == 4)
		return;

	tree = xcb_query_tree_reply(connection, xcb_query_tree(connection, window), NULL);
	if (!tree)
		return;
	children = xcb_query_tree_children(tree);
	count = xcb_query_tree_children_length(tree);
	for (int i = count - 1; i >= 0 && !(hints[0].xid && hints[1].xid); i--)
		find_windows(connection, children[i], atom, hints, depth + 1);
	free(tree);
}

void linux_window_set_transient(uintptr_t window, uintptr_t parent)
{
	static const char property_name[] = "_AXRT_WINDOW";
	const uint32_t pid = (uint32_t)getpid();
	struct WindowHint hints[] = {
		{{pid, (uint32_t)window, (uint32_t)((uint64_t)window >> 32)}, XCB_WINDOW_NONE},
		{{pid, (uint32_t)parent, (uint32_t)((uint64_t)parent >> 32)}, XCB_WINDOW_NONE},
	};
	int screen_number;
	xcb_connection_t *connection = xcb_connect(NULL, &screen_number);

	if (!xcb_connection_has_error(connection))
	{
		xcb_intern_atom_reply_t *property = xcb_intern_atom_reply(
			connection, xcb_intern_atom(connection, 1, sizeof(property_name) - 1, property_name), NULL);
		xcb_screen_iterator_t screen = xcb_setup_roots_iterator(xcb_get_setup(connection));

		for (int i = 0; i < screen_number && screen.rem; i++)
			xcb_screen_next(&screen);
		if (property && property->atom != XCB_ATOM_NONE && screen.rem)
		{
			find_windows(connection, screen.data->root, property->atom, hints, 0);
			if (hints[0].xid && hints[1].xid)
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
		}
		free(property);
	}
	xcb_disconnect(connection);
}
