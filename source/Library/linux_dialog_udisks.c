/*

Directory Opus 5
AxRT (Linux) port: the name of a mounted file system through UDisks2, in
the forms of dopus-dialog

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include <gio/gio.h>
#include <string.h>
#include "linux_dialog_udisks.h"

#define UDISKS_NAME "org.freedesktop.UDisks2"
#define UDISKS_MANAGER "/org/freedesktop/UDisks2/Manager"
#define UDISKS_LOOKUP_MS 3000
/* polkit may ask for a password first */
#define UDISKS_SET_MS (5 * 60 * 1000)

/* The file systems whose name UDisks2 (libblockdev) changes while they are
   mounted; exFAT and NTFS need them unmounted */
static const char *const renamed_mounted[] = {"vfat", "ext2", "ext3", "ext4", "btrfs", "xfs", NULL};

static GVariant *empty_options(void)
{
	return g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0);
}

/* The properties of an interface of an object of UDisks2; NULL when the
   object does not have it */
static GVariant *udisks_properties(GDBusConnection *bus, const char *object, const char *interface)
{
	GVariant *all = NULL;
	GVariant *reply = g_dbus_connection_call_sync(bus,
												  UDISKS_NAME,
												  object,
												  "org.freedesktop.DBus.Properties",
												  "GetAll",
												  g_variant_new("(s)", interface),
												  G_VARIANT_TYPE("(a{sv})"),
												  G_DBUS_CALL_FLAGS_NO_AUTO_START,
												  UDISKS_LOOKUP_MS,
												  NULL,
												  NULL);
	if (reply)
	{
		all = g_variant_get_child_value(reply, 0);
		g_variant_unref(reply);
	}
	return all;
}

char *dialog_udisks_label(const char *device, char **object)
{
	GDBusConnection *bus;
	GVariantBuilder spec;
	GVariant *reply, *block = NULL, *filesystem = NULL;
	const char *path = NULL, *type = "", *name = "";
	gboolean read_only = TRUE;
	char *label = NULL;

	*object = NULL;
	// D-Bus takes the path as UTF-8
	if (!device || strncmp(device, "/dev/", 5) || !g_utf8_validate(device, -1, NULL) ||
		!(bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL)))
		return NULL;
	g_variant_builder_init(&spec, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&spec, "{sv}", "path", g_variant_new_string(device));
	reply = g_dbus_connection_call_sync(bus,
										UDISKS_NAME,
										UDISKS_MANAGER,
										"org.freedesktop.UDisks2.Manager",
										"ResolveDevice",
										g_variant_new("(@a{sv}@a{sv})", g_variant_builder_end(&spec), empty_options()),
										G_VARIANT_TYPE("(ao)"),
										G_DBUS_CALL_FLAGS_NONE,
										UDISKS_LOOKUP_MS,
										NULL,
										NULL);
	if (reply)
	{
		GVariant *objects = g_variant_get_child_value(reply, 0);
		if (g_variant_n_children(objects) == 1)
			g_variant_get_child(objects, 0, "&o", &path);
		if (path)
		{
			block = udisks_properties(bus, path, "org.freedesktop.UDisks2.Block");
			filesystem = udisks_properties(bus, path, "org.freedesktop.UDisks2.Filesystem");
		}
		if (block)
		{
			g_variant_lookup(block, "IdType", "&s", &type);
			g_variant_lookup(block, "IdLabel", "&s", &name);
			g_variant_lookup(block, "ReadOnly", "b", &read_only);
		}
		if (filesystem && !read_only && g_strv_contains(renamed_mounted, type))
		{
			label = g_strdup(name);
			*object = g_strdup(path);
		}
		if (block)
			g_variant_unref(block);
		if (filesystem)
			g_variant_unref(filesystem);
		g_variant_unref(objects);
		g_variant_unref(reply);
	}
	g_object_unref(bus);
	return label;
}

struct LabelCall
{
	DialogUdisksDone done;
	gpointer data;
};

static void label_set(GObject *source, GAsyncResult *result, gpointer user_data)
{
	struct LabelCall *call = user_data;
	GError *error = NULL;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);

	if (reply)
		g_variant_unref(reply);
	else
		g_dbus_error_strip_remote_error(error);
	call->done(reply ? NULL : error->message, call->data);
	g_clear_error(&error);
	g_free(call);
}

void dialog_udisks_set_label(const char *object, const char *name, DialogUdisksDone done, gpointer data)
{
	GError *error = NULL;
	GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
	struct LabelCall *call;

	if (!bus)
	{
		done(error->message, data);
		g_error_free(error);
		return;
	}
	call = g_new(struct LabelCall, 1);
	call->done = done;
	call->data = data;
	g_dbus_connection_call(bus,
						   UDISKS_NAME,
						   object,
						   "org.freedesktop.UDisks2.Filesystem",
						   "SetLabel",
						   g_variant_new("(s@a{sv})", name, empty_options()),
						   G_VARIANT_TYPE_UNIT,
						   G_DBUS_CALL_FLAGS_ALLOW_INTERACTIVE_AUTHORIZATION,
						   UDISKS_SET_MS,
						   NULL,
						   label_set,
						   call);
	g_object_unref(bus);
}
