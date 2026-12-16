/*
 * tray-watcher: the tray of a desktop for gui-tray.sh, a host program on the
 * session bus (run-tests.sh gives the tests a bus of their own). It does what
 * a panel does with a StatusNotifierItem and its menu (com.canonical.dbusmenu):
 *
 *   tray-watcher watch <file>
 *       owns org.kde.StatusNotifierWatcher until SIGTERM; writes "ready" once
 *       it does, "item <bus name> <path>" for each item that registers and
 *       "gone <bus name>" when that item leaves the bus
 *   tray-watcher menu <bus name> <path>
 *       the item: "title <Title>", "id <Id>", "menu-only <ItemIsMenu>",
 *       "icons <width>x<height>..." (a pixmap whose data do not fit its size
 *       shows as "bad"), then each entry of its menu, "entry <label>" or
 *       "line" for a separator
 *   tray-watcher click <bus name> <path> <label>
 *       clicks that entry of the menu, as a panel does
 *   tray-watcher activate <bus name> <path>
 *       clicks the icon itself (Activate), as a panel does with the left
 *       button
 */

#include <gio/gio.h>
#include <glib-unix.h>
#include <stdio.h>
#include <string.h>

#define WATCHER "org.kde.StatusNotifierWatcher"
#define ITEM "org.kde.StatusNotifierItem"

static const char watcher_xml[] =
	"<node><interface name='org.kde.StatusNotifierWatcher'>"
	"<method name='RegisterStatusNotifierItem'><arg name='service' type='s' direction='in'/></method>"
	"<method name='RegisterStatusNotifierHost'><arg name='service' type='s' direction='in'/></method>"
	"<property name='RegisteredStatusNotifierItems' type='as' access='read'/>"
	"<property name='IsStatusNotifierHostRegistered' type='b' access='read'/>"
	"<property name='ProtocolVersion' type='i' access='read'/>"
	"<signal name='StatusNotifierItemRegistered'><arg type='s'/></signal>"
	"<signal name='StatusNotifierItemUnregistered'><arg type='s'/></signal>"
	"<signal name='StatusNotifierHostRegistered'/>"
	"</interface></node>";

static FILE *out;
static GMainLoop *loop;
static GPtrArray *items;

/* A line of the file of the watcher, as one write */
static void say(const char *what, const char *name, const char *path)
{
	fprintf(out, "%s%s%s%s%s\n", what, name ? " " : "", name ? name : "", path ? " " : "", path ? path : "");
	fflush(out);
}

static void item_gone(GDBusConnection *bus, const char *name, gpointer unused)
{
	(void)bus, (void)unused;
	say("gone", name, NULL);
}

static void watcher_method(GDBusConnection *bus,
						   const char *sender,
						   const char *path,
						   const char *interface,
						   const char *method,
						   GVariant *parameters,
						   GDBusMethodInvocation *invocation,
						   gpointer unused)
{
	(void)path, (void)interface, (void)unused;
	if (!strcmp(method, "RegisterStatusNotifierItem"))
	{
		const char *service;
		g_variant_get(parameters, "(&s)", &service);
		// The bus name of the item, or the path of the item of the sender
		const char *name = service[0] == '/' ? sender : service;
		const char *item = service[0] == '/' ? service : "/StatusNotifierItem";
		say("item", name, item);
		g_ptr_array_add(items, g_strconcat(name, item, NULL));
		g_bus_watch_name_on_connection(bus, name, G_BUS_NAME_WATCHER_FLAGS_NONE, NULL, item_gone, NULL, NULL);
		g_dbus_connection_emit_signal(bus,
									  NULL,
									  "/StatusNotifierWatcher",
									  WATCHER,
									  "StatusNotifierItemRegistered",
									  g_variant_new("(s)", service),
									  NULL);
	}
	g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *watcher_property(GDBusConnection *bus,
								  const char *sender,
								  const char *path,
								  const char *interface,
								  const char *name,
								  GError **error,
								  gpointer unused)
{
	(void)bus, (void)sender, (void)path, (void)interface, (void)error, (void)unused;
	if (!strcmp(name, "RegisteredStatusNotifierItems"))
		return g_variant_new_strv((const char *const *)items->pdata, items->len);
	if (!strcmp(name, "IsStatusNotifierHostRegistered"))
		return g_variant_new_boolean(TRUE);
	return g_variant_new_int32(0);
}

static void acquired(GDBusConnection *bus, const char *name, gpointer unused)
{
	(void)bus, (void)name, (void)unused;
	say("ready", NULL, NULL);
}

static void lost(GDBusConnection *bus, const char *name, gpointer unused)
{
	(void)bus, (void)name, (void)unused;
	say("lost", NULL, NULL);
	g_main_loop_quit(loop);
}

static gboolean stop(gpointer unused)
{
	(void)unused;
	g_main_loop_quit(loop);
	return G_SOURCE_REMOVE;
}

static int watch(GDBusConnection *bus, const char *file)
{
	static const GDBusInterfaceVTable vtable = {watcher_method, watcher_property, NULL, {0}};
	GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(watcher_xml, NULL);

	if (!info || !(out = fopen(file, "a")))
		return 1;
	items = g_ptr_array_new_with_free_func(g_free);
	loop = g_main_loop_new(NULL, FALSE);
	if (!g_dbus_connection_register_object(
			bus, "/StatusNotifierWatcher", info->interfaces[0], &vtable, NULL, NULL, NULL))
		return 1;
	g_bus_own_name_on_connection(bus, WATCHER, G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE, acquired, lost, NULL, NULL);
	g_unix_signal_add(SIGTERM, stop, NULL);
	g_unix_signal_add(SIGINT, stop, NULL);
	g_main_loop_run(loop);
	return 0;
}

/* A property of the item, NULL without it */
static GVariant *item_property(GDBusConnection *bus, const char *name, const char *path, const char *property)
{
	GVariant *reply = g_dbus_connection_call_sync(bus,
												  name,
												  path,
												  "org.freedesktop.DBus.Properties",
												  "Get",
												  g_variant_new("(ss)", ITEM, property),
												  G_VARIANT_TYPE("(v)"),
												  G_DBUS_CALL_FLAGS_NONE,
												  5000,
												  NULL,
												  NULL);
	GVariant *value = NULL;

	if (reply)
	{
		g_variant_get(reply, "(v)", &value);
		g_variant_unref(reply);
	}
	return value;
}

static void print_string(GDBusConnection *bus,
						 const char *name,
						 const char *path,
						 const char *property,
						 const char *key)
{
	GVariant *value = item_property(bus, name, path, property);
	printf("%s %s\n",
		   key,
		   value && g_variant_is_of_type(value, G_VARIANT_TYPE_STRING) ? g_variant_get_string(value, NULL) : "?");
	if (value)
		g_variant_unref(value);
}

static void print_icons(GDBusConnection *bus, const char *name, const char *path)
{
	GVariant *pixmaps = item_property(bus, name, path, "IconPixmap");
	GVariantIter iter;
	GVariant *data;
	int width, height;

	printf("icons");
	if (pixmaps && g_variant_is_of_type(pixmaps, G_VARIANT_TYPE("a(iiay)")))
	{
		g_variant_iter_init(&iter, pixmaps);
		while (g_variant_iter_next(&iter, "(ii@ay)", &width, &height, &data))
		{
			if (width > 0 && height > 0 && g_variant_get_size(data) == (gsize)width * height * 4)
				printf(" %dx%d", width, height);
			else
				printf(" bad");
			g_variant_unref(data);
		}
	}
	printf("\n");
	if (pixmaps)
		g_variant_unref(pixmaps);
}

/* The menu of the item: prints its entries, or clicks the one labelled so */
static int menu(GDBusConnection *bus, const char *name, const char *path, const char *click)
{
	GVariant *menu_path = item_property(bus, name, path, "Menu"), *reply, *layout, *children, *child;
	GVariantIter iter;
	int found = 0;

	if (!menu_path || !g_variant_is_of_type(menu_path, G_VARIANT_TYPE_OBJECT_PATH))
		return 1;
	reply = g_dbus_connection_call_sync(bus,
										name,
										g_variant_get_string(menu_path, NULL),
										"com.canonical.dbusmenu",
										"GetLayout",
										g_variant_new("(ii@as)", 0, -1, g_variant_new_strv(NULL, 0)),
										G_VARIANT_TYPE("(u(ia{sv}av))"),
										G_DBUS_CALL_FLAGS_NONE,
										5000,
										NULL,
										NULL);
	if (!reply)
		return 1;
	layout = g_variant_get_child_value(reply, 1);
	children = g_variant_get_child_value(layout, 2);
	g_variant_iter_init(&iter, children);
	while (!found && g_variant_iter_next(&iter, "v", &child))
	{
		const char *label = "", *type = "standard";
		GVariant *props = g_variant_get_child_value(child, 1);
		int id;

		g_variant_get_child(child, 0, "i", &id);
		g_variant_lookup(props, "label", "&s", &label);
		g_variant_lookup(props, "type", "&s", &type);
		if (!click && !strcmp(type, "separator"))
			printf("line\n");
		else if (!click)
			printf("entry %s\n", label);
		else if (!strcmp(label, click))
		{
			GVariant *done =
				g_dbus_connection_call_sync(bus,
											name,
											g_variant_get_string(menu_path, NULL),
											"com.canonical.dbusmenu",
											"Event",
											g_variant_new("(isvu)", id, "clicked", g_variant_new_int32(0), 0),
											NULL,
											G_DBUS_CALL_FLAGS_NONE,
											5000,
											NULL,
											NULL);
			found = done != NULL;
			if (done)
				g_variant_unref(done);
		}
		g_variant_unref(props);
		g_variant_unref(child);
	}
	g_variant_unref(children);
	g_variant_unref(layout);
	g_variant_unref(reply);
	g_variant_unref(menu_path);
	return click && !found;
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);

	if (!bus)
	{
		fprintf(stderr, "tray-watcher: no session bus: %s\n", error->message);
		return 1;
	}
	if (argc == 3 && !strcmp(argv[1], "watch"))
		return watch(bus, argv[2]);
	if (argc == 4 && !strcmp(argv[1], "menu"))
	{
		GVariant *menu_only = item_property(bus, argv[2], argv[3], "ItemIsMenu");
		print_string(bus, argv[2], argv[3], "Title", "title");
		print_string(bus, argv[2], argv[3], "Id", "id");
		printf(
			"menu-only %d\n",
			menu_only && g_variant_is_of_type(menu_only, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(menu_only));
		if (menu_only)
			g_variant_unref(menu_only);
		print_icons(bus, argv[2], argv[3]);
		return menu(bus, argv[2], argv[3], NULL);
	}
	if (argc == 5 && !strcmp(argv[1], "click"))
		return menu(bus, argv[2], argv[3], argv[4]);
	if (argc == 4 && !strcmp(argv[1], "activate"))
	{
		GVariant *done = g_dbus_connection_call_sync(bus,
													 argv[2],
													 argv[3],
													 ITEM,
													 "Activate",
													 g_variant_new("(ii)", 0, 0),
													 NULL,
													 G_DBUS_CALL_FLAGS_NONE,
													 5000,
													 NULL,
													 NULL);
		if (done)
			g_variant_unref(done);
		return !done;
	}
	fprintf(stderr,
			"usage: tray-watcher watch <file> | menu <bus name> <path> | click <bus name> <path> <label> |\n"
			"       activate <bus name> <path>\n");
	return 2;
}
