/*
 * udisks-fake.c: the part of UDisks2 that changes the name of a mounted
 * file system, on the system bus of the tests (DBUS_SYSTEM_BUS_ADDRESS,
 * run-tests.sh), for the Information window of a disk
 * (Library/linux_dialog_udisks.c).
 *
 *   udisks-fake <log> <device>,<type>,<label>[,nofs][,readonly]...
 *
 * Each disk is a block device of UDisks2 with that IdType and IdLabel;
 * nofs leaves out its Filesystem interface, readonly sets ReadOnly.
 * Manager.ResolveDevice finds a disk by its device file. Filesystem.SetLabel
 * writes "SetLabel <device> <label> interactive|plain" to the log (whether
 * the caller allows polkit to ask for a password) and takes the new name;
 * a vfat name longer than 11 characters fails as in UDisks2. Prints
 * "ready" once it owns the name of UDisks2, and runs until it is killed.
 */
#include <gio/gio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UDISKS_NAME "org.freedesktop.UDisks2"

struct Disk
{
	char *device, *type, *label, *path;
	gboolean filesystem, read_only;
};

static GPtrArray *disks;
static FILE *log_file;

static const char introspection[] =
	"<node>"
	" <interface name='org.freedesktop.UDisks2.Manager'>"
	"  <method name='ResolveDevice'>"
	"   <arg name='devspec' type='a{sv}' direction='in'/>"
	"   <arg name='options' type='a{sv}' direction='in'/>"
	"   <arg name='devices' type='ao' direction='out'/>"
	"  </method>"
	" </interface>"
	" <interface name='org.freedesktop.UDisks2.Block'>"
	"  <property name='IdLabel' type='s' access='read'/>"
	"  <property name='IdType' type='s' access='read'/>"
	"  <property name='ReadOnly' type='b' access='read'/>"
	" </interface>"
	" <interface name='org.freedesktop.UDisks2.Filesystem'>"
	"  <method name='SetLabel'>"
	"   <arg name='label' type='s' direction='in'/>"
	"   <arg name='options' type='a{sv}' direction='in'/>"
	"  </method>"
	" </interface>"
	"</node>";

static struct Disk *disk_at(const char *path)
{
	for (unsigned int i = 0; i < disks->len; ++i)
	{
		struct Disk *disk = g_ptr_array_index(disks, i);
		if (!strcmp(disk->path, path))
			return disk;
	}
	return NULL;
}

static void manager_call(GDBusConnection *bus,
						 const char *sender,
						 const char *path,
						 const char *interface,
						 const char *method,
						 GVariant *parameters,
						 GDBusMethodInvocation *call,
						 gpointer data)
{
	GVariant *spec;
	GVariantBuilder found;
	const char *device = NULL;

	(void)bus, (void)sender, (void)path, (void)interface, (void)method, (void)data;
	g_variant_get(parameters, "(@a{sv}@a{sv})", &spec, NULL);
	g_variant_lookup(spec, "path", "&s", &device);
	g_variant_builder_init(&found, G_VARIANT_TYPE("ao"));
	for (unsigned int i = 0; device && i < disks->len; ++i)
	{
		struct Disk *disk = g_ptr_array_index(disks, i);
		if (!strcmp(disk->device, device))
			g_variant_builder_add(&found, "o", disk->path);
	}
	g_dbus_method_invocation_return_value(call, g_variant_new("(ao)", &found));
	g_variant_unref(spec);
}

static GVariant *block_property(GDBusConnection *bus,
								const char *sender,
								const char *path,
								const char *interface,
								const char *name,
								GError **error,
								gpointer data)
{
	struct Disk *disk = disk_at(path);

	(void)bus, (void)sender, (void)interface, (void)data;
	if (!disk)
		;
	else if (!strcmp(name, "IdLabel"))
		return g_variant_new_string(disk->label);
	else if (!strcmp(name, "IdType"))
		return g_variant_new_string(disk->type);
	else if (!strcmp(name, "ReadOnly"))
		return g_variant_new_boolean(disk->read_only);
	g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "No property %s", name);
	return NULL;
}

static void filesystem_call(GDBusConnection *bus,
							const char *sender,
							const char *path,
							const char *interface,
							const char *method,
							GVariant *parameters,
							GDBusMethodInvocation *call,
							gpointer data)
{
	struct Disk *disk = disk_at(path);
	GDBusMessage *message = g_dbus_method_invocation_get_message(call);
	gboolean interactive =
		(g_dbus_message_get_flags(message) & G_DBUS_MESSAGE_FLAGS_ALLOW_INTERACTIVE_AUTHORIZATION) != 0;
	const char *label;

	(void)bus, (void)sender, (void)interface, (void)method, (void)data;
	g_variant_get(parameters, "(&s@a{sv})", &label, NULL);
	fprintf(log_file, "SetLabel %s %s %s\n", disk->device, label, interactive ? "interactive" : "plain");
	fflush(log_file);
	if (!strcmp(disk->type, "vfat") && strlen(label) > 11)
	{
		g_dbus_method_invocation_return_dbus_error(call,
												   "org.freedesktop.UDisks2.Error.Failed",
												   "Label for VFAT filesystem must be at most 11 characters long.");
		return;
	}
	g_free(disk->label);
	disk->label = g_strdup(label);
	g_dbus_method_invocation_return_value(call, NULL);
}

static void bus_acquired(GDBusConnection *bus, const char *name, gpointer data)
{
	GDBusNodeInfo *node = data;
	const GDBusInterfaceVTable manager = {manager_call, NULL, NULL, {0}};
	const GDBusInterfaceVTable block = {NULL, block_property, NULL, {0}};
	const GDBusInterfaceVTable filesystem = {filesystem_call, NULL, NULL, {0}};

	(void)name;
	g_dbus_connection_register_object(
		bus, "/org/freedesktop/UDisks2/Manager", node->interfaces[0], &manager, NULL, NULL, NULL);
	for (unsigned int i = 0; i < disks->len; ++i)
	{
		struct Disk *disk = g_ptr_array_index(disks, i);
		g_dbus_connection_register_object(bus, disk->path, node->interfaces[1], &block, NULL, NULL, NULL);
		if (disk->filesystem)
			g_dbus_connection_register_object(bus, disk->path, node->interfaces[2], &filesystem, NULL, NULL, NULL);
	}
}

static void name_acquired(GDBusConnection *bus, const char *name, gpointer data)
{
	(void)bus, (void)name, (void)data;
	printf("ready\n");
	fflush(stdout);
}

static void name_lost(GDBusConnection *bus, const char *name, gpointer data)
{
	(void)bus, (void)data;
	fprintf(stderr, "udisks-fake: no %s on the system bus\n", name);
	exit(1);
}

int main(int argc, char **argv)
{
	GDBusNodeInfo *node;

	if (argc < 3 || !(log_file = fopen(argv[1], "a")))
	{
		fprintf(stderr, "usage: udisks-fake <log> <device>,<type>,<label>[,nofs][,readonly]...\n");
		return 2;
	}
	disks = g_ptr_array_new();
	for (int i = 2; i < argc; ++i)
	{
		char **parts = g_strsplit(argv[i], ",", -1);
		struct Disk *disk = g_new0(struct Disk, 1);

		if (g_strv_length(parts) < 3)
		{
			fprintf(stderr, "udisks-fake: %s: <device>,<type>,<label> expected\n", argv[i]);
			return 2;
		}
		disk->device = g_strdup(parts[0]);
		disk->type = g_strdup(parts[1]);
		disk->label = g_strdup(parts[2]);
		disk->path = g_strdup_printf("/org/freedesktop/UDisks2/block_devices/fake%d", i - 1);
		disk->filesystem = !g_strv_contains((const char *const *)parts + 3, "nofs");
		disk->read_only = g_strv_contains((const char *const *)parts + 3, "readonly");
		g_ptr_array_add(disks, disk);
		g_strfreev(parts);
	}
	node = g_dbus_node_info_new_for_xml(introspection, NULL);
	g_bus_own_name(G_BUS_TYPE_SYSTEM,
				   UDISKS_NAME,
				   G_BUS_NAME_OWNER_FLAGS_NONE,
				   bus_acquired,
				   name_acquired,
				   name_lost,
				   node,
				   NULL);
	g_main_loop_run(g_main_loop_new(NULL, FALSE));
	return 0;
}
