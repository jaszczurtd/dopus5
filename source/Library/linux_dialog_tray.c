/*

Directory Opus 5
AxRT (Linux) port: the icon of DOpus in the tray of the desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * dopus-dialog with a "tray" request: a StatusNotifierItem of
 * freedesktop.org (the tray icon of KDE, MATE, Xfce, Cinnamon, LXQt and of
 * GNOME with the AppIndicator extension) with its menu as
 * com.canonical.dbusmenu, on the session bus through GDBus. The panel draws
 * the icon and the menu (on the right button); a click on the icon itself
 * (Activate) gives "code 1". The helper needs no display.
 *
 * The item registers with org.kde.StatusNotifierWatcher each time a watcher
 * comes up on the bus, so a panel that starts (or starts again) after DOpus
 * shows it too; without a watcher nothing shows. The item stays on the bus
 * until the helper ends: at the end of its input (DOpus quit or died) or at
 * "quit". The helper also checks for a new version of Linux Opus
 * (linux_dialog_update.c), as long as it runs.
 */

#include <errno.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux_dialog_tray.h"
#include "linux_dialog_update.h"

#define WATCHER_NAME "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"
#define ITEM_PATH "/StatusNotifierItem"
#define MENU_PATH "/MenuBar"
#define TRAY_ID "linux-opus"
#define MENU_REVISION 1

static const char item_xml[] =
	"<node><interface name='org.kde.StatusNotifierItem'>"
	"<property name='Category' type='s' access='read'/>"
	"<property name='Id' type='s' access='read'/>"
	"<property name='Title' type='s' access='read'/>"
	"<property name='Status' type='s' access='read'/>"
	"<property name='WindowId' type='i' access='read'/>"
	"<property name='IconName' type='s' access='read'/>"
	"<property name='IconPixmap' type='a(iiay)' access='read'/>"
	"<property name='OverlayIconName' type='s' access='read'/>"
	"<property name='OverlayIconPixmap' type='a(iiay)' access='read'/>"
	"<property name='AttentionIconName' type='s' access='read'/>"
	"<property name='AttentionIconPixmap' type='a(iiay)' access='read'/>"
	"<property name='AttentionMovieName' type='s' access='read'/>"
	"<property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
	"<property name='ItemIsMenu' type='b' access='read'/>"
	"<property name='Menu' type='o' access='read'/>"
	"<property name='IconThemePath' type='s' access='read'/>"
	"<method name='ContextMenu'><arg name='x' type='i'/><arg name='y' type='i'/></method>"
	"<method name='Activate'><arg name='x' type='i'/><arg name='y' type='i'/></method>"
	"<method name='SecondaryActivate'><arg name='x' type='i'/><arg name='y' type='i'/></method>"
	"<method name='Scroll'><arg name='delta' type='i'/><arg name='orientation' type='s'/></method>"
	"<signal name='NewTitle'/><signal name='NewIcon'/><signal name='NewAttentionIcon'/>"
	"<signal name='NewOverlayIcon'/><signal name='NewToolTip'/>"
	"<signal name='NewStatus'><arg name='status' type='s'/></signal>"
	"</interface></node>";

static const char menu_xml[] =
	"<node><interface name='com.canonical.dbusmenu'>"
	"<property name='Version' type='u' access='read'/>"
	"<property name='TextDirection' type='s' access='read'/>"
	"<property name='Status' type='s' access='read'/>"
	"<property name='IconThemePath' type='as' access='read'/>"
	"<method name='GetLayout'><arg name='parentId' type='i' direction='in'/>"
	"<arg name='recursionDepth' type='i' direction='in'/><arg name='propertyNames' type='as' direction='in'/>"
	"<arg name='revision' type='u' direction='out'/><arg name='layout' type='(ia{sv}av)' direction='out'/></method>"
	"<method name='GetGroupProperties'><arg name='ids' type='ai' direction='in'/>"
	"<arg name='propertyNames' type='as' direction='in'/>"
	"<arg name='properties' type='a(ia{sv})' direction='out'/></method>"
	"<method name='GetProperty'><arg name='id' type='i' direction='in'/><arg name='name' type='s' direction='in'/>"
	"<arg name='value' type='v' direction='out'/></method>"
	"<method name='Event'><arg name='id' type='i' direction='in'/><arg name='eventId' type='s' direction='in'/>"
	"<arg name='data' type='v' direction='in'/><arg name='timestamp' type='u' direction='in'/></method>"
	"<method name='EventGroup'><arg name='events' type='a(isvu)' direction='in'/>"
	"<arg name='idErrors' type='ai' direction='out'/></method>"
	"<method name='AboutToShow'><arg name='id' type='i' direction='in'/>"
	"<arg name='needUpdate' type='b' direction='out'/></method>"
	"<method name='AboutToShowGroup'><arg name='ids' type='ai' direction='in'/>"
	"<arg name='updatesNeeded' type='ai' direction='out'/><arg name='idErrors' type='ai' direction='out'/></method>"
	"<signal name='ItemsPropertiesUpdated'><arg name='updatedProps' type='a(ia{sv})'/>"
	"<arg name='removedProps' type='a(ias)'/></signal>"
	"<signal name='LayoutUpdated'><arg name='revision' type='u'/><arg name='parent' type='i'/></signal>"
	"<signal name='ItemActivationRequested'><arg name='id' type='i'/><arg name='timestamp' type='u'/></signal>"
	"</interface></node>";

static struct
{
	GMainLoop *loop;
	char *name; /* of the item on the bus, as it registers */
	const char *title;
	char *const *labels;
	int count;
	GVariant *pixmaps; /* IconPixmap */
	guint input;	   /* the watch of the input */
	struct DialogInputLine line;
} tray;

/******************************** The icon ********************************/

/* An image as a pixmap of the item: ARGB32 in network byte order */
static void add_pixmap(GVariantBuilder *pixmaps, GdkPixbuf *image)
{
	int width = gdk_pixbuf_get_width(image), height = gdk_pixbuf_get_height(image);
	int stride = gdk_pixbuf_get_rowstride(image), channels = gdk_pixbuf_get_n_channels(image);
	gboolean alpha = gdk_pixbuf_get_has_alpha(image);
	const guchar *pixels = gdk_pixbuf_read_pixels(image);
	gsize size = (gsize)width * height * 4;
	guchar *argb = g_malloc(size);

	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x)
		{
			const guchar *from = pixels + (gsize)y * stride + (gsize)x * channels;
			guchar *to = argb + ((gsize)y * width + x) * 4;
			to[0] = alpha ? from[3] : 0xff;
			to[1] = from[0];
			to[2] = from[1];
			to[3] = from[2];
		}
	g_variant_builder_add(pixmaps,
						  "(ii@ay)",
						  width,
						  height,
						  g_variant_new_from_data(G_VARIANT_TYPE_BYTESTRING, argb, size, TRUE, g_free, argb));
}

/* The icon, and smaller copies of it for the panels that draw the size
   closest to theirs as it is */
static GVariant *icon_pixmaps(GdkPixbuf *icon)
{
	static const int sizes[] = {16, 22, 24, 32, 48};
	GVariantBuilder pixmaps;

	g_variant_builder_init(&pixmaps, G_VARIANT_TYPE("a(iiay)"));
	if (icon)
	{
		int width = gdk_pixbuf_get_width(icon), height = gdk_pixbuf_get_height(icon);
		int side = MAX(width, height);

		for (unsigned int i = 0; i < G_N_ELEMENTS(sizes) && sizes[i] < side; ++i)
		{
			GdkPixbuf *small = gdk_pixbuf_scale_simple(
				icon, MAX(1, width * sizes[i] / side), MAX(1, height * sizes[i] / side), GDK_INTERP_HYPER);
			if (small)
			{
				add_pixmap(&pixmaps, small);
				g_object_unref(small);
			}
		}
		add_pixmap(&pixmaps, icon);
	}
	return g_variant_ref_sink(g_variant_builder_end(&pixmaps));
}

static GVariant *no_pixmaps(void)
{
	return g_variant_new_array(G_VARIANT_TYPE("(iiay)"), NULL, 0);
}

static GVariant *item_property(GDBusConnection *bus,
							   const char *sender,
							   const char *path,
							   const char *interface,
							   const char *name,
							   GError **error,
							   gpointer unused)
{
	(void)bus, (void)sender, (void)path, (void)interface, (void)error, (void)unused;
	if (!strcmp(name, "Category"))
		return g_variant_new_string("ApplicationStatus");
	if (!strcmp(name, "Id"))
		return g_variant_new_string(TRAY_ID);
	if (!strcmp(name, "Title"))
		return g_variant_new_string(tray.title);
	if (!strcmp(name, "Status"))
		return g_variant_new_string("Active");
	if (!strcmp(name, "WindowId"))
		return g_variant_new_int32(0);
	if (!strcmp(name, "IconPixmap"))
		return g_variant_ref(tray.pixmaps);
	if (!strcmp(name, "OverlayIconPixmap") || !strcmp(name, "AttentionIconPixmap"))
		return no_pixmaps();
	if (!strcmp(name, "ToolTip"))
		return g_variant_new("(s@a(iiay)ss)", "", no_pixmaps(), tray.title, "");
	if (!strcmp(name, "ItemIsMenu"))
		return g_variant_new_boolean(FALSE);
	if (!strcmp(name, "Menu"))
		return g_variant_new_object_path(MENU_PATH);
	// The names of icons and the theme path: none, the icon is the pixmap
	return g_variant_new_string("");
}

// Activate: a click on the icon, for DOpus. ContextMenu, SecondaryActivate,
// Scroll: nothing (the panel shows the menu itself)
static void item_method(GDBusConnection *bus,
						const char *sender,
						const char *path,
						const char *interface,
						const char *method,
						GVariant *parameters,
						GDBusMethodInvocation *invocation,
						gpointer unused)
{
	(void)bus, (void)sender, (void)path, (void)interface, (void)parameters, (void)unused;
	if (!strcmp(method, "Activate"))
	{
		printf("code 1\n");
		fflush(stdout);
	}
	g_dbus_method_invocation_return_value(invocation, NULL);
}

/******************************** The menu ********************************/

/* Entry i of the labels has the id i + 1; the root that holds them is 0 */
static gboolean menu_id_valid(int id)
{
	return id >= 0 && id <= tray.count;
}

static gboolean wanted(const char *const *names, const char *name)
{
	return !names || !*names || g_strv_contains(names, name);
}

/* The properties of an entry, those named (all without names); each has its
   default of the specification otherwise (enabled, visible, standard) */
static GVariant *menu_properties(int id, const char *const *names)
{
	GVariantBuilder props;

	g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
	if (id == 0)
	{
		if (wanted(names, "children-display"))
			g_variant_builder_add(&props, "{sv}", "children-display", g_variant_new_string("submenu"));
	}
	else if (!*tray.labels[id - 1])
	{
		if (wanted(names, "type"))
			g_variant_builder_add(&props, "{sv}", "type", g_variant_new_string("separator"));
	}
	else if (wanted(names, "label"))
	{
		// An underscore marks the key of an entry: the labels have none
		char **parts = g_strsplit(tray.labels[id - 1], "_", -1);
		g_variant_builder_add(&props, "{sv}", "label", g_variant_new_take_string(g_strjoinv("__", parts)));
		g_strfreev(parts);
	}
	return g_variant_builder_end(&props);
}

static GVariant *menu_layout(int id, int depth, const char *const *names)
{
	GVariantBuilder children;

	g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
	if (id == 0 && depth != 0)
		for (int entry = 1; entry <= tray.count; ++entry)
			g_variant_builder_add(&children, "v", menu_layout(entry, depth - 1, names));
	return g_variant_new("(i@a{sv}@av)", id, menu_properties(id, names), g_variant_builder_end(&children));
}

/* A click on an entry: its position for DOpus */
static void menu_event(int id, const char *event)
{
	if (!strcmp(event, "clicked") && id > 0 && *tray.labels[id - 1])
	{
		printf("button %d\n", id - 1);
		fflush(stdout);
	}
}

static void no_entry(GDBusMethodInvocation *invocation, int id)
{
	g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "No entry %d", id);
}

static void menu_group_properties(GVariant *parameters, GDBusMethodInvocation *invocation)
{
	GVariantBuilder found;
	GVariantIter *ids;
	const char **names;
	int id;

	g_variant_get(parameters, "(ai^a&s)", &ids, &names);
	g_variant_builder_init(&found, G_VARIANT_TYPE("a(ia{sv})"));
	if (!g_variant_iter_n_children(ids))
		for (id = 0; id <= tray.count; ++id)
			g_variant_builder_add(&found, "(i@a{sv})", id, menu_properties(id, names));
	while (g_variant_iter_next(ids, "i", &id))
		if (menu_id_valid(id))
			g_variant_builder_add(&found, "(i@a{sv})", id, menu_properties(id, names));
	g_dbus_method_invocation_return_value(invocation, g_variant_new("(@a(ia{sv}))", g_variant_builder_end(&found)));
	g_variant_iter_free(ids);
	g_free(names);
}

static void menu_property_value(GVariant *parameters, GDBusMethodInvocation *invocation)
{
	GVariant *value = NULL;
	const char *name;
	int id;

	g_variant_get(parameters, "(i&s)", &id, &name);
	if (menu_id_valid(id))
	{
		const char *only[] = {name, NULL};
		GVariant *props = g_variant_ref_sink(menu_properties(id, only));
		value = g_variant_lookup_value(props, name, NULL);
		g_variant_unref(props);
	}
	if (!value)
	{
		g_dbus_method_invocation_return_error(
			invocation, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "No property %s of entry %d", name, id);
		return;
	}
	g_dbus_method_invocation_return_value(invocation, g_variant_new("(v)", value));
	g_variant_unref(value);
}

static void menu_event_group(GVariant *parameters, GDBusMethodInvocation *invocation)
{
	GVariantBuilder errors;
	GVariantIter *events;
	const char *event;
	GVariant *data;
	guint32 time;
	int id;

	g_variant_builder_init(&errors, G_VARIANT_TYPE("ai"));
	g_variant_get(parameters, "(a(isvu))", &events);
	while (g_variant_iter_next(events, "(i&svu)", &id, &event, &data, &time))
	{
		if (menu_id_valid(id))
			menu_event(id, event);
		else
			g_variant_builder_add(&errors, "i", id);
		g_variant_unref(data);
	}
	g_variant_iter_free(events);
	g_dbus_method_invocation_return_value(invocation, g_variant_new("(@ai)", g_variant_builder_end(&errors)));
}

static void menu_method(GDBusConnection *bus,
						const char *sender,
						const char *path,
						const char *interface,
						const char *method,
						GVariant *parameters,
						GDBusMethodInvocation *invocation,
						gpointer unused)
{
	(void)bus, (void)sender, (void)path, (void)interface, (void)unused;
	if (!strcmp(method, "GetLayout"))
	{
		const char **names;
		int parent, depth;

		g_variant_get(parameters, "(ii^a&s)", &parent, &depth, &names);
		if (menu_id_valid(parent))
			g_dbus_method_invocation_return_value(
				invocation, g_variant_new("(u@(ia{sv}av))", MENU_REVISION, menu_layout(parent, depth, names)));
		else
			no_entry(invocation, parent);
		g_free(names);
	}
	else if (!strcmp(method, "GetGroupProperties"))
		menu_group_properties(parameters, invocation);
	else if (!strcmp(method, "GetProperty"))
		menu_property_value(parameters, invocation);
	else if (!strcmp(method, "Event"))
	{
		const char *event;
		GVariant *data;
		guint32 time;
		int id;

		g_variant_get(parameters, "(i&svu)", &id, &event, &data, &time);
		g_variant_unref(data);
		if (!menu_id_valid(id))
		{
			no_entry(invocation, id);
			return;
		}
		menu_event(id, event);
		g_dbus_method_invocation_return_value(invocation, NULL);
	}
	else if (!strcmp(method, "EventGroup"))
		menu_event_group(parameters, invocation);
	else if (!strcmp(method, "AboutToShow"))
		g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", FALSE));
	else
		g_dbus_method_invocation_return_value(invocation,
											  g_variant_new("(@ai@ai)",
															g_variant_new_array(G_VARIANT_TYPE_INT32, NULL, 0),
															g_variant_new_array(G_VARIANT_TYPE_INT32, NULL, 0)));
}

static GVariant *menu_property(GDBusConnection *bus,
							   const char *sender,
							   const char *path,
							   const char *interface,
							   const char *name,
							   GError **error,
							   gpointer unused)
{
	(void)bus, (void)sender, (void)path, (void)interface, (void)error, (void)unused;
	if (!strcmp(name, "Version"))
		return g_variant_new_uint32(3);
	if (!strcmp(name, "TextDirection"))
		return g_variant_new_string("ltr");
	if (!strcmp(name, "Status"))
		return g_variant_new_string("normal");
	return g_variant_new_strv(NULL, 0);
}

/******************************** The bus ********************************/

static void watcher_up(GDBusConnection *bus, const char *name, const char *owner, gpointer unused)
{
	(void)name, (void)owner, (void)unused;
	g_dbus_connection_call(bus,
						   WATCHER_NAME,
						   WATCHER_PATH,
						   WATCHER_NAME,
						   "RegisterStatusNotifierItem",
						   g_variant_new("(s)", tray.name),
						   NULL,
						   G_DBUS_CALL_FLAGS_NO_AUTO_START,
						   -1,
						   NULL,
						   NULL,
						   NULL);
}

static void name_acquired(GDBusConnection *bus, const char *name, gpointer unused)
{
	(void)name, (void)unused;
	g_bus_watch_name_on_connection(bus, WATCHER_NAME, G_BUS_NAME_WATCHER_FLAGS_NONE, watcher_up, NULL, NULL, NULL);
}

static void name_lost(GDBusConnection *bus, const char *name, gpointer unused)
{
	(void)bus, (void)name, (void)unused;
	g_main_loop_quit(tray.loop);
}

gboolean dialog_input_lines(int fd,
							struct DialogInputLine *line,
							gboolean (*take)(const char *text, void *data),
							void *data)
{
	char buf[64];
	ssize_t got = read(fd, buf, sizeof(buf));

	if (got < 0 && (errno == EINTR || errno == EAGAIN))
		return TRUE;
	for (ssize_t i = 0; i < got; ++i)
	{
		if (buf[i] != '\n')
		{
			if (line->used < sizeof(line->text) - 1)
				line->text[line->used++] = buf[i];
			continue;
		}
		line->text[line->used] = 0;
		line->used = 0;
		if (!take(line->text, data))
			return FALSE;
	}
	return got > 0;
}

/* A line from DOpus: "update-check 0|1", or "quit" (FALSE) */
static gboolean take_line(const char *text, void *unused)
{
	(void)unused;
	if (!strncmp(text, "update-check ", 13))
		dialog_update_switch(atoi(text + 13) != 0);
	return strcmp(text, "quit") != 0;
}

/* The input from DOpus, up to "quit" or its end */
static gboolean on_input(gint fd, GIOCondition condition, gpointer unused)
{
	(void)condition, (void)unused;
	if (dialog_input_lines(fd, &tray.line, take_line, NULL))
		return G_SOURCE_CONTINUE;
	tray.input = 0;
	g_main_loop_quit(tray.loop);
	return G_SOURCE_REMOVE;
}

int dialog_tray_run(const char *title,
					char *const *labels,
					int count,
					GdkPixbuf *icon,
					const struct DialogTrayUpdate *update)
{
	static const GDBusInterfaceVTable item_vtable = {item_method, item_property, NULL, {0}};
	static const GDBusInterfaceVTable menu_vtable = {menu_method, menu_property, NULL, {0}};
	GDBusNodeInfo *item_info = g_dbus_node_info_new_for_xml(item_xml, NULL);
	GDBusNodeInfo *menu_info = g_dbus_node_info_new_for_xml(menu_xml, NULL);
	GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	guint item = 0, menu = 0, owner = 0;
	int code = 1;

	tray.title = title;
	tray.labels = labels;
	tray.count = count;
	tray.pixmaps = icon_pixmaps(icon);
	tray.name = g_strdup_printf("org.kde.StatusNotifierItem-%d-1", (int)getpid());
	tray.loop = g_main_loop_new(NULL, FALSE);
	if (bus && item_info && menu_info &&
		(item = g_dbus_connection_register_object(
			 bus, ITEM_PATH, item_info->interfaces[0], &item_vtable, NULL, NULL, NULL)) &&
		(menu = g_dbus_connection_register_object(
			 bus, MENU_PATH, menu_info->interfaces[0], &menu_vtable, NULL, NULL, NULL)))
	{
		owner = g_bus_own_name_on_connection(
			bus, tray.name, G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE, name_acquired, name_lost, NULL, NULL);
		tray.input = g_unix_fd_add(0, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, NULL);
		dialog_update_start(bus, update->version, update->state, update->on, icon);
		g_main_loop_run(tray.loop);
		dialog_update_stop();
		code = 0;
	}
	if (tray.input)
		g_source_remove(tray.input);
	if (owner)
		g_bus_unown_name(owner);
	if (menu)
		g_dbus_connection_unregister_object(bus, menu);
	if (item)
		g_dbus_connection_unregister_object(bus, item);
	if (bus)
	{
		g_dbus_connection_flush_sync(bus, NULL, NULL);
		g_object_unref(bus);
	}
	if (menu_info)
		g_dbus_node_info_unref(menu_info);
	if (item_info)
		g_dbus_node_info_unref(item_info);
	g_main_loop_unref(tray.loop);
	g_free(tray.name);
	g_variant_unref(tray.pixmaps);
	return code;
}
