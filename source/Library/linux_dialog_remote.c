/*

Directory Opus 5
AxRT (Linux) port: folders and commands that other programs send to the
running DOpus

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * dopus-dialog with a "remote" request listens on the socket beside the
 * instance lock (linux_remote_host.c) for the DOpus that started it
 * (Program/linux_remote.c), and with --send it is the client of that
 * socket (run-dopus, tests). While Linux Opus is the program for folders
 * of the user (linux_autostart_host.c), the helper also owns
 * org.freedesktop.FileManager1 on the session bus, through which programs
 * show folders and files ("Show in folder"): ShowFolders opens the folders,
 * ShowItems shows the items selected in their folders, and
 * ShowItemProperties does the same. The helper needs no display.
 */

#include <errno.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux_autostart_host.h"
#include "linux_dialog_remote.h"
#include "linux_dialog_tray.h"
#include "linux_filechooser_protocol.h"
#include "linux_remote_host.h"

#define MANAGER_NAME "org.freedesktop.FileManager1"
#define MANAGER_PATH "/org/freedesktop/FileManager1"

#define MANAGER_METHOD(name)                          \
	"<method name='" name                             \
	"'>"                                              \
	"<arg type='as' name='URIs' direction='in'/>"     \
	"<arg type='s' name='StartupId' direction='in'/>" \
	"</method>"

static const char manager_xml[] = "<node><interface name='" MANAGER_NAME "'>" MANAGER_METHOD("ShowFolders")
	MANAGER_METHOD("ShowItems") MANAGER_METHOD("ShowItemProperties") "</interface></node>";

static struct
{
	GMainLoop *loop;
	char path[128];	 // of the socket
	GDBusConnection *bus;
	guint owner;  // of the name FileManager1, while Linux Opus opens folders
	guint input;  // the input from DOpus, while it lasts
	struct DialogInputLine line;
} remote;

/* A line taken: "remote <word> <hex>" to DOpus */
static void forward(void *unused, int kind, const char *text)
{
	const char *word = remotehost_word(kind);
	size_t len = strlen(word), size = len + 2 * strlen(text) + 9, done = 0;
	char *line = g_malloc(size);

	(void)unused;
	memcpy(line, "remote ", 7);
	memcpy(line + 7, word, len);
	line[7 + len] = ' ';
	chooser_encode(line + 8 + len, text);
	line[size - 1] = '\n';
	while (done < size)
	{
		ssize_t wrote = write(1, line + done, size - done);

		if (wrote > 0)
			done += wrote;
		else if (wrote < 0 && errno != EINTR)
			break;
	}
	g_free(line);
}

static gboolean on_socket(gint fd, GIOCondition condition, gpointer unused)
{
	(void)condition, (void)unused;
	remotehost_serve(fd, 2000, forward, NULL);
	return G_SOURCE_CONTINUE;
}

/* The URIs of a call of FileManager1, each local file as kind */
static void manager_method(GDBusConnection *bus,
						   const char *sender,
						   const char *path,
						   const char *interface,
						   const char *method,
						   GVariant *parameters,
						   GDBusMethodInvocation *invocation,
						   gpointer unused)
{
	int kind = strcmp(method, "ShowFolders") ? REMOTE_SHOW : REMOTE_OPEN;
	GVariantIter *uris;
	const char *uri, *startup;

	(void)bus, (void)sender, (void)path, (void)interface, (void)unused;
	g_variant_get(parameters, "(as&s)", &uris, &startup);
	while (g_variant_iter_next(uris, "&s", &uri))
	{
		GFile *file = g_file_new_for_uri(uri);
		char *local = g_file_get_path(file);

		if (local && remotehost_valid(kind, local))
			forward(NULL, kind, local);
		g_free(local);
		g_object_unref(file);
	}
	g_variant_iter_free(uris);
	g_dbus_method_invocation_return_value(invocation, NULL);
}

/* Owns FileManager1 while Linux Opus is the program for folders */
static void check_owner(void)
{
	gboolean want = remote.bus && foldershost_state() == 1;

	if (want && !remote.owner)
		remote.owner =
			g_bus_own_name_on_connection(remote.bus,
										 MANAGER_NAME,
										 G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT | G_BUS_NAME_OWNER_FLAGS_REPLACE,
										 NULL,
										 NULL,
										 NULL,
										 NULL);
	else if (!want && remote.owner)
	{
		g_bus_unown_name(remote.owner);
		remote.owner = 0;
	}
}

static void on_list_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer unused)
{
	(void)monitor, (void)file, (void)other, (void)event, (void)unused;
	check_owner();
}

/* A line from DOpus: only "quit" (FALSE) */
static gboolean take_line(const char *text, void *unused)
{
	(void)unused;
	return strcmp(text, "quit") != 0;
}

/* The input from DOpus, up to "quit" or its end */
static gboolean on_input(gint fd, GIOCondition condition, gpointer unused)
{
	(void)condition, (void)unused;
	if (dialog_input_lines(fd, &remote.line, take_line, NULL))
		return G_SOURCE_CONTINUE;
	remote.input = 0;
	g_main_loop_quit(remote.loop);
	return G_SOURCE_REMOVE;
}

int dialog_remote_run(void)
{
	static const GDBusInterfaceVTable manager_vtable = {manager_method, NULL, NULL, {0}};
	GDBusNodeInfo *info = NULL;
	GFileMonitor *monitor = NULL;
	guint object = 0, socket;
	char *list;
	int fd;

	if (!remotehost_socket_path(NULL, remote.path, sizeof(remote.path)) || (fd = remotehost_listen(remote.path)) < 0)
		return 1;
	remote.loop = g_main_loop_new(NULL, FALSE);
	socket = g_unix_fd_add(fd, G_IO_IN, on_socket, NULL);
	remote.input = g_unix_fd_add(0, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, NULL);

	// Without a session bus only the socket
	if ((remote.bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL)) &&
		(info = g_dbus_node_info_new_for_xml(manager_xml, NULL)))
		object = g_dbus_connection_register_object(
			remote.bus, MANAGER_PATH, info->interfaces[0], &manager_vtable, NULL, NULL, NULL);
	if (object)
	{
		GFile *file;

		list = g_build_filename(g_get_user_config_dir(), "mimeapps.list", NULL);
		file = g_file_new_for_path(list);
		if ((monitor = g_file_monitor_file(file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL)))
			g_signal_connect(monitor, "changed", G_CALLBACK(on_list_changed), NULL);
		g_object_unref(file);
		g_free(list);
		check_owner();
	}
	else
		g_clear_object(&remote.bus);

	g_main_loop_run(remote.loop);

	g_source_remove(socket);
	if (remote.input)
		g_source_remove(remote.input);
	remotehost_unlisten(remote.path);
	close(fd);
	if (monitor)
		g_object_unref(monitor);
	if (remote.owner)
		g_bus_unown_name(remote.owner);
	if (object)
		g_dbus_connection_unregister_object(remote.bus, object);
	if (remote.bus)
	{
		g_dbus_connection_flush_sync(remote.bus, NULL, NULL);
		g_object_unref(remote.bus);
	}
	if (info)
		g_dbus_node_info_unref(info);
	g_main_loop_unref(remote.loop);
	return 0;
}

int dialog_remote_send(int argc, char **argv)
{
	int kinds[REMOTE_LINES_MAX], count = 0, bad = 0, taken = -1;
	char *texts[REMOTE_LINES_MAX], path[128];

	for (int i = 0; i < argc; i++)
	{
		const char *arg = argv[i];
		int kind = 0;

		if (i + 1 < argc && (!strcmp(arg, "--open") || !strcmp(arg, "--show") || !strcmp(arg, "--command")))
		{
			kind = remotehost_kind(arg + 2);
			arg = argv[++i];
		}
		if (count == REMOTE_LINES_MAX)
		{
			fprintf(stderr, "dopus-dialog: more than %d paths and commands\n", REMOTE_LINES_MAX);
			bad = 1;
			break;
		}
		if (kind == REMOTE_COMMAND)
			texts[count] = g_strdup(arg);
		else
		{
			GFile *file = g_file_new_for_commandline_arg(arg);

			texts[count] = g_file_get_path(file);
			if (texts[count] && !kind)
				kind = g_file_test(texts[count], G_FILE_TEST_IS_DIR) ? REMOTE_OPEN : REMOTE_SHOW;
			g_object_unref(file);
		}
		if (!texts[count] || !remotehost_valid(kind, texts[count]))
		{
			fprintf(stderr, "dopus-dialog: %s: no local path or command\n", arg);
			g_free(texts[count]);
			bad = 1;
			continue;
		}
		kinds[count++] = kind;
	}
	if (count)
	{
		if (remotehost_socket_path(NULL, path, sizeof(path)))
			taken = remotehost_send(path, kinds, (const char *const *)texts, count, 5000);
		if (taken < 0)
			fprintf(stderr, "dopus-dialog: Linux Opus does not listen\n");
		for (int i = 0; i < count; i++)
			g_free(texts[i]);
	}
	if (count && taken != count)
		return 1;
	return bad ? 2 : 0;
}
