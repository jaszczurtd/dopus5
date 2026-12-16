/*
 * update-fake.c: GitHub's list of releases and the bubbles of the desktop
 * for the check for a new version (source/Library/linux_dialog_update.c),
 * in the tests (gui-update.sh).
 *
 *   update-fake <log> <releases file>
 *
 * An HTTP server on 127.0.0.1 answers every GET with the releases file as
 * it is at that moment and an ETag of its content, or 304 when the request
 * has that ETag in If-None-Match; it logs "GET <target> agent=<User-Agent>
 * accept=<Accept> if-none-match=<value or ->" and "answer <status>".
 * org.freedesktop.Notifications on the session bus logs "Notify
 * app=<name> replaces=<id> summary=<text> body=<text> actions=<key|label|...>
 * image=<width>x<height>x<channels>|- expire=<ms> id=<id>" and "Close <id>",
 * after which it sends NotificationClosed. SIGUSR1 clicks the last bubble:
 * "Action <id> default", ActionInvoked and NotificationClosed. Each line of
 * the log starts with the seconds since the start. Prints "port <n>" once
 * it listens and "ready" once it owns the name, and runs until it is
 * killed.
 */
#include <gio/gio.h>
#include <glib-unix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTIFY_NAME "org.freedesktop.Notifications"
#define NOTIFY_PATH "/org/freedesktop/Notifications"

static FILE *log_file;
static const char *releases;
static gint64 started;
static GDBusConnection *bus;
static guint32 last_id, next_id = 1;

static void note(const char *format, ...) G_GNUC_PRINTF(1, 2);
static void note(const char *format, ...)
{
	va_list args;
	fprintf(log_file, "%.2f ", (double)(g_get_monotonic_time() - started) / G_USEC_PER_SEC);
	va_start(args, format);
	vfprintf(log_file, format, args);
	va_end(args);
	fputc('\n', log_file);
	fflush(log_file);
}

/******************************** HTTP ********************************/

static gboolean incoming(GSocketService *service, GSocketConnection *connection, GObject *source, gpointer unused)
{
	GDataInputStream *in = g_data_input_stream_new(g_io_stream_get_input_stream(G_IO_STREAM(connection)));
	GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(connection));
	char *line, *target = NULL, *agent = NULL, *accept = NULL, *match = NULL, *body = NULL, *etag, *head;
	gsize length = 0;
	gboolean same;

	(void)service, (void)source, (void)unused;
	g_data_input_stream_set_newline_type(in, G_DATA_STREAM_NEWLINE_TYPE_CR_LF);
	while ((line = g_data_input_stream_read_line(in, NULL, NULL, NULL)) && *line)
	{
		char *value = strchr(line, ':');
		if (!target)
		{
			char **words = g_strsplit(line, " ", 3);
			target = g_strdup(words[0] && words[1] ? words[1] : "?");
			g_strfreev(words);
		}
		else if (value)
		{
			*value++ = 0;
			value = g_strstrip(value);
			if (!g_ascii_strcasecmp(line, "User-Agent"))
				agent = g_strdup(value);
			else if (!g_ascii_strcasecmp(line, "Accept"))
				accept = g_strdup(value);
			else if (!g_ascii_strcasecmp(line, "If-None-Match"))
				match = g_strdup(value);
		}
		g_free(line);
	}
	g_free(line);
	note("GET %s agent=%s accept=%s if-none-match=%s",
		 target ? target : "?",
		 agent ? agent : "-",
		 accept ? accept : "-",
		 match ? match : "-");
	if (!g_file_get_contents(releases, &body, &length, NULL))
		body = g_strdup("[]"), length = 2;
	{
		char *sum = g_compute_checksum_for_data(G_CHECKSUM_SHA1, (const guchar *)body, length);
		etag = g_strdup_printf("\"%.16s\"", sum);
		g_free(sum);
	}
	same = match && !strcmp(match, etag);
	if (same)
		head = g_strdup_printf(
			"HTTP/1.1 304 Not Modified\r\nETag: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", etag);
	else
		head = g_strdup_printf(
			"HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nETag: %s\r\n"
			"Content-Length: %" G_GSIZE_FORMAT "\r\nConnection: close\r\n\r\n",
			etag,
			length);
	g_output_stream_write_all(out, head, strlen(head), NULL, NULL, NULL);
	if (!same)
		g_output_stream_write_all(out, body, length, NULL, NULL, NULL);
	note("answer %d", same ? 304 : 200);
	g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
	g_object_unref(in);
	g_free(head);
	g_free(etag);
	g_free(body);
	g_free(target);
	g_free(agent);
	g_free(accept);
	g_free(match);
	return TRUE;
}

/******************************** Bubbles ********************************/

static const char introspection[] =
	"<node><interface name='org.freedesktop.Notifications'>"
	"<method name='GetCapabilities'><arg type='as' direction='out'/></method>"
	"<method name='Notify'><arg type='s' direction='in'/><arg type='u' direction='in'/>"
	"<arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/>"
	"<arg type='as' direction='in'/><arg type='a{sv}' direction='in'/><arg type='i' direction='in'/>"
	"<arg type='u' direction='out'/></method>"
	"<method name='CloseNotification'><arg type='u' direction='in'/></method>"
	"<method name='GetServerInformation'><arg type='s' direction='out'/><arg type='s' direction='out'/>"
	"<arg type='s' direction='out'/><arg type='s' direction='out'/></method>"
	"<signal name='NotificationClosed'><arg type='u'/><arg type='u'/></signal>"
	"<signal name='ActionInvoked'><arg type='u'/><arg type='s'/></signal>"
	"</interface></node>";

static void closed(guint32 id, guint32 reason)
{
	g_dbus_connection_emit_signal(
		bus, NULL, NOTIFY_PATH, NOTIFY_NAME, "NotificationClosed", g_variant_new("(uu)", id, reason), NULL);
}

static void notify(GVariant *parameters, GDBusMethodInvocation *invocation)
{
	const char *app, *icon, *summary, *body;
	GVariantIter *actions;
	GVariant *hints, *image;
	guint32 replaces;
	gint32 expire;
	GString *list = g_string_new(NULL);
	char *text, shape[64] = "-";
	gint32 width, height, stride, bits, channels;
	gboolean alpha;
	GVariant *pixels;

	g_variant_get(
		parameters, "(&su&s&s&sas@a{sv}i)", &app, &replaces, &icon, &summary, &body, &actions, &hints, &expire);
	while (g_variant_iter_next(actions, "&s", &text))
		g_string_append_printf(list, "%s%s", list->len ? "|" : "", text);
	if ((image = g_variant_lookup_value(hints, "image-data", G_VARIANT_TYPE("(iiibiiay)"))))
	{
		g_variant_get(image, "(iiibii@ay)", &width, &height, &stride, &alpha, &bits, &channels, &pixels);
		if (g_variant_get_size(pixels) >= (gsize)stride * (gsize)(height - 1) + (gsize)width * (gsize)channels)
			snprintf(shape, sizeof(shape), "%dx%dx%d", width, height, channels);
		else
			snprintf(shape, sizeof(shape), "short");
		g_variant_unref(pixels);
		g_variant_unref(image);
	}
	last_id = replaces ? replaces : next_id++;
	note("Notify app=%s replaces=%u icon=%s summary=%s body=%s actions=%s image=%s expire=%d id=%u",
		 app,
		 replaces,
		 icon,
		 summary,
		 body,
		 list->str,
		 shape,
		 expire,
		 last_id);
	g_dbus_method_invocation_return_value(invocation, g_variant_new("(u)", last_id));
	g_string_free(list, TRUE);
	g_variant_iter_free(actions);
	g_variant_unref(hints);
}

static void method(GDBusConnection *connection,
				   const char *sender,
				   const char *path,
				   const char *interface,
				   const char *name,
				   GVariant *parameters,
				   GDBusMethodInvocation *invocation,
				   gpointer unused)
{
	(void)connection, (void)sender, (void)path, (void)interface, (void)unused;
	if (!strcmp(name, "Notify"))
		notify(parameters, invocation);
	else if (!strcmp(name, "CloseNotification"))
	{
		guint32 id;
		g_variant_get(parameters, "(u)", &id);
		note("Close %u", id);
		g_dbus_method_invocation_return_value(invocation, NULL);
		closed(id, 3);
	}
	else if (!strcmp(name, "GetCapabilities"))
	{
		const char *caps[] = {"actions", "body", NULL};
		g_dbus_method_invocation_return_value(invocation, g_variant_new("(^as)", caps));
	}
	else
		g_dbus_method_invocation_return_value(invocation, g_variant_new("(ssss)", "update-fake", "dopus", "1", "1.2"));
}

static gboolean click(gpointer unused)
{
	(void)unused;
	note("Action %u default", last_id);
	g_dbus_connection_emit_signal(
		bus, NULL, NOTIFY_PATH, NOTIFY_NAME, "ActionInvoked", g_variant_new("(us)", last_id, "default"), NULL);
	closed(last_id, 2);
	return G_SOURCE_CONTINUE;
}

static void bus_acquired(GDBusConnection *connection, const char *name, gpointer node)
{
	static const GDBusInterfaceVTable vtable = {method, NULL, NULL, {0}};
	(void)name;
	bus = connection;
	g_dbus_connection_register_object(
		connection, NOTIFY_PATH, ((GDBusNodeInfo *)node)->interfaces[0], &vtable, NULL, NULL, NULL);
}

static void name_acquired(GDBusConnection *connection, const char *name, gpointer unused)
{
	(void)connection, (void)name, (void)unused;
	printf("ready\n");
	fflush(stdout);
}

static void name_lost(GDBusConnection *connection, const char *name, gpointer unused)
{
	(void)connection, (void)unused;
	fprintf(stderr, "update-fake: cannot own %s\n", name);
	exit(1);
}

int main(int argc, char **argv)
{
	GSocketService *service;
	GSocketAddress *any, *bound = NULL;
	GError *error = NULL;

	if (argc != 3 || !(log_file = fopen(argv[1], "a")))
	{
		fprintf(stderr, "usage: update-fake <log> <releases file>\n");
		return 2;
	}
	releases = argv[2];
	started = g_get_monotonic_time();
	service = g_socket_service_new();
	any = g_inet_socket_address_new_from_string("127.0.0.1", 0);
	if (!g_socket_listener_add_address(
			G_SOCKET_LISTENER(service), any, G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP, NULL, &bound, &error))
	{
		fprintf(stderr, "update-fake: %s\n", error->message);
		return 1;
	}
	g_signal_connect(service, "incoming", G_CALLBACK(incoming), NULL);
	g_socket_service_start(service);
	printf("port %u\n", g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(bound)));
	fflush(stdout);
	g_unix_signal_add(SIGUSR1, click, NULL);
	g_bus_own_name(G_BUS_TYPE_SESSION,
				   NOTIFY_NAME,
				   G_BUS_NAME_OWNER_FLAGS_NONE,
				   bus_acquired,
				   name_acquired,
				   name_lost,
				   g_dbus_node_info_new_for_xml(introspection, NULL),
				   NULL);
	g_main_loop_run(g_main_loop_new(NULL, FALSE));
	return 0;
}
