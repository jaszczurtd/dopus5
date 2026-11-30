/*

Directory Opus 5
AxRT (Linux) port: dopus-dialog, the dialog helper of linux_dialog.c

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A Linux program with GTK 3 that shows one simple requester of DOpus as a
 * dialog of the desktop. The request comes as lines on standard input and
 * the answer goes to standard output (protocol: linux_dialog_host.c).
 *
 * The dialog is transient for the X window of the parent Intuition window:
 * AxRT puts _AXRT_WINDOW (process id, address of the Intuition window) on
 * each of its X windows, and the dialog opens centred over that window.
 * With "modal 1" (the caller blocked the parent) the window manager is told
 * that the dialog is modal.
 *
 * With --icon it draws an icon of the theme instead (render_icon()).
 *
 * Keys as in the requester of Intuition (Library/simplerequest.c): each
 * button has the first letter of its label that no button before it has
 * (shown underlined), y answers 1, n and Escape 0, Return the okay button.
 * A message with columns lined up by spaces (as the replace requester's)
 * shows in a fixed-width font.
 */

#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux_dialog_host.h"
#include "linux_filechooser_protocol.h"

#define MAX_BUTTONS 16
#define MAX_LINE (CHOOSER_PATH_HEX + 16)

static struct
{
	long pid;
	unsigned long parent;
	int modal;
	char charset[32];
	char *title;
	GString *text;
	char *labels[MAX_BUTTONS];
	int count;
	int okay;
	int chooser, multiple, reject_icons, editable, filter;
	unsigned int path_capacity;
	char *accept_label, *cancel_label;
	char pattern[CHOOSER_PATTERN_BYTES];
	char folder[CHOOSER_PATH_BYTES], initial[CHOOSER_PATH_BYTES];
} req;

static gunichar keys[MAX_BUTTONS];
static GtkWidget *dialog;
static gboolean answered;
static GtkWidget *pattern_entry;
static char *applied_pattern_text;
static gboolean legacy_pattern;
static GtkFileFilter *chooser_filter;
static GHashTable *filter_results;
static GQueue pending_matches = G_QUEUE_INIT;
static guint filter_work;
static gboolean filter_disconnected;

/************************************ Request ************************************/

/* A line of standard input (without the line end), byte by byte so that
   nothing after the request stays in a buffer; 0 at the end */
static char *read_line(void)
{
	static char line[MAX_LINE];
	size_t n = 0;
	char c;

	for (;;)
	{
		ssize_t r = read(0, &c, 1);

		if (r <= 0)
			return n ? (line[n] = 0, line) : 0;
		if (c == '\n')
			break;
		if (n + 1 < sizeof(line))
			line[n++] = c;
	}
	line[n] = 0;
	return line;
}

/* Reads the request up to "show"; FALSE when it ended before */
static gboolean read_request(void)
{
	char *line;

	strcpy(req.charset, "ISO-8859-1");
	req.okay = -1;
	req.path_capacity = 256;
	req.text = g_string_new(0);
	while ((line = read_line()))
	{
		char *value = strchr(line, ' ');

		if (value)
			*value++ = 0;
		else
			value = line + strlen(line);
		if (!strcmp(line, "show"))
			return req.chooser || req.count > 0;
		if (!strcmp(line, "pid"))
			req.pid = strtol(value, 0, 10);
		else if (!strcmp(line, "parent"))
			req.parent = strtoul(value, 0, 16);
		else if (!strcmp(line, "modal"))
			req.modal = atoi(value);
		else if (!strcmp(line, "charset"))
			g_strlcpy(req.charset, value, sizeof(req.charset));
		else if (!strcmp(line, "title"))
			req.title = g_strdup(value);
		else if (!strcmp(line, "text"))
		{
			if (req.text->len)
				g_string_append_c(req.text, '\n');
			g_string_append(req.text, value);
		}
		else if (!strcmp(line, "button") && req.count < MAX_BUTTONS)
			req.labels[req.count++] = g_strdup(value);
		else if (!strcmp(line, "okay"))
			req.okay = atoi(value);
		else if (!strcmp(line, "chooser"))
			req.chooser = atoi(value);
		else if (!strcmp(line, "multiple"))
			req.multiple = atoi(value);
		else if (!strcmp(line, "reject-icons"))
			req.reject_icons = atoi(value);
		else if (!strcmp(line, "path-capacity"))
			req.path_capacity = strtoul(value, NULL, 10);
		else if (!strcmp(line, "editable"))
			req.editable = atoi(value);
		else if (!strcmp(line, "filter"))
			req.filter = atoi(value);
		else if (!strcmp(line, "accept"))
			req.accept_label = g_strdup(value);
		else if (!strcmp(line, "cancel"))
			req.cancel_label = g_strdup(value);
		else if (!strcmp(line, "pattern") && !chooser_decode(req.pattern, value, sizeof(req.pattern)))
			return FALSE;
		else if (!strcmp(line, "folder") && !chooser_decode(req.folder, value, sizeof(req.folder)))
			return FALSE;
		else if (!strcmp(line, "initial") && !chooser_decode(req.initial, value, sizeof(req.initial)))
			return FALSE;
	}
	return FALSE;
}

/* UTF-8 as it is, else from the code page of DOpus's fonts */
static char *to_utf8(const char *s)
{
	char *u;

	if (!s)
		return g_strdup("");
	if (g_utf8_validate(s, -1, 0))
		return g_strdup(s);
	u = g_convert_with_fallback(s, -1, "UTF-8", req.charset, "?", 0, 0, 0);
	return u ? u : g_strdup("?");
}

/* The key of each button, as Library/simplerequest.c chooses it: the first
   byte of the label (letters in lower case) that no button before it has */
static void choose_keys(void)
{
	unsigned char kbyte[MAX_BUTTONS];
	int pos, prior;

	for (pos = 0; pos < req.count; pos++)
	{
		const unsigned char *p;

		kbyte[pos] = 0;
		keys[pos] = 0;
		for (p = (const unsigned char *)req.labels[pos]; *p; p++)
		{
			unsigned char c = *p;

			if (c >= 'A' && c <= 'Z')
				c += 'a' - 'A';
			for (prior = 0; prior < pos; prior++)
				if (kbyte[prior] == c)
					break;
			if (pos == 0 || prior == pos)
			{
				kbyte[pos] = c;
				break;
			}
		}

		// A byte beyond ASCII: its character in the code page
		if (kbyte[pos] < 0x80)
			keys[pos] = kbyte[pos];
		else
		{
			char one[2] = {(char)kbyte[pos], 0};
			char *u = g_convert(one, 1, "UTF-8", req.charset, 0, 0, 0);

			keys[pos] = u ? g_unichar_tolower(g_utf8_get_char(u)) : 0;
			g_free(u);
		}
	}
}

/* A GTK label with the key underlined; underscores of the label doubled */
static char *mnemonic_label(int pos)
{
	char *label = to_utf8(req.labels[pos]);
	GString *out = g_string_new(0);
	gboolean marked = FALSE;
	const char *p;

	for (p = label; *p; p = g_utf8_next_char(p))
	{
		gunichar c = g_utf8_get_char(p);

		if (!marked && keys[pos] && g_unichar_tolower(c) == keys[pos])
		{
			g_string_append_c(out, '_');
			marked = TRUE;
		}
		if (c == '_')
			g_string_append_c(out, '_');
		g_string_append_unichar(out, c);
	}
	g_free(label);
	return g_string_free(out, FALSE);
}

/* Columns lined up by spaces: two spaces after other text on a line */
static gboolean lined_up(const char *text)
{
	const char *line = text;

	while (*line)
	{
		const char *end = strchr(line, '\n'), *p;
		size_t len = end ? (size_t)(end - line) : strlen(line);
		gboolean seen = FALSE;

		for (p = line; p + 1 < line + len; p++)
		{
			if (*p != ' ')
				seen = TRUE;
			else if (seen && p[1] == ' ')
				return TRUE;
		}
		if (!end)
			break;
		line = end + 1;
	}
	return FALSE;
}

/************************************ Answer ************************************/

static void answer(const char *kind, int value)
{
	if (answered)
		return;
	answered = TRUE;
	printf("%s %d\n", kind, value);
	fflush(stdout);
	gtk_main_quit();
}

static void on_response(GtkDialog *d, gint response, gpointer data)
{
	(void)d;
	(void)data;
	if (response >= 0 && response < req.count)
		answer("button", response);
	else
		answer("code", 0);	// Escape, the close button of the window manager
}

static gboolean on_key(GtkWidget *w, GdkEventKey *e, gpointer data)
{
	gunichar c;
	int pos;

	(void)w;
	(void)data;
	if (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK | GDK_META_MASK))
		return FALSE;
	if (e->keyval == GDK_KEY_Escape)
	{
		answer("code", 0);
		return TRUE;
	}
	if (e->keyval == GDK_KEY_Return || e->keyval == GDK_KEY_KP_Enter)
	{
		if (req.okay < 0 || req.okay >= req.count)
			return FALSE;
		answer("button", req.okay);
		return TRUE;
	}
	if (!(c = g_unichar_tolower(gdk_keyval_to_unicode(e->keyval))))
		return FALSE;
	for (pos = 0; pos < req.count; pos++)
		if (keys[pos] == c)
		{
			answer("button", pos);
			return TRUE;
		}
	if (c == 'y' || c == 'n')
	{
		answer("code", c == 'y');
		return TRUE;
	}
	return FALSE;
}

static gboolean on_map(GtkWidget *w, GdkEvent *e, gpointer data)
{
	(void)w;
	(void)e;
	(void)data;
	printf("shown\n");
	fflush(stdout);
	return FALSE;
}

/* Later lines from DOpus: activate, quit (also the end of the input) */
static gboolean on_input(GIOChannel *ch, GIOCondition cond, gpointer data)
{
	char *line = 0;
	gsize len;

	(void)data;
	if (cond & G_IO_IN && g_io_channel_read_line(ch, &line, &len, 0, 0) == G_IO_STATUS_NORMAL && line)
	{
		g_strchomp(line);
		if (!strcmp(line, "activate"))
			gtk_window_present(GTK_WINDOW(dialog));
		else if (!strcmp(line, "quit"))
		{
			g_free(line);
			answered = TRUE;
			gtk_main_quit();
			return FALSE;
		}
		g_free(line);
		return TRUE;
	}
	g_free(line);
	answered = TRUE;
	gtk_main_quit();
	return FALSE;
}

/************************************ Parent ************************************/

/* The X window with _AXRT_WINDOW for this process and Intuition window,
   below w (the window manager puts the window into a frame) */
static Window find_parent(Display *dpy, Window w, Atom prop, int depth)
{
	Window root, up, *children = 0, found = 0;
	unsigned int n, i;
	Atom type;
	int format;
	unsigned long count, after;
	unsigned char *data = 0;

	if (XGetWindowProperty(dpy, w, prop, 0, 3, False, XA_CARDINAL, &type, &format, &count, &after, &data) == Success &&
		data)
	{
		if (type == XA_CARDINAL && format == 32 && count == 3)
		{
			unsigned long *v = (unsigned long *)data;
			unsigned long address = (v[1] & 0xffffffffUL) | ((v[2] & 0xffffffffUL) << 32);

			if ((long)v[0] == req.pid && address == req.parent)
				found = w;
		}
		XFree(data);
	}
	if (found || depth >= 4 || !XQueryTree(dpy, w, &root, &up, &children, &n))
		return found;
	for (i = 0; i < n && !found; i++)
		found = find_parent(dpy, children[i], prop, depth + 1);
	if (children)
		XFree(children);
	return found;
}

static void wrap_message(GtkWidget *label, GdkMonitor *monitor)
{
	PangoContext *context = gtk_widget_get_pango_context(label);
	PangoFontMetrics *metrics = pango_context_get_metrics(context, NULL, NULL);
	int char_width = MAX(pango_font_metrics_get_approximate_char_width(metrics),
						 pango_font_metrics_get_approximate_digit_width(metrics));
	int width = 560, chars, natural_width;

	pango_font_metrics_unref(metrics);
	if (monitor)
	{
		GdkRectangle area;

		gdk_monitor_get_workarea(monitor, &area);
		// Leave room for the label margins and the window frame.
		width = CLAMP(area.width - 80, 1, width);
	}
	chars = MAX(1, width * PANGO_SCALE / MAX(1, char_width));
	gtk_label_set_max_width_chars(GTK_LABEL(label), chars);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_widget_get_preferred_width(label, NULL, &natural_width);
	if (natural_width > width)
		gtk_label_set_max_width_chars(GTK_LABEL(label), MAX(1, chars * width / natural_width));
}

/* Transient for the parent and centred over it; centred on the screen
   without one */
static void place(GtkWidget *label)
{
	GdkDisplay *gd = gtk_widget_get_display(dialog);
	Window xid = 0;

	gtk_widget_realize(dialog);
	if (req.parent && req.pid && GDK_IS_X11_DISPLAY(gd))
	{
		Display *dpy = GDK_DISPLAY_XDISPLAY(gd);
		Atom prop = XInternAtom(dpy, "_AXRT_WINDOW", True);

		if (prop != None)
			xid = find_parent(dpy, DefaultRootWindow(dpy), prop, 0);
		if (xid)
		{
			GdkWindow *foreign = gdk_x11_window_foreign_new_for_display(gd, xid);
			XWindowAttributes a;
			GtkRequisition size;
			Window child;
			int x, y;

			if (foreign)
				gdk_window_set_transient_for(gtk_widget_get_window(dialog), foreign);
			if (XGetWindowAttributes(dpy, xid, &a) &&
				XTranslateCoordinates(dpy, xid, DefaultRootWindow(dpy), 0, 0, &x, &y, &child))
			{
				GdkMonitor *monitor = gdk_display_get_monitor_at_point(gd, x + a.width / 2, y + a.height / 2);
				int width, height;

				if (label)
					wrap_message(label, monitor);
				gtk_widget_get_preferred_size(dialog, 0, &size);
				if (req.chooser)
					gtk_window_get_default_size(GTK_WINDOW(dialog), &width, &height);
				else
				{
					width = size.width;
					height = size.height;
				}
				if (monitor)
				{
					GdkRectangle area;

					gdk_monitor_get_workarea(monitor, &area);
					width = MIN(MAX(width, size.width), area.width);
					height = MIN(MAX(height, size.height), area.height);
					x = CLAMP(x + (a.width - width) / 2, area.x, area.x + area.width - width);
					y = CLAMP(y + (a.height - height) / 2, area.y, area.y + area.height - height);
				}
				else
				{
					x += (a.width - width) / 2;
					y += (a.height - height) / 2;
				}
				gtk_window_move(GTK_WINDOW(dialog), x, y);
				return;
			}
		}
	}
	if (label)
		wrap_message(label, gdk_display_get_monitor_at_window(gd, gtk_widget_get_window(dialog)));
	if (!xid)
		gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER);
}

/************************************ Icons ************************************/

/* dopus-dialog --icon <size> <PNG file> <icon name or path>...: the first
   available image, drawn to a PNG at the given size.
   Program/linux_mime_host.c asks for icons its own search does not find.
   Exit status 0 when written. */
static int render_icon(int argc, char **argv)
{
	GtkIconTheme *theme = NULL;
	int size, i;

	if (argc < 5 || (size = atoi(argv[2])) < 8 || size > 512)
		return 2;
	for (i = 4; i < argc; i++)
	{
		GdkPixbuf *pixbuf;

		if (argv[i][0] == '/')
			pixbuf = gdk_pixbuf_new_from_file_at_scale(argv[i], size, size, TRUE, NULL);
		else
		{
			if (!theme && (!gtk_init_check(0, 0) || !(theme = gtk_icon_theme_get_default())))
				return 1;
			pixbuf = gtk_icon_theme_load_icon(theme, argv[i], size, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
		}

		if (pixbuf)
		{
			gboolean ok = gdk_pixbuf_save(pixbuf, argv[3], "png", 0, NULL);

			g_object_unref(pixbuf);
			return ok ? 0 : 1;
		}
	}
	return 1;
}

/************************************ File chooser ************************************/

/* The ASL caller is already waiting on this socket. Bound the wait so a
   stopped caller cannot trap the GTK main loop inside the filter callback. */
static gboolean cancel_on_disconnect(gpointer unused)
{
	(void)unused;
	if (!answered)
		answer("code", 0);
	return G_SOURCE_REMOVE;
}

static gboolean filter_request(const char *command, const char *value)
{
	char hex[CHOOSER_PATH_HEX], reply;
	GPollFD input = {0, G_IO_IN, 0};

	if (filter_disconnected || strlen(value) >= CHOOSER_PATH_BYTES)
		return FALSE;
	chooser_encode(hex, value);
	if (printf("%s %s\n", command, hex) < 0 || fflush(stdout) != 0 || g_poll(&input, 1, 1000) <= 0 ||
		read(0, &reply, 1) != 1 || (reply != 'Y' && reply != 'N'))
	{
		filter_disconnected = TRUE;
		g_idle_add(cancel_on_disconnect, NULL);
		return FALSE;
	}
	return reply == 'Y';
}

static void refresh_filter(GtkFileChooser *chooser);

/* GTK can run a filter across every row in one call. Do the uncached matches
   in idle slices, then refresh the list once that batch is ready. */
static gboolean check_pending_matches(gpointer chooser)
{
	gint64 deadline = g_get_monotonic_time() + 5000;
	char *name;

	while (!filter_disconnected && (name = g_queue_pop_head(&pending_matches)))
	{
		if (g_hash_table_lookup(filter_results, name) == GINT_TO_POINTER(3))
		{
			gboolean match = filter_request("match", name);

			g_hash_table_replace(filter_results, g_strdup(name), GINT_TO_POINTER(match ? 1 : 2));
		}
		g_free(name);
		if (!g_queue_is_empty(&pending_matches) && g_get_monotonic_time() >= deadline)
			return G_SOURCE_CONTINUE;
	}
	filter_work = 0;
	if (!filter_disconnected)
		refresh_filter(GTK_FILE_CHOOSER(chooser));
	return G_SOURCE_REMOVE;
}

static gboolean file_matches_path(const char *path, gboolean wait)
{
	char *basename, *name;
	gpointer cached;
	gboolean matches;

	if (filter_disconnected)
		return FALSE;
	if (!path || g_file_test(path, G_FILE_TEST_IS_DIR))
		return TRUE;
	basename = g_path_get_basename(path);
	name = g_ascii_strdown(basename, -1);
	matches = !req.reject_icons || !g_str_has_suffix(name, ".info");
	g_free(name);
	if (matches && req.filter)
	{
		cached = g_hash_table_lookup(filter_results, basename);
		if (cached && cached != GINT_TO_POINTER(3))
			matches = GPOINTER_TO_INT(cached) == 1;
		else if (wait)
		{
			matches = filter_request("match", basename);
			g_hash_table_replace(filter_results, g_strdup(basename), GINT_TO_POINTER(matches ? 1 : 2));
		}
		else
		{
			matches = FALSE;
			if (!cached)
			{
				g_hash_table_insert(filter_results, g_strdup(basename), GINT_TO_POINTER(3));
				g_queue_push_tail(&pending_matches, g_strdup(basename));
				if (!filter_work)
					filter_work = g_idle_add(check_pending_matches, dialog);
			}
		}
	}
	g_free(basename);
	return matches;
}

static gboolean file_matches(const GtkFileFilterInfo *info, gpointer unused)
{
	(void)unused;
	return file_matches_path(info->filename, FALSE);
}

static void refresh_filter(GtkFileChooser *chooser)
{
	GtkFileFilter *previous = chooser_filter;

	chooser_filter = gtk_file_filter_new();
	gtk_file_filter_set_name(chooser_filter, "Matching files");
	gtk_file_filter_add_custom(chooser_filter, GTK_FILE_FILTER_FILENAME, file_matches, NULL, NULL);
	gtk_file_chooser_add_filter(chooser, chooser_filter);
	gtk_file_chooser_set_filter(chooser, chooser_filter);
	if (previous)
		gtk_file_chooser_remove_filter(chooser, previous);
}

static gboolean apply_pattern(GtkFileChooser *chooser)
{
	const char *text = gtk_entry_get_text(GTK_ENTRY(pattern_entry));
	GtkStyleContext *style = gtk_widget_get_style_context(pattern_entry);
	char *encoded;
	gboolean accepted;

	if (!strcmp(text, applied_pattern_text))
	{
		gtk_style_context_remove_class(style, GTK_STYLE_CLASS_ERROR);
		return TRUE;
	}
	encoded = legacy_pattern ? g_convert(text, -1, req.charset, "UTF-8", NULL, NULL, NULL) : g_strdup(text);
	accepted = encoded && strlen(encoded) < sizeof(req.pattern) && filter_request("pattern", encoded);
	g_free(encoded);
	if (!accepted)
	{
		gtk_style_context_add_class(style, GTK_STYLE_CLASS_ERROR);
		gtk_widget_grab_focus(pattern_entry);
		return FALSE;
	}
	g_free(applied_pattern_text);
	applied_pattern_text = g_strdup(text);
	gtk_style_context_remove_class(style, GTK_STYLE_CLASS_ERROR);
	g_queue_clear_full(&pending_matches, g_free);
	g_hash_table_remove_all(filter_results);
	refresh_filter(chooser);
	return TRUE;
}

static void on_pattern_apply(GtkWidget *widget, gpointer chooser)
{
	(void)widget;
	apply_pattern(GTK_FILE_CHOOSER(chooser));
}

static void chooser_error(GtkWindow *window, const char *message)
{
	GtkWidget *error = gtk_message_dialog_new(
		window, GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", message);

	g_signal_connect_swapped(error, "response", G_CALLBACK(gtk_widget_destroy), error);
	gtk_widget_show(error);
}

static void on_chooser_response(GtkDialog *widget, int response, gpointer unused)
{
	GSList *paths, *item;
	unsigned int count;
	char *selection_folder = NULL;

	(void)unused;
	if (response != GTK_RESPONSE_ACCEPT)
	{
		answer("code", 0);
		return;
	}
	if (filter_disconnected)
		return;
	if (pattern_entry && !apply_pattern(GTK_FILE_CHOOSER(widget)))
		return;
	paths = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(widget));
	count = g_slist_length(paths);
	for (item = paths; item; item = item->next)
	{
		char *path = item->data;
		char *folder = count > 1 ? g_path_get_dirname(path) : NULL;
		const char *error = NULL;

		if (!chooser_path_fits(path, req.path_capacity, req.chooser == DIALOG_CHOOSER_FOLDER) ||
			(req.chooser != DIALOG_CHOOSER_FOLDER && !file_matches_path(path, TRUE)))
			error = "Choose a file or folder with a shorter path, no colon, and a name that matches the filter.";
		else if (folder && selection_folder && strcmp(folder, selection_folder))
			error = "Choose files from a single folder.";
		if (error)
		{
			if (!filter_disconnected)
				chooser_error(GTK_WINDOW(widget), error);
			g_free(folder);
			g_free(selection_folder);
			g_slist_free_full(paths, g_free);
			return;
		}
		g_free(selection_folder);
		selection_folder = folder;
	}
	g_free(selection_folder);
	if (!count)
		return;
	for (item = paths; item; item = item->next)
	{
		char hex[CHOOSER_PATH_HEX];

		chooser_encode(hex, item->data);
		printf("path %s\n", hex);
	}
	g_slist_free_full(paths, g_free);
	answer("button", count);
}

static void build_chooser(const char *title)
{
	GtkFileChooserAction action = GTK_FILE_CHOOSER_ACTION_OPEN;
	GtkFileChooser *chooser;
	char *cancel = to_utf8(req.cancel_label);
	char *accept = to_utf8(req.accept_label);

	if (req.chooser == DIALOG_CHOOSER_FOLDER)
		action = GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER;
	else if (req.chooser == DIALOG_CHOOSER_SAVE)
		action = GTK_FILE_CHOOSER_ACTION_SAVE;

	dialog = gtk_file_chooser_dialog_new(title,
										 NULL,
										 action,
										 cancel[0] ? cancel : "_Cancel",
										 GTK_RESPONSE_CANCEL,
										 accept[0]										   ? accept
										 : action == GTK_FILE_CHOOSER_ACTION_SAVE		   ? "_Save"
										 : action == GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER ? "_Select"
																						   : "_Open",
										 GTK_RESPONSE_ACCEPT,
										 NULL);
	g_free(cancel);
	g_free(accept);
	chooser = GTK_FILE_CHOOSER(dialog);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 840, 560);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
	gtk_file_chooser_set_local_only(chooser, TRUE);
	gtk_file_chooser_set_select_multiple(chooser, action == GTK_FILE_CHOOSER_ACTION_OPEN && req.multiple);
	gtk_file_chooser_set_do_overwrite_confirmation(chooser, action == GTK_FILE_CHOOSER_ACTION_SAVE);

	if (req.folder[0])
		gtk_file_chooser_set_current_folder(chooser, req.folder);
	if (req.initial[0] && action == GTK_FILE_CHOOSER_ACTION_SAVE)
	{
		char *name = g_filename_display_basename(req.initial);

		gtk_file_chooser_set_current_name(chooser, name);
		g_free(name);
	}

	if (action != GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER && (req.filter || req.reject_icons))
	{
		filter_results = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
		if (req.editable)
		{
			GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
			GtkWidget *label = gtk_label_new_with_mnemonic("_Pattern");
			GtkWidget *apply = gtk_button_new_with_mnemonic("_Apply");
			char *pattern = to_utf8(req.pattern);

			pattern_entry = gtk_entry_new();
			legacy_pattern = !g_utf8_validate(req.pattern, -1, NULL);
			gtk_entry_set_max_length(GTK_ENTRY(pattern_entry), CHOOSER_PATTERN_BYTES - 1);
			gtk_entry_set_text(GTK_ENTRY(pattern_entry), pattern);
			gtk_widget_set_tooltip_text(pattern_entry, "AmigaDOS pattern, for example #?.theme");
			applied_pattern_text = pattern;
			gtk_label_set_mnemonic_widget(GTK_LABEL(label), pattern_entry);
			gtk_box_pack_start(GTK_BOX(row), label, FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(row), pattern_entry, TRUE, TRUE, 0);
			gtk_box_pack_start(GTK_BOX(row), apply, FALSE, FALSE, 0);
			gtk_widget_show_all(row);
			gtk_file_chooser_set_extra_widget(chooser, row);
			g_signal_connect(pattern_entry, "activate", G_CALLBACK(on_pattern_apply), chooser);
			g_signal_connect(apply, "clicked", G_CALLBACK(on_pattern_apply), chooser);
		}
		refresh_filter(chooser);
	}
	if (req.initial[0] && action == GTK_FILE_CHOOSER_ACTION_OPEN && file_matches_path(req.initial, TRUE))
		gtk_file_chooser_select_filename(chooser, req.initial);
	g_signal_connect(dialog, "response", G_CALLBACK(on_chooser_response), NULL);
}

/************************************ Main ************************************/

int main(int argc, char **argv)
{
	GIOChannel *input;
	GtkWidget *label = NULL;
	char *title, *text;
	int pos;

	if (argc > 1 && !strcmp(argv[1], "--icon"))
		return render_icon(argc, argv);
	if (!read_request())
		return 1;
	g_set_prgname("dopus-dialog");
	if (!gtk_init_check(&argc, &argv))
		return 1;

	title = to_utf8(req.title);
	if (req.chooser)
	{
		build_chooser(title);
		text = NULL;
	}
	else
	{
		choose_keys();
		text = to_utf8(req.text->str);

		// A plain dialog with a label: GtkMessageDialog keeps an image of its own
		// that aborts without an icon theme
		dialog = gtk_dialog_new();
		label = gtk_label_new(0);
		if (lined_up(text))
		{
			char *escaped = g_markup_escape_text(text, -1);
			char *markup = g_strdup_printf("<tt>%s</tt>", escaped);

			gtk_label_set_markup(GTK_LABEL(label), markup);
			gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_LEFT);
			g_free(markup);
			g_free(escaped);
		}
		else
		{
			gtk_label_set_text(GTK_LABEL(label), text);
			gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
		}
		gtk_widget_set_margin_start(label, 18);
		gtk_widget_set_margin_end(label, 18);
		gtk_widget_set_margin_top(label, 18);
		gtk_widget_set_margin_bottom(label, 12);
		gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), label, TRUE, TRUE, 0);
		gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
		gtk_window_set_title(GTK_WINDOW(dialog), title);
		for (pos = 0; pos < req.count; pos++)
		{
			char *label = mnemonic_label(pos);

			gtk_dialog_add_button(GTK_DIALOG(dialog), label, pos);
			g_free(label);
		}
		if (req.okay >= 0 && req.okay < req.count)
			gtk_dialog_set_default_response(GTK_DIALOG(dialog), req.okay);

		g_signal_connect(dialog, "response", G_CALLBACK(on_response), 0);
		g_signal_connect(dialog, "key-press-event", G_CALLBACK(on_key), 0);
	}
	gtk_window_set_modal(GTK_WINDOW(dialog), req.modal != 0);
	g_signal_connect(dialog, "map-event", G_CALLBACK(on_map), 0);
	input = g_io_channel_unix_new(0);
	g_io_add_watch(input, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, 0);

	// Size the message and buttons before placing the still hidden window.
	if (label)
		gtk_widget_show_all(gtk_bin_get_child(GTK_BIN(dialog)));
	place(label);
	gtk_widget_show_all(dialog);
	gtk_main();

	g_free(title);
	g_free(text);
	g_free(applied_pattern_text);
	g_queue_clear_full(&pending_matches, g_free);
	if (filter_results)
		g_hash_table_destroy(filter_results);
	return 0;
}
