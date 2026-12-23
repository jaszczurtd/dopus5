/*

Directory Opus 5
AxRT (Linux) port: the check for a new version of Linux Opus

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * In the helper of the tray icon (linux_dialog_tray.c), in its GLib loop:
 * GitHub's list of the releases of the repository (libsoup, json-glib) a
 * minute after the start, then once a day, an hour after a request without
 * an answer, with the ETag of the last list (If-None-Match), so an
 * unchanged list comes as 304. linux_update_host.c picks the newest release
 * of Linux Opus and keeps the state in DOpus5:System/update-check. A
 * release newer than the running DOpus gets one bubble of the desktop
 * (org.freedesktop.Notifications), which closes after 30 s; a click on it
 * or on its button opens the page of the release with xdg-open. DOpus sends
 * "update-check 0|1" when the option of Environment changes.
 *
 * DOPUS_UPDATE_URL replaces the address of the list: empty turns the check
 * off (the tests), http:// only for 127.0.0.1 (the server of the tests).
 * DOPUS_UPDATE_DELAY replaces the minute after the start (seconds).
 */

#include <json-glib/json-glib.h>
#include <libsoup/soup.h>
#include <stdlib.h>
#include <string.h>
#include "linux_dialog_update.h"
#include "linux_host_env.h"
#include "linux_update_host.h"

#define RELEASES_URL "https://api.github.com/repos/jaszczurtd/dopus5/releases?per_page=30"
#define BUBBLE_SECONDS 30
#define ANSWER_LIMIT (4 * 1024 * 1024)
#define STATE_LIMIT 65536
#define NOTIFY_NAME "org.freedesktop.Notifications"
#define NOTIFY_PATH "/org/freedesktop/Notifications"

static struct
{
	GDBusConnection *bus; /* NULL while the check cannot run */
	char *running, *state, *url;
	GVariant *image; /* the image-data of the bubble, or NULL */
	long start_delay;
	gboolean on;
	guint timer;		   /* the next check */
	GCancellable *request; /* the request that runs */
	SoupSession *session;
	GCancellable *notify; /* the Notify call that runs */
	guint32 bubble;		  /* the bubble shown, 0 for none */
	guint bubble_timer;
	struct UpdateRelease shown; /* the release of the bubble */
	guint action_watch, closed_watch;
} update;

static long long now(void)
{
	return g_get_real_time() / G_USEC_PER_SEC;
}

static char *update_url(void)
{
	const char *url = g_getenv("DOPUS_UPDATE_URL");

	if (!url)
		return g_strdup(RELEASES_URL);
	if (g_str_has_prefix(url, "https://") || g_str_has_prefix(url, "http://127.0.0.1:") ||
		g_str_has_prefix(url, "http://127.0.0.1/"))
		return g_strdup(url);
	return NULL;
}

static long update_start_delay(void)
{
	const char *text = g_getenv("DOPUS_UPDATE_DELAY");
	char *end;
	long seconds;

	if (!text || !*text)
		return UPDATE_START_DELAY;
	seconds = strtol(text, &end, 10);
	return *end || seconds < 0 || seconds > UPDATE_INTERVAL ? UPDATE_START_DELAY : seconds;
}

static void state_read(struct UpdateState *state)
{
	char *text = NULL;
	gsize length = 0;

	if (!g_file_get_contents(update.state, &text, &length, NULL) || length > STATE_LIMIT)
		length = 0;
	updatehost_state_parse(text, length, state);
	g_free(text);
}

static void state_write(const struct UpdateState *state)
{
	char text[2048];
	int length = updatehost_state_format(state, text, sizeof(text));
	GError *error = NULL;

	if (length >= 0 && !g_file_set_contents(update.state, text, length, &error))
	{
		g_printerr("dopus-dialog: %s\n", error->message);
		g_error_free(error);
	}
}

/******************************** The bubble ********************************/

static void open_page(const char *page)
{
	char *argv[] = {"xdg-open", (char *)page, NULL};
	char **run = NULL, **env = NULL;
	GError *error = NULL;

	if (!updatehost_page_ok(page))
		return;
	// The browser runs as the session would run it (linux_host_env.h), with
	// input and output of its own: not those of the helper, which belong to DOpus
	if (!(run = hostenv_user_argv(argv)) || !(env = hostenv_user_env(NULL)))
		g_printerr("dopus-dialog: xdg-open: out of memory\n");
	else if (!g_spawn_async(NULL,
							run,
							env,
							G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
							NULL,
							NULL,
							NULL,
							&error))
	{
		g_printerr("dopus-dialog: xdg-open: %s\n", error->message);
		g_error_free(error);
	}
	if (run != argv)
		free(run);
	hostenv_free(env);
}

static void close_bubble(void)
{
	if (update.bubble_timer)
		g_source_remove(update.bubble_timer);
	update.bubble_timer = 0;
	if (update.bubble)
		g_dbus_connection_call(update.bus,
							   NOTIFY_NAME,
							   NOTIFY_PATH,
							   NOTIFY_NAME,
							   "CloseNotification",
							   g_variant_new("(u)", update.bubble),
							   NULL,
							   G_DBUS_CALL_FLAGS_NO_AUTO_START,
							   -1,
							   NULL,
							   NULL,
							   NULL);
	update.bubble = 0;
}

static gboolean bubble_over(gpointer unused)
{
	(void)unused;
	update.bubble_timer = 0;
	close_bubble();
	return G_SOURCE_REMOVE;
}

static void bubble_signal(GDBusConnection *bus,
						  const char *sender,
						  const char *path,
						  const char *interface,
						  const char *signal,
						  GVariant *parameters,
						  gpointer unused)
{
	const char *action;
	guint32 id, reason;

	(void)bus, (void)sender, (void)path, (void)interface, (void)unused;
	if (!strcmp(signal, "ActionInvoked") && g_variant_is_of_type(parameters, G_VARIANT_TYPE("(us)")))
	{
		g_variant_get(parameters, "(u&s)", &id, &action);
		if (id && id == update.bubble && (!strcmp(action, "default") || !strcmp(action, "open")))
			open_page(update.shown.page);
	}
	else if (!strcmp(signal, "NotificationClosed") && g_variant_is_of_type(parameters, G_VARIANT_TYPE("(uu)")))
	{
		g_variant_get(parameters, "(uu)", &id, &reason);
		if (id && id == update.bubble)
		{
			update.bubble = 0;
			close_bubble();
		}
	}
}

/* The answer to Notify: the bubble is there, the state notes its version */
static void bubble_shown(GObject *source, GAsyncResult *result, gpointer cancellable)
{
	GError *error = NULL;
	GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
	struct UpdateState state;

	if (cancellable != update.notify)
	{
		// Stopped meanwhile
		g_object_unref(cancellable);
		if (reply)
			g_variant_unref(reply);
		g_clear_error(&error);
		return;
	}
	g_clear_object(&update.notify);
	g_object_unref(cancellable);
	if (!reply)
	{
		// No service of bubbles: the next check tries again
		g_printerr("dopus-dialog: no bubble: %s\n", error->message);
		g_error_free(error);
		return;
	}
	g_variant_get(reply, "(u)", &update.bubble);
	g_variant_unref(reply);
	state_read(&state);
	strcpy(state.notified, update.shown.version);
	state_write(&state);
	update.bubble_timer = g_timeout_add_seconds(BUBBLE_SECONDS, bubble_over, NULL);
}

static void show_bubble(const struct UpdateRelease *release)
{
	GVariantBuilder actions, hints;
	char *summary, *body, *running;

	if (update.notify)
		return;
	close_bubble();
	update.shown = *release;
	g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
	g_variant_builder_add(&actions, "s", "default");
	g_variant_builder_add(&actions, "s", "Open release page");
	g_variant_builder_add(&actions, "s", "open");
	g_variant_builder_add(&actions, "s", "Open release page");
	g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
	if (update.image)
		g_variant_builder_add(&hints, "{sv}", "image-data", update.image);
	summary = g_strdup_printf("Linux Opus %s is available", release->version);
	running = g_markup_escape_text(update.running, -1);
	body = g_strdup_printf("You have %s.", running);
	update.notify = g_cancellable_new();
	g_dbus_connection_call(
		update.bus,
		NOTIFY_NAME,
		NOTIFY_PATH,
		NOTIFY_NAME,
		"Notify",
		g_variant_new("(susssasa{sv}i)", "Linux Opus", 0, "", summary, body, &actions, &hints, BUBBLE_SECONDS * 1000),
		G_VARIANT_TYPE("(u)"),
		G_DBUS_CALL_FLAGS_NONE,
		10000,
		update.notify,
		bubble_shown,
		g_object_ref(update.notify));
	g_free(body);
	g_free(running);
	g_free(summary);
}

/******************************** The check ********************************/

static gboolean check_now(gpointer unused);

static void schedule(long seconds)
{
	if (update.timer)
		g_source_remove(update.timer);
	update.timer = g_timeout_add_seconds((guint)seconds, check_now, NULL);
}

/* The newest release of Linux Opus in GitHub's list; FALSE when the answer
   is no list */
static gboolean pick_release(GBytes *body, struct UpdateRelease *best)
{
	gsize size = 0;
	const char *data = body ? g_bytes_get_data(body, &size) : NULL;
	JsonParser *parser;
	JsonNode *root;
	gboolean list = FALSE;

	if (!data || size > ANSWER_LIMIT)
		return FALSE;
	parser = json_parser_new_immutable();
	if (json_parser_load_from_data(parser, data, (gssize)size, NULL) && (root = json_parser_get_root(parser)) &&
		JSON_NODE_HOLDS_ARRAY(root))
	{
		JsonArray *releases = json_node_get_array(root);
		for (guint i = 0; i < json_array_get_length(releases); ++i)
		{
			JsonNode *node = json_array_get_element(releases, i);
			JsonObject *release;
			if (!JSON_NODE_HOLDS_OBJECT(node))
				continue;
			release = json_node_get_object(node);
			updatehost_consider(best,
								json_object_get_string_member_with_default(release, "tag_name", NULL),
								json_object_get_boolean_member_with_default(release, "draft", TRUE),
								json_object_get_boolean_member_with_default(release, "prerelease", TRUE),
								json_object_get_string_member_with_default(release, "html_url", NULL));
		}
		list = TRUE;
	}
	g_object_unref(parser);
	return list;
}

struct Request
{
	SoupMessage *message;
	GCancellable *cancel;
};

static void answered(GObject *source, GAsyncResult *result, gpointer data)
{
	struct Request *request = data;
	GError *error = NULL;
	GBytes *body = soup_session_send_and_read_finish(SOUP_SESSION(source), result, &error);
	const unsigned int status = body ? soup_message_get_status(request->message) : 0;
	SoupMessageHeaders *headers = soup_message_get_response_headers(request->message);
	struct UpdateState state;

	if (request->cancel == update.request)
	{
		g_clear_object(&update.request);
		state_read(&state);
		if (status == 200)
		{
			struct UpdateRelease best = {"", ""};
			const char *etag = soup_message_headers_get_one(headers, "ETag");
			const gboolean list = pick_release(body, &best);
			state.latest = best;
			g_strlcpy(state.etag, list && updatehost_etag_ok(etag) ? etag : "", sizeof(state.etag));
		}
		else if (status != 304 && error)
			g_printerr("dopus-dialog: the check for a new version: %s\n", error->message);
		state.checked = now();
		state_write(&state);
		if (updatehost_newer(state.latest.version, update.running) && strcmp(state.notified, state.latest.version))
			show_bubble(&state.latest);
		schedule(updatehost_next_delay(status,
									   soup_message_headers_get_one(headers, "Retry-After"),
									   soup_message_headers_get_one(headers, "X-RateLimit-Reset"),
									   now()));
	}
	if (body)
		g_bytes_unref(body);
	g_clear_error(&error);
	g_object_unref(request->message);
	g_object_unref(request->cancel);
	g_free(request);
}

static gboolean check_now(gpointer unused)
{
	struct UpdateState state;
	struct Request *request;
	SoupMessage *message;
	SoupMessageHeaders *headers;

	(void)unused;
	update.timer = 0;
	if (!(message = soup_message_new("GET", update.url)))
	{
		schedule(UPDATE_INTERVAL);
		return G_SOURCE_REMOVE;
	}
	if (!update.session)
	{
		char *agent = g_strdup_printf("Linux-Opus/%s", update.running);
		update.session = soup_session_new_with_options("user-agent", agent, "timeout", 60, NULL);
		g_free(agent);
	}
	headers = soup_message_get_request_headers(message);
	soup_message_headers_replace(headers, "Accept", "application/vnd.github+json");
	state_read(&state);
	if (state.etag[0])
		soup_message_headers_replace(headers, "If-None-Match", state.etag);
	request = g_new(struct Request, 1);
	request->message = message;
	request->cancel = g_cancellable_new();
	update.request = g_object_ref(request->cancel);
	soup_session_send_and_read_async(update.session, message, G_PRIORITY_DEFAULT, request->cancel, answered, request);
	return G_SOURCE_REMOVE;
}

/******************************** Start and stop ********************************/

static GVariant *image_data(GdkPixbuf *icon)
{
	GVariant *pixels;

	if (!icon || gdk_pixbuf_get_bits_per_sample(icon) != 8 || gdk_pixbuf_get_colorspace(icon) != GDK_COLORSPACE_RGB)
		return NULL;
	pixels = g_variant_new_fixed_array(
		G_VARIANT_TYPE_BYTE, gdk_pixbuf_read_pixels(icon), gdk_pixbuf_get_byte_length(icon), sizeof(guchar));
	return g_variant_ref_sink(g_variant_new("(iiibii@ay)",
											gdk_pixbuf_get_width(icon),
											gdk_pixbuf_get_height(icon),
											gdk_pixbuf_get_rowstride(icon),
											gdk_pixbuf_get_has_alpha(icon),
											8,
											gdk_pixbuf_get_n_channels(icon),
											pixels));
}

void dialog_update_start(GDBusConnection *bus, const char *running, const char *state, gboolean on, GdkPixbuf *icon)
{
	if (update.bus || !bus || !running || !*running || !state || !*state || !(update.url = update_url()))
		return;
	update.bus = g_object_ref(bus);
	update.running = g_strdup(running);
	update.state = g_strdup(state);
	update.start_delay = update_start_delay();
	update.image = image_data(icon);
	update.action_watch = g_dbus_connection_signal_subscribe(bus,
															 NOTIFY_NAME,
															 NOTIFY_NAME,
															 "ActionInvoked",
															 NOTIFY_PATH,
															 NULL,
															 G_DBUS_SIGNAL_FLAGS_NONE,
															 bubble_signal,
															 NULL,
															 NULL);
	update.closed_watch = g_dbus_connection_signal_subscribe(bus,
															 NOTIFY_NAME,
															 NOTIFY_NAME,
															 "NotificationClosed",
															 NOTIFY_PATH,
															 NULL,
															 G_DBUS_SIGNAL_FLAGS_NONE,
															 bubble_signal,
															 NULL,
															 NULL);
	dialog_update_switch(on);
}

void dialog_update_switch(gboolean on)
{
	struct UpdateState state;

	if (!update.bus || !on == !update.on)
		return;
	update.on = on;
	if (on)
	{
		state_read(&state);
		schedule(updatehost_first_delay(now(), state.checked, update.start_delay));
		return;
	}
	if (update.timer)
		g_source_remove(update.timer);
	update.timer = 0;
	if (update.request)
	{
		g_cancellable_cancel(update.request);
		g_clear_object(&update.request);
	}
}

void dialog_update_stop(void)
{
	if (!update.bus)
		return;
	dialog_update_switch(FALSE);
	if (update.notify)
	{
		g_cancellable_cancel(update.notify);
		g_clear_object(&update.notify);
	}
	close_bubble();
	g_dbus_connection_signal_unsubscribe(update.bus, update.action_watch);
	g_dbus_connection_signal_unsubscribe(update.bus, update.closed_watch);
	g_clear_object(&update.session);
	if (update.image)
		g_variant_unref(update.image);
	g_free(update.running);
	g_free(update.state);
	g_free(update.url);
	g_clear_object(&update.bus);
	memset(&update, 0, sizeof(update));
}
