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
 * With --icon it draws an icon of the theme instead (render_icon()), with
 * --scrollbar-theme the scroll bars of the theme for AxRT
 * (linux_scrollbar_theme.c), with --checksum the Checksums window for the
 * files named (linux_dialog_checksum.c), with --send it sends folders and
 * commands to the running DOpus (linux_dialog_remote.c). A request with
 * "tray" puts the icon of DOpus in the tray of the desktop
 * (linux_dialog_tray.c) and checks for a new version of Linux Opus
 * (linux_dialog_update.c); one with "remote" takes the folders and commands
 * of other programs for DOpus (linux_dialog_remote.c).
 *
 * Keys as in the requester of Intuition (Library/simplerequest.c): each
 * button has the first letter of its label that no button before it has
 * (shown underlined), y answers 1, n and Escape 0, Return the okay button.
 * A message with columns lined up by spaces (as the replace requester's)
 * shows in a fixed-width font.
 */

#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <fontconfig/fontconfig.h>
#include <fontconfig/fcfreetype.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux_dialog_host.h"
#include "linux_dialog_key.h"
#include "linux_filechooser_protocol.h"
#include "linux_dialog_viewer.h"
#include "linux_dialog_panel.h"
#include "linux_dialog_console.h"
#include "linux_font_writer.h"
#include "linux_scrollbar_theme.h"
#include "linux_dialog_pie.h"
#include "linux_dialog_icon.h"
#include "linux_dialog_tray.h"
#include "linux_dialog_udisks.h"
#include "linux_dialog_checksum.h"
#include "linux_dialog_rate.h"
#include "linux_dialog_remote.h"

#define MAX_BUTTONS 16
#define MAX_LINE (CHOOSER_PATH_HEX + 16)

/* The columns of a place list: the assign name, its directory as Linux
   shows it, its AmigaDOS path */
enum { PLACE_NAME, PLACE_SHOWN, PLACE_PATH, PLACE_COLUMNS };

/* An entry of the list of pages of a form ("group", then "tab" for each of
   its pages): a notebook with a tab for each page, or the page alone */
struct FormGroup
{
	char *name;
	GPtrArray *pages; /* the names of its pages */
	GPtrArray *slots; /* the scrolled window of each page in the form */
	GtkWidget *entry; /* its child of the stack of pages */
};

static void free_form_group(gpointer data)
{
	struct FormGroup *group = data;
	g_free(group->name);
	g_ptr_array_unref(group->pages);
	g_ptr_array_unref(group->slots);
	g_free(group);
}

static struct
{
	long pid;
	unsigned long parent;
	int modal;
	char *title;
	GString *text;
	GString *credits;
	char *labels[MAX_BUTTONS];
	int count;
	int okay;
	int progress;
	gboolean progress_center;
	int about;
	gboolean clock;
	int clock_left, clock_top;
	gboolean tray;						 /* the icon in the tray, with the labels as its menu */
	gboolean remote;					 /* the folders and commands of other programs */
	char *update_version, *update_state; /* of the check for a new version (tray) */
	gboolean update_check;
	struct DialogViewer viewer;
	struct DialogPanel panel;
	char viewer_path[CHOOSER_PATH_BYTES];
	char clipboard_directory[CHOOSER_PATH_BYTES];
	char *viewer_search;
	unsigned int logo_width, logo_height, logo_frames;
	GPtrArray *logo;
	struct FormField fields[DIALOG_FORM_FIELDS_MAX];
	unsigned int field_count;
	struct
	{
		int rgb, field;
	} pens[DIALOG_FORM_PENS_MAX];
	unsigned int pen_count;
	char *form_page, *form_label, *form_value, *form_device;
	GPtrArray *form_groups; /* struct FormGroup, the entries of the list of pages */
	GPtrArray *form_choices, *form_defaults, *form_reserved;
	GdkPixbuf *form_image; /* the image of the next field, form_image_rows of its rows so far */
	int form_image_rows, form_action_fields[2];
	int form_cancel, form_changes_only, form_toggle, form_pen_field, preferences_window;
	int form_unless[2]; /* the list of choices and its choice */
	unsigned int form_focus;
	int action_choice, inactive_value;
	unsigned int inactive_buttons;
	int chooser, multiple, reject_icons, editable, filter;
	unsigned int path_capacity;
	char *accept_label, *cancel_label, *keyfinder;
	char *console;	/* the text a CLI console shows first */
	char *font_dir; /* where the font fields write the fonts they make */
	char pattern[CHOOSER_PATTERN_BYTES];
	char folder[CHOOSER_PATH_BYTES], initial[CHOOSER_PATH_BYTES];
} req;

static gunichar keys[MAX_BUTTONS];
static GtkWidget *dialog;
static gboolean answered;
static GtkWidget *pattern_entry;
static char *applied_pattern_text;
static GtkFileFilter *chooser_filter;
static GHashTable *filter_results;
static GQueue pending_matches = G_QUEUE_INIT;
static guint filter_work;
static gboolean filter_disconnected;
static GtkWidget *progress_labels[4], *progress_bars[2];
/* The bytes of the operation, its speed and the time left (linux_dialog_rate.c) */
static GtkWidget *progress_rate_label;
static struct ProgressRate progress_rate;
static guint64 progress_total;
static gboolean progress_paused;
#define PROGRESS_PAUSE 1 /* the response of the Pause button */
static GtkWidget *clock_label;
static GtkWidget *form_stack;
static GtkWidget *finder_entry, *finder_status, *finder_typing;
static GtkTextBuffer *finder_function;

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

/* out: the n bytes of hex, which has exactly 2 * n hexadecimal digits */
static gboolean hex_decode(unsigned char *out, const char *hex, size_t n)
{
	if (strlen(hex) != n * 2)
		return FALSE;
	for (size_t i = 0; i < n; ++i)
	{
		int hi = chooser_digit(hex[i * 2]);
		int lo = chooser_digit(hex[i * 2 + 1]);
		if (hi < 0 || lo < 0)
			return FALSE;
		out[i] = hi * 16 + lo;
	}
	return TRUE;
}

/* A row of the image of the next field: pixels of four bytes A, R, G, B */
static gboolean add_image_row(const char *hex)
{
	if (!req.form_image || req.form_image_rows >= gdk_pixbuf_get_height(req.form_image))
		return FALSE;
	int width = gdk_pixbuf_get_width(req.form_image);
	unsigned char *row =
		gdk_pixbuf_get_pixels(req.form_image) + req.form_image_rows * gdk_pixbuf_get_rowstride(req.form_image);
	unsigned char *argb = g_malloc(width * 4);
	gboolean ok = hex_decode(argb, hex, width * 4);
	for (int x = 0; ok && x < width; ++x)
	{
		memcpy(row + x * 4, argb + x * 4 + 1, 3);
		row[x * 4 + 3] = argb[x * 4];
	}
	g_free(argb);
	req.form_image_rows += ok;
	return ok;
}

/* The original logo uses two word-aligned, big-endian bitplanes. */
static gboolean add_logo_frame(const char *hex)
{
	static const unsigned char palette[][4] = {{0, 0, 0, 0}, {0, 0, 0, 255}, {240, 240, 240, 255}, {243, 167, 0, 255}};
	if (!req.logo || req.logo->len == req.logo_frames)
		return FALSE;
	unsigned int row_bytes = ((req.logo_width + 15) / 16) * 2;
	unsigned int plane_size = row_bytes * req.logo_height;
	unsigned char *planes = g_malloc(plane_size * 2);
	if (!hex_decode(planes, hex, plane_size * 2))
	{
		g_free(planes);
		return FALSE;
	}
	GdkPixbuf *frame = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, req.logo_width, req.logo_height);
	int stride = gdk_pixbuf_get_rowstride(frame);
	unsigned char *pixels = gdk_pixbuf_get_pixels(frame);
	for (unsigned int y = 0; y < req.logo_height; ++y)
		for (unsigned int x = 0; x < req.logo_width; ++x)
		{
			unsigned int bit = 7 - (x % 8);
			unsigned int offset = y * row_bytes + x / 8;
			unsigned int pen = ((planes[offset + plane_size] >> bit) & 1) * 2 + ((planes[offset] >> bit) & 1);
			memcpy(pixels + y * stride + x * 4, palette[pen], 4);
		}
	g_free(planes);
	g_ptr_array_add(req.logo, frame);
	return TRUE;
}

/* A place name: not empty, at most the longest name of the field, no
   colon, slash or control character */
static gboolean place_name_valid(const struct FormField *field, const char *name, size_t length)
{
	if (!length || length > (size_t)field->number)
		return FALSE;
	for (size_t i = 0; i < length; ++i)
		if (name[i] == ':' || name[i] == '/' || (unsigned char)name[i] < ' ')
			return FALSE;
	return TRUE;
}

/* A row of a place list, "NAME:path", with a valid name and a path within
   the longest path of the field */
static gboolean place_row_valid(const struct FormField *field, const char *row)
{
	const char *colon = strchr(row, ':');
	return colon && place_name_valid(field, row, colon - row) && colon[1] &&
		   strlen(colon + 1) <= (size_t)field->maximum;
}

/* The rows and the defaults of a place list (in req.form_choices and
   req.form_defaults until its field line) */
static gboolean place_rows_valid(const struct FormField *field)
{
	GPtrArray *sets[] = {req.form_choices, req.form_defaults};

	if (field->number < 1 || field->number > 255 || field->maximum < 1 || field->maximum >= CHOOSER_PATH_BYTES)
		return FALSE;
	for (unsigned int set = 0; set < G_N_ELEMENTS(sets); ++set)
	{
		if (!sets[set])
			continue;
		if (sets[set]->len > DIALOG_PLACE_ROWS_MAX)
			return FALSE;
		for (unsigned int i = 0; i < sets[set]->len; ++i)
			if (!place_row_valid(field, g_ptr_array_index(sets[set], i)))
				return FALSE;
	}
	return TRUE;
}

/* What a field of a form depends on; FALSE: another line of the request */
static gboolean read_condition(const char *line, const char *value)
{
	if (!strcmp(line, "require-toggle"))
		req.form_toggle = atoi(value);
	else if (!strcmp(line, "unless"))
		sscanf(value, "%d %d", &req.form_unless[0], &req.form_unless[1]);
	else if (!strcmp(line, "pen-field"))
		req.form_pen_field = atoi(value);
	else
		return FALSE;
	return TRUE;
}

/* Reads the request up to "show"; FALSE when it ended before */
static gboolean read_request(void)
{
	char *line;

	req.okay = -1;
	req.form_cancel = -1;
	req.path_capacity = 256;
	req.text = g_string_new(0);
	req.credits = g_string_new(0);
	while ((line = read_line()))
	{
		char *value = strchr(line, ' ');

		if (value)
			*value++ = 0;
		else
			value = line + strlen(line);
		if (!strcmp(line, "show"))
			return req.remote || req.chooser || req.progress || req.keyfinder || req.clock || req.panel.kind ||
				   req.clipboard_directory[0] || req.console || (req.viewer.mode && req.viewer_path[0]) ||
				   req.count > 0 || (req.about && req.logo && req.logo->len == req.logo_frames);
		if (!strcmp(line, "pid"))
			req.pid = strtol(value, 0, 10);
		else if (!strcmp(line, "parent"))
			req.parent = strtoul(value, 0, 16);
		else if (!strcmp(line, "modal"))
			req.modal = atoi(value);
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
		else if (!strcmp(line, "focus-field"))
			req.form_focus = strtoul(value, NULL, 10);
		else if (!strcmp(line, "progress"))
			req.progress = atoi(value);
		else if (!strcmp(line, "progress-center"))
			req.progress_center = atoi(value) != 0;
		else if (!strcmp(line, "clock"))
			req.clock = sscanf(value, "%d %d", &req.clock_left, &req.clock_top) == 2;
		else if (!strcmp(line, "tray"))
			req.tray = atoi(value) != 0;
		else if (!strcmp(line, "remote"))
			req.remote = atoi(value) != 0;
		else if (!strcmp(line, "update-version"))
		{
			g_free(req.update_version);
			req.update_version = g_strdup(value);
		}
		else if (!strcmp(line, "update-state"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			g_free(req.update_state);
			req.update_state = g_strdup(decoded);
		}
		else if (!strcmp(line, "update-check"))
			req.update_check = atoi(value) != 0;
		else if (!strcmp(line, "clipboard-image"))
		{
			if (!chooser_decode(req.clipboard_directory, value, sizeof(req.clipboard_directory)))
				return FALSE;
		}
		else if (!strcmp(line, "console"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			g_free(req.console);
			req.console = g_strdup(decoded);
		}
		else if (!strcmp(line, "viewer"))
		{
			if (sscanf(value,
					   "%d %d %d %d %d %d",
					   &req.viewer.mode,
					   &req.viewer.next,
					   &req.viewer.left,
					   &req.viewer.top,
					   &req.viewer.width,
					   &req.viewer.height) != 6)
				return FALSE;
		}
		else if (!strcmp(line, "viewer-path"))
		{
			if (!chooser_decode(req.viewer_path, value, sizeof(req.viewer_path)))
				return FALSE;
		}
		else if (!strcmp(line, "viewer-search"))
			req.viewer_search = g_strdup(value);
		else if (!strcmp(line, "panel"))
		{
			if (sscanf(value,
					   "%d %d %d %d %d %d %d %d",
					   &req.panel.kind,
					   &req.panel.columns,
					   &req.panel.left,
					   &req.panel.top,
					   &req.panel.width,
					   &req.panel.height,
					   &req.panel.flags,
					   &req.panel.font_pixels) != 8)
				return FALSE;
		}
		else if (!strcmp(line, "keyfinder"))
			req.keyfinder = g_strdup(value);
		else if (!strcmp(line, "about"))
			req.about = atoi(value);
		else if (!strcmp(line, "logo"))
		{
			if (req.logo || sscanf(value, "%u %u %u", &req.logo_width, &req.logo_height, &req.logo_frames) != 3 ||
				!req.logo_width || req.logo_width > 128 || !req.logo_height || req.logo_height > 128 ||
				!req.logo_frames || req.logo_frames > 64)
				return FALSE;
			req.logo = g_ptr_array_new_with_free_func(g_object_unref);
		}
		else if (!strcmp(line, "logo-frame"))
		{
			if (!add_logo_frame(value))
				return FALSE;
		}
		else if (!strcmp(line, "credits"))
		{
			g_string_append(req.credits, value);
			g_string_append_c(req.credits, '\n');
		}
		else if (!strcmp(line, "page"))
		{
			g_free(req.form_page);
			req.form_page = g_strdup(value);
		}
		else if (!strcmp(line, "font-dir"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			g_free(req.font_dir);
			req.font_dir = g_strdup(decoded);
		}
		else if (!strcmp(line, "group"))
		{
			if (!req.form_groups)
				req.form_groups = g_ptr_array_new_with_free_func(free_form_group);
			if (req.form_groups->len >= DIALOG_FORM_FIELDS_MAX)
				return FALSE;
			struct FormGroup *group = g_new0(struct FormGroup, 1);
			group->name = g_strdup(value);
			group->pages = g_ptr_array_new_with_free_func(g_free);
			group->slots = g_ptr_array_new();
			g_ptr_array_add(req.form_groups, group);
		}
		else if (!strcmp(line, "tab"))
		{
			// a page of the last group
			if (!req.form_groups || !req.form_groups->len)
				return FALSE;
			struct FormGroup *group = g_ptr_array_index(req.form_groups, req.form_groups->len - 1);
			if (group->pages->len >= DIALOG_FORM_FIELDS_MAX)
				return FALSE;
			g_ptr_array_add(group->pages, g_strdup(value));
		}
		else if (!strcmp(line, "label"))
		{
			g_free(req.form_label);
			req.form_label = g_strdup(value);
		}
		else if (!strcmp(line, "cancel-response"))
			req.form_cancel = atoi(value);
		else if (!strcmp(line, "inactive-actions"))
		{
			if (sscanf(value, "%d %d %u", &req.action_choice, &req.inactive_value, &req.inactive_buttons) != 3 ||
				req.action_choice < 0 || req.action_choice > DIALOG_FORM_FIELDS_MAX)
				return FALSE;
		}
		else if (!strcmp(line, "changes-only"))
			req.form_changes_only = atoi(value) != 0;
		else if (!strcmp(line, "preferences-window"))
			req.preferences_window = atoi(value) != 0;
		else if (read_condition(line, value))
			continue;
		else if (!strcmp(line, "pen"))
		{
			unsigned int rgb;
			int source;

			if (req.pen_count == DIALOG_FORM_PENS_MAX || sscanf(value, "%x %d", &rgb, &source) != 2 || rgb > 0xffffff ||
				source < 0 || source > DIALOG_FORM_FIELDS_MAX)
				return FALSE;
			req.pens[req.pen_count].rgb = (int)rgb;
			req.pens[req.pen_count++].field = source;
		}
		else if (!strcmp(line, "choice"))
		{
			if (!req.form_choices)
				req.form_choices = g_ptr_array_new_with_free_func(g_free);
			g_ptr_array_add(req.form_choices, g_strdup(value));
		}
		else if (!strcmp(line, "path-choice"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			if (!req.form_choices)
				req.form_choices = g_ptr_array_new_with_free_func(g_free);
			g_ptr_array_add(req.form_choices, g_strdup(decoded));
		}
		else if (!strcmp(line, "place-default"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			if (!req.form_defaults)
				req.form_defaults = g_ptr_array_new_with_free_func(g_free);
			g_ptr_array_add(req.form_defaults, g_strdup(decoded));
		}
		else if (!strcmp(line, "place-reserved"))
		{
			char decoded[CHOOSER_PATH_BYTES];
			if (!chooser_decode(decoded, value, sizeof(decoded)) ||
				(req.form_reserved && req.form_reserved->len >= DIALOG_PLACE_RESERVED_MAX))
				return FALSE;
			if (!req.form_reserved)
				req.form_reserved = g_ptr_array_new_with_free_func(g_free);
			g_ptr_array_add(req.form_reserved, g_strdup(decoded));
		}
		else if (!strcmp(line, "value"))
		{
			char decoded[CHOOSER_PATH_BYTES];

			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			g_free(req.form_value);
			req.form_value = g_strdup(decoded);
		}
		else if (!strcmp(line, "image"))
		{
			int width, height;
			if (req.form_image || sscanf(value, "%d %d", &width, &height) != 2 || width < 1 ||
				width > DIALOG_IMAGE_MAX || height < 1 || height > DIALOG_IMAGE_MAX)
				return FALSE;
			req.form_image = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
			req.form_image_rows = 0;
		}
		else if (!strcmp(line, "image-row"))
		{
			if (!add_image_row(value))
				return FALSE;
		}
		else if (!strcmp(line, "action-fields"))
		{
			if (sscanf(value, "%d %d", &req.form_action_fields[0], &req.form_action_fields[1]) != 2)
				return FALSE;
		}
		else if (!strcmp(line, "device"))
		{
			char decoded[CHOOSER_PATH_BYTES];

			if (!chooser_decode(decoded, value, sizeof(decoded)))
				return FALSE;
			g_free(req.form_device);
			req.form_device = g_strdup(decoded);
		}
		else if (!strcmp(line, "field"))
		{
			if (req.field_count == DIALOG_FORM_FIELDS_MAX || !req.form_page || !req.form_label)
				return FALSE;
			struct FormField *field = req.fields + req.field_count;

			if (sscanf(value,
					   "%d %d %d %d %u",
					   &field->kind,
					   &field->minimum,
					   &field->maximum,
					   &field->number,
					   &field->text_options) < 4 ||
				field->kind < DIALOG_FIELD_CHECK || field->kind > DIALOG_FIELD_TOOLTYPES ||
				field->minimum > field->maximum + (field->kind == DIALOG_FIELD_LIST) ||
				(dialog_field_is_text(field->kind) && (!req.form_value || field->maximum >= CHOOSER_PATH_BYTES)) ||
				(field->kind == DIALOG_FIELD_BUTTON && !req.form_value) ||
				(field->kind == DIALOG_FIELD_IMAGE) !=
					(req.form_image && req.form_image_rows == gdk_pixbuf_get_height(req.form_image)) ||
				(field->kind != DIALOG_FIELD_BUTTON && (req.form_action_fields[0] || req.form_action_fields[1])) ||
				(dialog_field_has_rows(field->kind) && field->maximum >= CHOOSER_PATH_BYTES) ||
				(field->kind == DIALOG_FIELD_PLACE_LIST && !place_rows_valid(field)) ||
				(field->kind != DIALOG_FIELD_PLACE_LIST && (req.form_defaults || req.form_reserved)) ||
				!(field->text_options & DIALOG_TEXT_DISK_LABEL) != !req.form_device ||
				(req.form_device && field->kind != DIALOG_FIELD_TEXT))
				return FALSE;
			/* a list may be empty (maximum one below minimum) */
			if (field->kind == DIALOG_FIELD_LIST && !req.form_choices)
				req.form_choices = g_ptr_array_new_with_free_func(g_free);
			if ((field->kind == DIALOG_FIELD_COMBO || field->kind == DIALOG_FIELD_LIST ||
				 field->kind == DIALOG_FIELD_PIE) &&
				(!req.form_choices || req.form_choices->len != (unsigned int)(field->maximum - field->minimum + 1)))
				return FALSE;
			if (field->kind == DIALOG_FIELD_PIE &&
				(field->minimum || field->maximum != 1 || field->number < 0 || field->number > 1000))
				return FALSE;
			field->page = g_strdup(req.form_page);
			field->label = g_steal_pointer(&req.form_label);
			field->text = g_steal_pointer(&req.form_value);
			field->device = g_steal_pointer(&req.form_device);
			field->image = g_steal_pointer(&req.form_image);
			memcpy(field->action_fields, req.form_action_fields, sizeof(field->action_fields));
			memset(req.form_action_fields, 0, sizeof(req.form_action_fields));
			field->choices = g_steal_pointer(&req.form_choices);
			field->defaults = g_steal_pointer(&req.form_defaults);
			field->reserved = g_steal_pointer(&req.form_reserved);
			field->require_toggle = req.form_toggle;
			req.form_toggle = 0;
			field->unless_field = req.form_unless[0];
			field->unless_choice = req.form_unless[1];
			memset(req.form_unless, 0, sizeof(req.form_unless));
			field->pen_field = req.form_pen_field;
			req.form_pen_field = 0;
			field->custom = field->number;
			++req.field_count;
		}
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

static gboolean valid_request(void)
{
	return read_request() && dialog_icon_valid(req.fields, req.field_count);
}

/* The text to show: a byte outside a UTF-8 sequence as U+FFFD */
static char *to_utf8(const char *s)
{
	return s ? g_utf8_make_valid(s, -1) : g_strdup("");
}

/* The key of the character at *p in lower case, 0 for a byte outside
   UTF-8; *p moves past it */
static gunichar next_key(const char **p)
{
	gunichar c = g_utf8_get_char_validated(*p, -1);

	if (c > 0x10ffff)
	{
		(*p)++;
		return 0;
	}
	*p = g_utf8_next_char(*p);
	return g_unichar_tolower(c);
}

/* A label may mark its key with an underscore before it, as the GadTools
   buttons of DOpus do ("_OK" of AsyncRequest()): the underscore goes and
   that character (in lower case) is the key the button asks for; two
   underscores stay one */
static gunichar marked[MAX_BUTTONS];

static void take_marked_keys(void)
{
	for (int pos = 0; pos < req.count; pos++)
	{
		char *in = req.labels[pos], *out = in;

		marked[pos] = 0;
		for (; *in; in++)
		{
			if (*in == '_' && in[1] == '_')
				*out++ = *in++;
			else if (*in == '_' && in[1])
			{
				const char *key = in + 1;

				if (!marked[pos])
					marked[pos] = next_key(&key);
			}
			else
				*out++ = *in;
		}
		*out = 0;
	}
}

/* A button before pos has key c */
static gboolean key_taken(int pos, gunichar c)
{
	for (int prior = 0; prior < pos; prior++)
		if (keys[prior] == c)
			return TRUE;
	return FALSE;
}

/* The key of each button, as Library/simplerequest.c chooses it: the key a
   label marks, else the first character of the label (in lower case) that
   no button before it has */
static void choose_keys(void)
{
	for (int pos = 0; pos < req.count; pos++)
	{
		const char *p = req.labels[pos];

		keys[pos] = marked[pos] && !key_taken(pos, marked[pos]) ? marked[pos] : 0;
		while (*p && !keys[pos])
		{
			gunichar c = next_key(&p);

			if (pos == 0 || !key_taken(pos, c))
				keys[pos] = c;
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
	if (req.keyfinder && GDK_IS_X11_WINDOW(gtk_widget_get_window(w)))
		printf("shown %lu\n", GDK_WINDOW_XID(gtk_widget_get_window(w)));
	else
		printf("shown\n");
	fflush(stdout);
	return FALSE;
}

/* The line of the speed, also once a second while nothing comes */
static gboolean show_progress_rate(gpointer unused)
{
	char *text = progress_rate_text(&progress_rate, g_get_monotonic_time(), progress_total);

	(void)unused;
	gtk_label_set_text(GTK_LABEL(progress_rate_label), text ? text : "");
	gtk_widget_set_visible(progress_rate_label, text != NULL);
	g_free(text);
	return G_SOURCE_CONTINUE;
}

static void show_progress_state(const char *payload)
{
	char **fields = g_strsplit(payload, " ", -1);
	char decoded[256];
	guint count = g_strv_length(fields);

	// The bytes of the operation and their total follow the texts
	if (count == 9)
	{
		progress_total = g_ascii_strtoull(fields[8], NULL, 10);
		progress_rate_add(&progress_rate, g_get_monotonic_time(), g_ascii_strtoull(fields[7], NULL, 10));
		show_progress_rate(NULL);
	}
	if (count == 7 || count == 9)
	{
		for (unsigned int i = 0; i < G_N_ELEMENTS(progress_bars); ++i)
		{
			int value = atoi(fields[i]);
			gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress_bars[i]), CLAMP(value, 0, 100) / 100.0);
			gtk_widget_set_visible(progress_bars[i], value >= 0);
		}
		if (chooser_decode(decoded, fields[2], sizeof(decoded)))
		{
			char *title = to_utf8(decoded);
			gtk_window_set_title(GTK_WINDOW(dialog), title);
			g_free(title);
		}
		for (unsigned int i = 0; i < G_N_ELEMENTS(progress_labels); ++i)
		{
			if (chooser_decode(decoded, fields[3 + i], sizeof(decoded)))
			{
				char *text = to_utf8(decoded);
				gtk_label_set_text(GTK_LABEL(progress_labels[i]), text);
				gtk_widget_set_visible(progress_labels[i], *text != 0);
				g_free(text);
			}
		}
	}
	g_strfreev(fields);
}

static void finder_lookup(GtkEntry *entry, gpointer unused)
{
	(void)unused;
	char hex[80 * 4 * 2 + 1]; /* up to 80 Unicode characters in the entry */
	chooser_encode(hex, gtk_entry_get_text(entry));
	printf("lookup %s\n", hex);
	fflush(stdout);
}

static gboolean finder_focus(GtkWidget *entry, GdkEventFocus *event, gpointer unused)
{
	(void)event;
	(void)unused;
	finder_key_focus(entry);
	return FALSE;
}

static gboolean finder_capture(GtkWidget *window, GdkEventKey *event, gpointer unused)
{
	(void)unused;
	if (gtk_window_get_focus(GTK_WINDOW(window)) != finder_entry ||
		gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(finder_typing)))
		return FALSE;
	int raw = finder_key_event(event);
	if (raw >= 0 && !(raw & 0xffff))
	{
		if (event->keyval == GDK_KEY_Return)
			return TRUE; /* a captured shortcut has already been looked up */
		if (event->keyval == GDK_KEY_Tab)
		{
			gtk_widget_grab_focus(finder_typing);
			return TRUE;
		}
		if (event->keyval == GDK_KEY_Escape)
			return FALSE;
	}
	if (raw >= 0)
	{
		printf("rawkey %d\n", raw);
		fflush(stdout);
	}
	return TRUE;
}

static void build_keyfinder(const char *title)
{
	dialog = gtk_dialog_new();
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 500, 300);
	GtkWidget *grid = gtk_grid_new();
	gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), grid);

	char *caption = to_utf8(req.keyfinder);
	GtkWidget *label = gtk_label_new_with_mnemonic(caption);
	g_free(caption);
	finder_entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(finder_entry), 80);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), finder_entry);
	gtk_widget_set_hexpand(finder_entry, TRUE);
	gtk_grid_attach(GTK_GRID(grid), label, 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), finder_entry, 1, 0, 1, 1);
	g_signal_connect(finder_entry, "activate", G_CALLBACK(finder_lookup), NULL);
	g_signal_connect(finder_entry, "focus-in-event", G_CALLBACK(finder_focus), NULL);
	/* Capture before GtkWindow processes mnemonics such as Alt+T. */
	g_signal_connect(dialog, "key-press-event", G_CALLBACK(finder_capture), NULL);
	g_signal_connect(dialog, "key-release-event", G_CALLBACK(finder_capture), NULL);
	gtk_entry_set_placeholder_text(GTK_ENTRY(finder_entry), "Press a shortcut");
	finder_typing = gtk_check_button_new_with_mnemonic("_Type shortcut");
	gtk_grid_attach(GTK_GRID(grid), finder_typing, 2, 0, 1, 1);
	g_signal_connect_swapped(finder_typing, "toggled", G_CALLBACK(gtk_widget_grab_focus), finder_entry);

	caption = to_utf8(req.text->str);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new(caption), 0, 1, 1, 1);
	g_free(caption);
	finder_status = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(finder_status), 0);
	gtk_grid_attach(GTK_GRID(grid), finder_status, 1, 1, 1, 1);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkWidget *view = gtk_text_view_new();
	gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
	gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), FALSE);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
	finder_function = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_container_add(GTK_CONTAINER(scroll), view);
	gtk_grid_attach(GTK_GRID(grid), scroll, 0, 2, 3, 1);
	gtk_window_set_focus(GTK_WINDOW(dialog), finder_entry);
	g_signal_connect(dialog, "response", G_CALLBACK(on_response), NULL);
}

static void finder_update(const char *line)
{
	char decoded[CHOOSER_PATH_BYTES];
	const char *space = strchr(line, ' ');
	if (!space || !chooser_decode(decoded, space + 1, sizeof(decoded)))
		return;
	char *text = to_utf8(decoded);
	if (g_str_has_prefix(line, "key "))
		gtk_entry_set_text(GTK_ENTRY(finder_entry), text);
	else if (g_str_has_prefix(line, "found "))
	{
		gtk_label_set_text(GTK_LABEL(finder_status), text);
		gtk_text_buffer_set_text(finder_function, "", 0);
	}
	else if (g_str_has_prefix(line, "instruction "))
	{
		GtkTextIter end;
		gtk_text_buffer_get_end_iter(finder_function, &end);
		gtk_text_buffer_insert(finder_function, &end, text, -1);
		gtk_text_buffer_insert(finder_function, &end, "\n", 1);
	}
	g_free(text);
}

/* Dialogs run inside the main loop (a picker of a form field, its error):
   gtk_main_quit() cannot end them, so the end of the input ends the helper */
static int nested_runs;

static gint run_nested(GtkDialog *nested)
{
	++nested_runs;
	gint response = gtk_dialog_run(nested);
	--nested_runs;
	return response;
}

static void input_ended(void)
{
	answered = TRUE;
	if (nested_runs)
		_exit(0);
	gtk_main_quit();
}

static void append_list_row(const char *row, gboolean first)
{
	struct FormField *field = req.fields;
	if (req.field_count != 1 || field->kind != DIALOG_FIELD_LIST)
		return;
	GtkTreeView *view = GTK_TREE_VIEW(field->input);
	GtkListStore *model = GTK_LIST_STORE(gtk_tree_view_get_model(view));
	if (first)
		gtk_list_store_clear(model);
	GtkTreeIter entry;
	char *text = to_utf8(row);
	gtk_list_store_insert_with_values(model, &entry, -1, 0, text, -1);
	g_free(text);
	if (first)
	{
		gtk_tree_selection_select_iter(gtk_tree_view_get_selection(view), &entry);
	}
}

/* Selects a row of the only list field (its index from 0) and shows it */
static void select_list_row(const char *text)
{
	struct FormField *field = req.fields;
	char *end;
	long index = strtol(text, &end, 10);
	if (req.field_count != 1 || field->kind != DIALOG_FIELD_LIST || end == text || *end || index < 0 ||
		index > G_MAXINT)
		return;
	GtkTreeView *view = GTK_TREE_VIEW(field->input);
	GtkTreeModel *model = gtk_tree_view_get_model(view);
	GtkTreeIter entry;
	if (!gtk_tree_model_iter_nth_child(model, &entry, NULL, (int)index))
		return;
	gtk_tree_selection_select_iter(gtk_tree_view_get_selection(view), &entry);
	GtkTreePath *path = gtk_tree_model_get_path(model, &entry);
	gtk_tree_view_scroll_to_cell(view, path, NULL, FALSE, 0, 0);
	gtk_tree_path_free(path);
}

/* Later lines from DOpus: activate, hide, quit (also the end of the input) */
/* One line of DOpus; FALSE when its lines ended */
static gboolean input_line(GIOChannel *ch, GIOCondition cond)
{
	char *line = 0;
	gsize len;

	if (cond & G_IO_IN && g_io_channel_read_line(ch, &line, &len, 0, 0) == G_IO_STATUS_NORMAL && line)
	{
		while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
			line[--len] = 0;
		if (!strcmp(line, "activate"))
			gtk_window_present(GTK_WINDOW(dialog));
		else if (!strcmp(line, "hide"))
			gtk_widget_hide(dialog);
		else if (req.field_count && !strcmp(line, "accept-form"))
			gtk_dialog_response(GTK_DIALOG(dialog), req.okay);
		else if (g_str_has_prefix(line, "list-first "))
			append_list_row(line + strlen("list-first "), TRUE);
		else if (g_str_has_prefix(line, "list-append "))
			append_list_row(line + strlen("list-append "), FALSE);
		else if (g_str_has_prefix(line, "list-select "))
			select_list_row(line + strlen("list-select "));
		else if (req.progress && g_str_has_prefix(line, "progress-state "))
			show_progress_state(line + strlen("progress-state "));
		else if (req.clock && g_str_has_prefix(line, "clock-text "))
		{
			char decoded[256];
			if (chooser_decode(decoded, line + strlen("clock-text "), sizeof(decoded)))
			{
				char *text = to_utf8(decoded);
				gtk_label_set_text(GTK_LABEL(clock_label), text);
				g_free(text);
			}
		}
		else if (!strcmp(line, "quit"))
		{
			g_free(line);
			input_ended();
			return FALSE;
		}
		else if (req.keyfinder)
			finder_update(line);
		else if (req.console && g_str_has_prefix(line, "console-text "))
			dialog_console_write(line + strlen("console-text "), to_utf8);
		else if (req.panel.kind && g_str_has_prefix(line, "panel-"))
			dialog_panel_update(dialog, line, to_utf8);
		g_free(line);
		return TRUE;
	}
	g_free(line);
	input_ended();
	return FALSE;
}

/* The lines that are here already go in one turn, for a short while at
   most: a lister gets thousands of rows at once, and its window still has
   to draw and to answer the user between them */
static gboolean on_input(GIOChannel *ch, GIOCondition cond, gpointer data)
{
	gint64 end = g_get_monotonic_time() + 8000;

	(void)data;
	do
	{
		if (!input_line(ch, cond))
			return FALSE;
	} while ((g_io_channel_get_buffer_condition(ch) & G_IO_IN) && g_get_monotonic_time() < end);
	return TRUE;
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

/* The X window of the Intuition window this dialog belongs to, 0 for none */
unsigned long dialog_parent_window(GdkDisplay *display)
{
	if (!req.parent || !req.pid || !GDK_IS_X11_DISPLAY(display))
		return 0;
	Display *dpy = GDK_DISPLAY_XDISPLAY(display);
	Atom prop = XInternAtom(dpy, "_AXRT_WINDOW", True);

	return prop != None ? find_parent(dpy, DefaultRootWindow(dpy), prop, 0) : 0;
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

static gboolean center_progress_frame(GtkWidget *widget, GdkEvent *event, gpointer unused)
{
	(void)event;
	(void)unused;
	if (!gtk_widget_get_mapped(widget))
		return FALSE;

	GdkWindow *window = gtk_widget_get_window(widget);
	GdkMonitor *monitor = gdk_display_get_monitor_at_window(gtk_widget_get_display(widget), window);
	GdkRectangle frame, area;

	if (monitor)
	{
		gdk_monitor_get_geometry(monitor, &area);
		gdk_window_get_frame_extents(window, &frame);

		int x = area.x + (area.width - frame.width) / 2;
		int y = area.y + (area.height - frame.height) / 2;

		if (x != frame.x || y != frame.y)
			gtk_window_move(GTK_WINDOW(widget), x, y);
	}
	return FALSE;
}

/* Place the dialog before mapping it. */
static void place(GtkWidget *label)
{
	GdkDisplay *gd = gtk_widget_get_display(dialog);
	Window xid = 0;

	if (req.progress && req.progress_center)
	{
		// Center once before mapping, then account for the decorations and progress rows.
		gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER);
		g_signal_connect(dialog, "map-event", G_CALLBACK(center_progress_frame), NULL);
		g_signal_connect(dialog, "configure-event", G_CALLBACK(center_progress_frame), NULL);
		return;
	}

	gtk_widget_realize(dialog);
	xid = dialog_parent_window(gd);
	if (xid)
	{
		Display *dpy = GDK_DISPLAY_XDISPLAY(gd);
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
			if (req.progress)
			{
				int default_width;
				gtk_window_get_default_size(GTK_WINDOW(dialog), &default_width, NULL);
				width = MAX(width, default_width);
				// Reserve room for the progress details, which arrive after mapping.
				y += MAX(0, (a.height - 210) / 2);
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
	if (label)
		wrap_message(label, gdk_display_get_monitor_at_window(gd, gtk_widget_get_window(dialog)));
	if (req.progress)
	{
		GdkMonitor *monitor = gdk_display_get_primary_monitor(gd);
		if (!monitor)
			monitor = gdk_display_get_monitor(gd, 0);
		if (monitor)
		{
			GdkRectangle area;
			int width;
			gdk_monitor_get_workarea(monitor, &area);
			gtk_window_get_default_size(GTK_WINDOW(dialog), &width, NULL);
			gtk_window_move(
				GTK_WINDOW(dialog), area.x + MAX(0, area.width - width - 12), area.y + MAX(0, area.height - 226));
		}
	}
	else if (req.clock)
		gtk_window_move(GTK_WINDOW(dialog), req.clock_left, req.clock_top);
	else if (!xid)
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

/* GTK chooses from all names in the active theme before trying its parents.
   Return its chosen source; the host caches it as an icon.library PNG. */
static int theme_icon_file(int argc, char **argv)
{
	GtkIconInfo *icon;
	const char *file;

	if (argc < 4 || !gtk_init_check(NULL, NULL))
		return 1;
	icon = gtk_icon_theme_choose_icon(
		gtk_icon_theme_get_default(), (const gchar **)argv + 3, atoi(argv[2]), GTK_ICON_LOOKUP_FORCE_SIZE);
	if (!icon)
		return 1;
	file = gtk_icon_info_get_filename(icon);
	if (file && file[0] == '/')
		puts(file);
	g_object_unref(icon);
	return 0;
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
	gboolean accepted;

	if (!strcmp(text, applied_pattern_text))
	{
		gtk_style_context_remove_class(style, GTK_STYLE_CLASS_ERROR);
		return TRUE;
	}
	accepted = strlen(text) < sizeof(req.pattern) && filter_request("pattern", text);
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
			error = "Choose a file or directory with a shorter path and a name that matches the filter.";
		else if (folder && selection_folder && strcmp(folder, selection_folder))
			error = "Choose files from a single directory.";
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

/* The rows of a path list (its paths) or of a place list ("NAME:path"),
   when they changed or the form answers every field */
static void append_form_paths(GString *reply, const struct FormField *field, unsigned int index)
{
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
	GtkTreeIter row;
	GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
	gboolean updated;
	for (gboolean valid = gtk_tree_model_get_iter_first(model, &row); valid;
		 valid = gtk_tree_model_iter_next(model, &row))
	{
		char *path = NULL;
		if (field->kind == DIALOG_FIELD_PLACE_LIST)
		{
			char *name = NULL, *place = NULL;
			gtk_tree_model_get(model, &row, PLACE_NAME, &name, PLACE_PATH, &place, -1);
			path = g_strconcat(name, ":", place, NULL);
			g_free(name);
			g_free(place);
		}
		else
			gtk_tree_model_get(model, &row, 1, &path, -1);
		g_ptr_array_add(paths, path);
	}
	updated = paths->len != (field->choices ? field->choices->len : 0);
	for (unsigned int i = 0; !updated && i < paths->len; ++i)
		updated = strcmp(g_ptr_array_index(paths, i), g_ptr_array_index(field->choices, i)) != 0;
	if (updated || !req.form_changes_only)
	{
		char number[32], hex[CHOOSER_PATH_HEX];
		snprintf(number, sizeof(number), "%u", paths->len);
		chooser_encode(hex, number);
		g_string_append_printf(reply, "items %u %s\n", index, hex);
		for (unsigned int i = 0; i < paths->len; ++i)
		{
			chooser_encode(hex, g_ptr_array_index(paths, i));
			g_string_append_printf(reply, "item %u %s\n", index, hex);
		}
	}
	g_ptr_array_unref(paths);
}

static int rgba_value(const GdkRGBA *colour)
{
	return ((int)(colour->red * 255 + 0.5) << 16) | ((int)(colour->green * 255 + 0.5) << 8) |
		   (int)(colour->blue * 255 + 0.5);
}

static GdkRGBA value_rgba(int value)
{
	return (GdkRGBA){((value >> 16) & 255) / 255.0, ((value >> 8) & 255) / 255.0, (value & 255) / 255.0, 1.0};
}

static int chooser_value(GtkWidget *input)
{
	GdkRGBA colour;
	gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(input), &colour);
	return rgba_value(&colour);
}

/* The colour of a pen: its own, or the colour now in the field it follows
   once that field has changed (a user pen edited on the Palette page) */
static int pen_colour(unsigned int pen)
{
	int source = req.pens[pen].field;
	if (source)
	{
		const struct FormField *from = req.fields + source - 1;
		int now = chooser_value(from->input);
		if (now != from->number)
			return now;
	}
	return req.pens[pen].rgb;
}

/* The check box or list of choices with a 1-based index, NULL without one */
static GtkWidget *condition_input(int number)
{
	GtkWidget *input = number >= 1 && number <= (int)req.field_count ? req.fields[number - 1].input : NULL;
	return GTK_IS_TOGGLE_BUTTON(input) || GTK_IS_COMBO_BOX(input) ? input : NULL;
}

/* The condition of require_toggle: a check box is on, or a list of choices
   has any choice but its first; the opposite for a negative one */
static gboolean required_on(const struct FormField *field)
{
	GtkWidget *input = condition_input(abs(field->require_toggle));
	if (!input)
		return TRUE;
	gboolean on = GTK_IS_TOGGLE_BUTTON(input) ? gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(input))
											  : gtk_combo_box_get_active(GTK_COMBO_BOX(input)) > 0;
	return on == (field->require_toggle > 0);
}

/* The list of choices of unless_field has the choice without a use for the
   field */
static gboolean out_of_use(const struct FormField *field)
{
	GtkWidget *input = condition_input(field->unless_field);
	return GTK_IS_COMBO_BOX(input) && gtk_combo_box_get_active(GTK_COMBO_BOX(input)) ==
										  field->unless_choice - req.fields[field->unless_field - 1].minimum;
}

/* A colour field with a pen shows its own colour while its condition is met,
   else the colour of the pen its number field picks */
static void show_pen(struct FormField *field)
{
	int rgb = field->custom;
	if (!required_on(field))
	{
		int pen = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(req.fields[field->pen_field - 1].input));
		if (pen < 0 || (unsigned int)pen >= req.pen_count)
			return;
		rgb = pen_colour(pen);
	}
	GdkRGBA colour = value_rgba(rgb);
	gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(field->input), &colour);
}

static void on_pen_picked(GtkSpinButton *spin, gpointer field)
{
	(void)spin;
	show_pen(field);
}

static void on_pen_colour_set(GtkColorButton *button, gpointer data)
{
	struct FormField *field = data;
	field->custom = chooser_value(GTK_WIDGET(button));
}

static void on_pen_source_set(GtkColorButton *button, gpointer unused)
{
	(void)button;
	(void)unused;
	for (unsigned int i = 0; i < req.field_count; ++i)
		if (req.fields[i].pen_field)
			show_pen(req.fields + i);
}

/* Links the colour fields with a pen to their number fields and the pens
   that follow a colour field; drops links to fields of another kind */
static void link_pens(void)
{
	gboolean any = FALSE;

	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		struct FormField *field = req.fields + i;
		int number = field->pen_field;
		if (number && (field->kind != DIALOG_FIELD_COLOR || number < 1 || number > (int)req.field_count ||
					   req.fields[number - 1].kind != DIALOG_FIELD_NUMBER))
			field->pen_field = 0;
		any |= field->pen_field != 0;
	}
	if (!any)
		return;
	for (unsigned int pen = 0; pen < req.pen_count; ++pen)
	{
		int source = req.pens[pen].field;
		if (source && (source > (int)req.field_count || req.fields[source - 1].kind != DIALOG_FIELD_COLOR ||
					   req.fields[source - 1].pen_field))
			req.pens[pen].field = source = 0;
		if (source)
			g_signal_connect(req.fields[source - 1].input, "color-set", G_CALLBACK(on_pen_source_set), NULL);
	}

	GtkCssProvider *css = gtk_css_provider_new();
	gtk_css_provider_load_from_data(css, ".dopus-pen colorswatch:disabled { opacity: 1; }", -1, NULL);
	gtk_style_context_add_provider_for_screen(
		gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(css);
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		struct FormField *field = req.fields + i;
		if (!field->pen_field)
			continue;
		g_signal_connect(req.fields[field->pen_field - 1].input, "value-changed", G_CALLBACK(on_pen_picked), field);
		g_signal_connect(field->input, "color-set", G_CALLBACK(on_pen_colour_set), field);
		show_pen(field);
	}
}

/*********************************** Font fields ***********************************/

/* A font field chooses an outline font of AxRT among the fonts of Linux,
   as "<name>.font/<YSize>". The font of the desktop, which linuxfonts.py
   makes at each start, is LINUX_DESKTOP_FONT; another font is made in the
   font directory of the form (fontwriter_write()). */

static double screen_dpi(void)
{
	GdkScreen *screen = gdk_screen_get_default();
	double dpi = screen ? gdk_screen_get_resolution(screen) : -1;
	return dpi > 0 ? dpi : 96.0;
}

/* A Pango description in one form, to compare two */
static char *normal_description(const char *text)
{
	PangoFontDescription *font = pango_font_description_from_string(text);
	char *normal = pango_font_description_to_string(font);
	pango_font_description_free(font);
	return normal;
}

static char *desktop_description(void)
{
	char *name = NULL, *normal;
	g_object_get(gtk_settings_get_default(), "gtk-font-name", &name, NULL);
	normal = normal_description(name ? name : "Sans 10");
	g_free(name);
	return normal;
}

static char *font_file(const PangoFontDescription *font, int *face, int *fixed);

/* A size in points of em pixels at dpi: whole points when they make em */
static double em_points(int em, double dpi)
{
	double points = em * 72.0 / dpi, whole = floor(points + 0.5);
	return fontwriter_em(whole, dpi) == em ? whole : points;
}

/* The Pango description of the value of a font field: the font of the
   desktop, or the family and style of the name at the size that made the
   YSize (font_field_value()) */
static char *font_value_description(const char *value)
{
	char *name = to_utf8(value), *slash = strrchr(name, '/'), *description;
	int ysize = slash ? atoi(slash + 1) : 0;
	size_t length;

	if (slash)
		*slash = 0;
	length = strlen(name);
	if (!*name || !g_ascii_strcasecmp(name, LINUX_DESKTOP_FONT))
		description = desktop_description();
	else
	{
		PangoFontDescription *font;
		if (length > 5 && !g_ascii_strcasecmp(name + length - 5, ".font"))
			name[length - 5] = 0;
		font = pango_font_description_from_string(name);
		pango_font_description_unset_fields(font, PANGO_FONT_MASK_SIZE);
		if (ysize > 0)
		{
			char error[FONT_WRITER_ERROR];
			double dpi = screen_dpi();
			int face = 0, fixed = 0, em = -1;
			char *path = font_file(font, &face, &fixed);
			if (path)
				em = fontwriter_em_for(path, face, fixed, ysize, error, sizeof(error));
			pango_font_description_set_size(
				font, (gint)((em > 0 ? em_points(em, dpi) : ysize * 72.0 / dpi) * PANGO_SCALE + 0.5));
			g_free(path);
		}
		description = pango_font_description_to_string(font);
		pango_font_description_free(font);
	}
	g_free(name);
	return description;
}

/* The chooser offers outline fonts, the ones AxRT scales */
static gboolean outline_face(const PangoFontFamily *family, const PangoFontFace *face, gpointer data)
{
	int *sizes = NULL, count = 0;

	(void)family;
	(void)data;
	pango_font_face_list_sizes((PangoFontFace *)face, &sizes, &count);
	g_free(sizes);
	return count == 0;
}

/* The file of a Pango description that fontconfig matches, with its face
   and whether it is monospaced */
static char *font_file(const PangoFontDescription *font, int *face, int *fixed)
{
	static const int widths[] = {FC_WIDTH_ULTRACONDENSED,
								 FC_WIDTH_EXTRACONDENSED,
								 FC_WIDTH_CONDENSED,
								 FC_WIDTH_SEMICONDENSED,
								 FC_WIDTH_NORMAL,
								 FC_WIDTH_SEMIEXPANDED,
								 FC_WIDTH_EXPANDED,
								 FC_WIDTH_EXTRAEXPANDED,
								 FC_WIDTH_ULTRAEXPANDED};
	const char *family = pango_font_description_get_family(font);
	PangoStyle style = pango_font_description_get_style(font);
	PangoStretch stretch = pango_font_description_get_stretch(font);
	FcPattern *pattern = FcPatternCreate(), *match;
	FcResult result;
	FcChar8 *file;
	char *path = NULL;
	int spacing;

	if (!pattern)
		return NULL;
	FcPatternAddString(pattern, FC_FAMILY, (const FcChar8 *)(family && *family ? family : "Sans"));
	FcPatternAddInteger(pattern, FC_WEIGHT, FcWeightFromOpenType(pango_font_description_get_weight(font)));
	FcPatternAddInteger(pattern,
						FC_SLANT,
						style == PANGO_STYLE_ITALIC	   ? FC_SLANT_ITALIC
						: style == PANGO_STYLE_OBLIQUE ? FC_SLANT_OBLIQUE
													   : FC_SLANT_ROMAN);
	if ((unsigned int)stretch < G_N_ELEMENTS(widths))
		FcPatternAddInteger(pattern, FC_WIDTH, widths[stretch]);
	FcConfigSubstitute(NULL, pattern, FcMatchPattern);
	FcDefaultSubstitute(pattern);
	match = FcFontMatch(NULL, pattern, &result);
	FcPatternDestroy(pattern);
	if (!match)
		return NULL;
	if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch)
	{
		path = g_strdup((const char *)file);
		if (FcPatternGetInteger(match, FC_INDEX, 0, face) != FcResultMatch)
			*face = 0;
		*fixed = FcPatternGetInteger(match, FC_SPACING, 0, &spacing) == FcResultMatch && spacing == FC_MONO;
	}
	FcPatternDestroy(match);
	return path;
}

/* The family Fontconfig knows a font file by (g_free()), or NULL: AxRT draws
   the characters beyond the glyphs of the font in it */
static char *font_file_family(const char *path, int face)
{
	FcPattern *query;
	FcChar8 *found;
	char *family = NULL;
	int count;

	if ((query = FcFreeTypeQuery((const FcChar8 *)path, face, NULL, &count)))
	{
		if (FcPatternGetString(query, FC_FAMILY, 0, &found) == FcResultMatch)
			family = g_strdup((const char *)found);
		FcPatternDestroy(query);
	}
	return family;
}

/* The name of the font of AxRT made of a Pango description: its family and
   style in ASCII, without the characters of AmigaDOS paths; shorter than
   room bytes */
static char *font_name(const PangoFontDescription *font, size_t room)
{
	PangoFontDescription *style = pango_font_description_copy(font);
	char *text, *name;

	pango_font_description_unset_fields(style,
										PANGO_FONT_MASK_SIZE | PANGO_FONT_MASK_GRAVITY | PANGO_FONT_MASK_VARIATIONS);
	text = pango_font_description_to_string(style);
	name = g_str_to_ascii(text, "C");
	pango_font_description_free(style);
	g_free(text);
	for (char *p = name; *p; ++p)
		if (*p == '/' || *p == ':' || *p == '?' || (unsigned char)*p < ' ')
			*p = ' ';
	if (strlen(name) >= room)
		name[room - 1] = 0;
	return g_strstrip(name);
}

/* What a font field answers: NULL while it has the font it started with,
   and when no font of AxRT can be made of the one chosen */
static char *font_field_value(const struct FormField *field)
{
	char *chosen = gtk_font_chooser_get_font(GTK_FONT_CHOOSER(field->input));
	char *normal, *desktop, *path, *value = NULL, error[FONT_WRITER_ERROR] = "";
	PangoFontDescription *font;
	double points, dpi = screen_dpi();
	int face = 0, fixed = 0, ysize = -1;

	if (!chosen)
		return NULL;
	normal = normal_description(chosen);
	if (!strcmp(normal, field->font_description))
	{
		g_free(chosen);
		g_free(normal);
		return NULL;
	}
	font = pango_font_description_from_string(chosen);
	points = pango_font_description_get_size(font) / (double)PANGO_SCALE;
	if (pango_font_description_get_size_is_absolute(font))
		points = points * 72 / dpi;
	if (points <= 0)
		points = 10;
	desktop = desktop_description();
	if (!(path = font_file(font, &face, &fixed)))
		snprintf(error, sizeof(error), "fontconfig has no file for %s", chosen);
	else if (!strcmp(normal, desktop))
	{
		/* the font of the desktop follows the desktop at each start */
		ysize = fontwriter_ysize(path, face, fixed, fontwriter_em(points, dpi), error, sizeof(error));
		if (ysize > 0 && ysize < 256)
			value = g_strdup_printf(LINUX_DESKTOP_FONT "/%d", ysize);
	}
	else if (!req.font_dir)
		snprintf(error, sizeof(error), "no directory for the font %s", chosen);
	else
	{
		/* room for ".font/" and the YSize */
		char *name = font_name(font, (size_t)field->maximum - 8);
		char *family = font_file_family(path, face);
		ysize =
			*name ? fontwriter_write(
						req.font_dir, name, path, face, family, fixed, fontwriter_em(points, dpi), error, sizeof(error))
				  : -1;
		if (ysize > 0 && ysize < 256)
			value = g_strdup_printf("%s.font/%d", name, ysize);
		g_free(family);
		g_free(name);
	}
	if (!value)
		g_printerr("dopus-dialog: %s\n", *error ? error : "the font is too large");
	pango_font_description_free(font);
	g_free(path);
	g_free(desktop);
	g_free(normal);
	g_free(chosen);
	return value;
}

/* A new name of a disk (DIALOG_TEXT_DISK_LABEL), set through UDisks2 before
   the form answers: the form waits for UDisks2, which may ask for a password
   first, and stays up when the name cannot be set */
static struct
{
	struct FormField *field; /* the field whose name is being set */
	int response;			 /* the button that accepted the form */
	gboolean set;			 /* the name is set: answer */
} disk_label;

static void on_form_response(GtkDialog *widget, int response, gpointer unused);

static void disk_label_message(GtkMessageType type, const char *text, const char *detail)
{
	GtkWidget *message = gtk_message_dialog_new(
		GTK_WINDOW(dialog), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, type, GTK_BUTTONS_OK, "%s", text);

	gtk_window_set_title(GTK_WINDOW(message), "Volume name");
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(message), "%s", detail);
	gtk_dialog_set_default_response(GTK_DIALOG(message), GTK_RESPONSE_OK);
	gtk_dialog_run(GTK_DIALOG(message));
	gtk_widget_destroy(message);
}

static void disk_label_done(const char *error, gpointer data)
{
	struct FormField *field = disk_label.field;
	char *name = data;

	disk_label.field = NULL;
	gtk_widget_set_sensitive(dialog, TRUE);
	if (error)
	{
		disk_label_message(GTK_MESSAGE_ERROR, "The name could not be changed.", error);
		gtk_widget_grab_focus(field->input);
	}
	else
	{
		char *text = g_strdup_printf("The medium is now called \"%s\".", name);
		disk_label.set = TRUE;
		disk_label_message(
			GTK_MESSAGE_INFO, text, "Listers and the desktop show the new name once the medium is mounted again.");
		g_free(text);
		on_form_response(GTK_DIALOG(dialog), disk_label.response, NULL);
	}
	g_free(name);
}

/* What a field of a form answers now (form_answer()): its text or number
   in value, and whether that differs from what it started with; the
   strings to free with form_answer_free() */
struct FormAnswer
{
	const char *value;
	char number[32];
	gboolean changed;
	char *initial, *host_path, *font;
};

static void form_answer(struct FormField *field, struct FormAnswer *v)
{
	int selected = 0;

	*v = (struct FormAnswer){.value = v->number};
	switch (field->kind)
	{
	case DIALOG_FIELD_CHECK:
		selected = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(field->input));
		break;
	case DIALOG_FIELD_NUMBER:
		gtk_spin_button_update(GTK_SPIN_BUTTON(field->input));
		selected = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(field->input));
		break;
	case DIALOG_FIELD_COMBO:
		selected = field->minimum + gtk_combo_box_get_active(GTK_COMBO_BOX(field->input));
		break;
	case DIALOG_FIELD_METER:
	case DIALOG_FIELD_PIE:
	case DIALOG_FIELD_IMAGE:
	case DIALOG_FIELD_BUTTON:
		selected = field->number;
		break;
	case DIALOG_FIELD_COLOR:
		/* with a pen, the field may show the pen's colour instead of its own */
		selected = field->pen_field ? field->custom : chooser_value(field->input);
		break;
	case DIALOG_FIELD_LIST: {
		GtkTreeModel *model;
		GtkTreeIter row;
		GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(field->input));
		selected = field->minimum - 1;
		if (gtk_tree_selection_get_selected(selection, &model, &row))
		{
			GtkTreePath *path = gtk_tree_model_get_path(model, &row);
			selected = field->minimum + gtk_tree_path_get_indices(path)[0];
			gtk_tree_path_free(path);
		}
		break;
	}
	case DIALOG_FIELD_FONT:
		v->font = font_field_value(field);
		v->value = v->font ? v->font : field->text;
		break;
	case DIALOG_FIELD_TEXT:
	case DIALOG_FIELD_FILE:
	case DIALOG_FIELD_DIRECTORY:
		if (!GTK_IS_ENTRY(field->input))
		{
			v->value = field->text;
			break;
		}
		v->value = gtk_entry_get_text(GTK_ENTRY(field->input));
		v->initial = to_utf8(field->text);
		if (!strcmp(v->value, v->initial))
			v->value = field->text;
		else if ((field->kind == DIALOG_FIELD_FILE || field->kind == DIALOG_FIELD_DIRECTORY) && v->value[0] == '/')
		{
			v->host_path = g_strconcat("ROOT:", v->value + 1, NULL);
			v->value = v->host_path;
		}
		break;
	}
	if (dialog_field_is_text(field->kind))
		v->changed = strcmp(v->value, field->text) != 0;
	else
	{
		v->changed = selected != field->number;
		snprintf(v->number, sizeof(v->number), "%d", selected);
	}
}

static void form_answer_free(struct FormAnswer *v)
{
	g_free(v->initial);
	g_free(v->host_path);
	g_free(v->font);
}

static void on_form_response(GtkDialog *widget, int response, gpointer unused)
{
	(void)widget;
	(void)unused;
	// Waiting for UDisks2: the buttons are unavailable, and closing the
	// window waits too
	if (disk_label.field)
		return;
	if (response < 0 || response == req.form_cancel)
	{
		answer("code", 0);
		return;
	}

	GString *reply = g_string_new(NULL);
	char *label = NULL;
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		struct FormField *field = req.fields + i;
		char hex[CHOOSER_PATH_HEX];
		struct FormAnswer v;
		if (dialog_field_has_rows(field->kind))
		{
			append_form_paths(reply, field, i);
			continue;
		}

		form_answer(field, &v);
		const char *value = v.value;
		const gboolean changed = v.changed;
		if (req.form_changes_only && !changed)
		{
			form_answer_free(&v);
			continue;
		}
		const char *entry_error = NULL;
		if (!GTK_IS_ENTRY(field->input))
			;
		else if (dialog_field_is_text(field->kind) && strlen(value) > (size_t)field->maximum)
			entry_error = "The text is too long.";
		else if (field->text_options & DIALOG_TEXT_INTEGER)
		{
			char *end;
			long long numeric = g_ascii_strtoll(value, &end, 10);
			if (end == value || *end || numeric < G_MININT32 || numeric > G_MAXINT32)
				entry_error = "Enter a whole number between -2147483648 and 2147483647.";
		}
		else if ((field->text_options & DIALOG_TEXT_BASENAME) && changed && strpbrk(value, "/:"))
			entry_error = "Enter a name without '/' or ':'.";
		else if (field->disk_object && changed && !*value)
			entry_error = "Enter a name.";
		if (entry_error)
		{
			GtkWidget *parent = gtk_widget_get_parent(field->container);
			if (GTK_IS_NOTEBOOK(parent))
			{
				gtk_stack_set_visible_child(GTK_STACK(form_stack), parent);
				gtk_notebook_set_current_page(GTK_NOTEBOOK(parent),
											  gtk_notebook_page_num(GTK_NOTEBOOK(parent), field->container));
			}
			else
				gtk_stack_set_visible_child(GTK_STACK(form_stack), field->container);
			gtk_entry_set_icon_from_icon_name(
				GTK_ENTRY(field->input), GTK_ENTRY_ICON_SECONDARY, "dialog-error-symbolic");
			gtk_entry_set_icon_tooltip_text(GTK_ENTRY(field->input), GTK_ENTRY_ICON_SECONDARY, entry_error);
			gtk_widget_grab_focus(field->input);
			form_answer_free(&v);
			g_string_free(reply, TRUE);
			g_free(label);
			disk_label.field = NULL;
			return;
		}
		if (field->disk_object && changed && !disk_label.set && !disk_label.field)
		{
			disk_label.field = field;
			disk_label.response = response;
			label = g_strdup(value);
		}
		chooser_encode(hex, value);
		g_string_append_printf(reply, "field %u %s\n", i, hex);
		form_answer_free(&v);
	}
	if (disk_label.field)
	{
		// The answer after the new name: disk_label_done()
		g_string_free(reply, TRUE);
		gtk_widget_set_sensitive(dialog, FALSE);
		dialog_udisks_set_label(disk_label.field->disk_object, label, disk_label_done, label);
		return;
	}
	fputs(reply->str, stdout);
	g_string_free(reply, TRUE);
	answer("button", response);
}

/* A button in a form page (DIALOG_FIELD_BUTTON): "action <index> <hex>"
   with the values of its fields, each ending in a new line; the form stays */
static void form_button_clicked(GtkButton *button, gpointer data)
{
	struct FormField *field = data;
	GString *values = g_string_new(NULL);

	(void)button;
	for (unsigned int i = 0; i < G_N_ELEMENTS(field->action_fields); ++i)
	{
		int source = field->action_fields[i];
		if (source < 1 || source > (int)req.field_count || dialog_field_has_rows(req.fields[source - 1].kind))
			continue;
		struct FormAnswer v;
		form_answer(req.fields + source - 1, &v);
		g_string_append(values, v.value);
		g_string_append_c(values, '\n');
		form_answer_free(&v);
	}
	if (values->len < CHOOSER_PATH_BYTES)
	{
		char hex[CHOOSER_PATH_HEX];
		chooser_encode(hex, values->str);
		printf("action %u %s\n", (unsigned int)(field - req.fields), hex);
		fflush(stdout);
	}
	g_string_free(values, TRUE);
}

/* A code of the menu of a text field (DIALOG_TEXT_CODES) at its cursor */
static void insert_form_code(GtkMenuItem *item, gpointer entry)
{
	const char *code = g_object_get_data(G_OBJECT(item), "code");
	int position;

	gtk_editable_delete_selection(GTK_EDITABLE(entry));
	position = gtk_editable_get_position(GTK_EDITABLE(entry));
	gtk_editable_insert_text(GTK_EDITABLE(entry), code, -1, &position);
	gtk_entry_grab_focus_without_selecting(GTK_ENTRY(entry));
	gtk_editable_set_position(GTK_EDITABLE(entry), position);
}

/* The menu button of a text field with codes: an entry for each choice,
   "<code>\t<what it shows>", which puts the code in */
static GtkWidget *form_codes_button(struct FormField *field, const char *name)
{
	GtkWidget *menu = gtk_menu_new(), *button = gtk_menu_button_new();
	char *accessible = g_strdup_printf("Codes for %s", name);

	for (unsigned int i = 0; field->choices && i < field->choices->len; ++i)
	{
		char *choice = to_utf8(g_ptr_array_index(field->choices, i));
		size_t length = strcspn(choice, "\t");
		char *text =
			choice[length] ? g_strdup_printf("%.*s    %s", (int)length, choice, choice + length + 1) : g_strdup(choice);
		GtkWidget *item = gtk_menu_item_new_with_label(text);
		g_object_set_data_full(G_OBJECT(item), "code", g_strndup(choice, length), g_free);
		g_signal_connect(item, "activate", G_CALLBACK(insert_form_code), field->input);
		gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
		g_free(text);
		g_free(choice);
	}
	gtk_widget_show_all(menu);
	gtk_button_set_label(GTK_BUTTON(button), "Codes");
	gtk_menu_button_set_popup(GTK_MENU_BUTTON(button), menu);
	atk_object_set_name(gtk_widget_get_accessible(button), accessible);
	g_free(accessible);
	return button;
}

static GtkWidget *form_button(struct FormField *field, const char *name)
{
	char *text = to_utf8(field->text);
	GtkWidget *button = gtk_button_new_with_mnemonic(text);

	atk_object_set_name(gtk_widget_get_accessible(button), name);
	gtk_widget_set_halign(button, GTK_ALIGN_START);
	g_signal_connect(button, "clicked", G_CALLBACK(form_button_clicked), field);
	g_free(text);
	return button;
}

static gboolean set_form_path(struct FormField *field, GtkEntry *entry, const char *path, gboolean folder)
{
	if (!path || !chooser_path_fits(path, field->maximum + 1, folder) || !g_utf8_validate(path, -1, NULL))
		return FALSE;
	char *location = g_strdup_printf("ROOT:%s%s", path + 1, folder && !g_str_has_suffix(path, "/") ? "/" : "");
	gtk_entry_set_text(entry, location);
	g_free(location);
	return TRUE;
}

static void accept_changed_form_path(GtkEntry *entry, gpointer data)
{
	struct FormField *field = data;
	char *initial = to_utf8(field->text);
	gboolean changed = g_ascii_strcasecmp(gtk_entry_get_text(entry), initial) != 0;
	g_free(initial);
	if (changed && req.okay >= 0)
		gtk_dialog_response(GTK_DIALOG(dialog), req.okay);
}

gboolean dialog_request_drop(GtkWidget *entry, GdkDragContext *drag, gint x, gint y, guint time, gpointer unused)
{
	(void)x;
	(void)y;
	(void)unused;
	GdkAtom target = gtk_drag_dest_find_target(entry, drag, NULL);
	if (target == GDK_NONE)
		return FALSE;
	gtk_drag_get_data(entry, drag, target, time);
	return TRUE;
}

static void drop_form_path(GtkWidget *entry,
						   GdkDragContext *drag,
						   gint x,
						   gint y,
						   GtkSelectionData *selection,
						   guint info,
						   guint time,
						   gpointer data)
{
	(void)x;
	(void)y;
	(void)info;
	struct FormField *field = data;
	gboolean folder = field->kind == DIALOG_FIELD_DIRECTORY;
	gchar **uris = gtk_selection_data_get_uris(selection);
	char *host = NULL;
	char *path = uris && uris[0] ? g_filename_from_uri(uris[0], &host, NULL) : NULL;
	if (host && g_ascii_strcasecmp(host, "localhost"))
		g_clear_pointer(&path, g_free);
	if (folder && path && !g_file_test(path, G_FILE_TEST_IS_DIR))
	{
		char *parent = g_path_get_dirname(path);
		g_free(path);
		path = parent;
	}
	gboolean accepted = set_form_path(field, GTK_ENTRY(entry), path, folder);
	gtk_drag_finish(drag, accepted, FALSE, time);
	g_free(path);
	g_free(host);
	g_strfreev(uris);
}

static void browse_form_path(GtkButton *button, gpointer user_data)
{
	(void)button;
	struct FormField *field = user_data;
	GtkEntry *entry = GTK_ENTRY(field->entry ? field->entry : field->input);
	gboolean folder = field->kind == DIALOG_FIELD_DIRECTORY || field->kind == DIALOG_FIELD_PATH_LIST;
	gboolean save = field->kind == DIALOG_FIELD_FILE && (field->text_options & DIALOG_TEXT_SAVE_FILE);
	GtkFileChooserAction action = GTK_FILE_CHOOSER_ACTION_OPEN;
	if (folder)
		action = GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER;
	else if (save)
		action = GTK_FILE_CHOOSER_ACTION_SAVE;
	GtkWidget *picker = gtk_file_chooser_dialog_new(folder ? "Choose a directory"
													: save ? "Save a file"
														   : "Choose a file",
													GTK_WINDOW(dialog),
													action,
													"_Cancel",
													GTK_RESPONSE_CANCEL,
													save ? "_Save" : "_Select",
													GTK_RESPONSE_ACCEPT,
													NULL);
	const char *current = gtk_entry_get_text(entry);
	GtkFileChooser *chooser = GTK_FILE_CHOOSER(picker);
	gtk_file_chooser_set_do_overwrite_confirmation(chooser,
												   save && !(field->text_options & DIALOG_TEXT_CONFIRM_IN_CALLER));
	if (g_str_has_prefix(current, "ROOT:") || (save && g_path_is_absolute(current)))
	{
		char *path = g_path_is_absolute(current) ? g_strdup(current) : g_strconcat("/", current + 5, NULL);
		if (save && g_file_test(path, G_FILE_TEST_IS_DIR))
			gtk_file_chooser_set_current_folder(chooser, path);
		else if (save)
		{
			char *dir = g_path_get_dirname(path);
			char *name = g_path_get_basename(path);
			gtk_file_chooser_set_current_folder(chooser, dir);
			gtk_file_chooser_set_current_name(chooser, name);
			g_free(name);
			g_free(dir);
		}
		else
			gtk_file_chooser_set_filename(chooser, path);
		g_free(path);
	}
	gboolean selected = FALSE;
	if (run_nested(GTK_DIALOG(picker)) == GTK_RESPONSE_ACCEPT)
	{
		char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(picker));
		selected = set_form_path(field, entry, path, folder);
		if (!selected)
		{
			GtkWidget *error = gtk_message_dialog_new(GTK_WINDOW(picker),
													  GTK_DIALOG_MODAL,
													  GTK_MESSAGE_ERROR,
													  GTK_BUTTONS_CLOSE,
													  "Choose a shorter path in UTF-8 with no colon.");
			run_nested(GTK_DIALOG(error));
			gtk_widget_destroy(error);
		}
		g_free(path);
	}
	gtk_widget_destroy(picker);
	if (selected && (field->text_options & DIALOG_TEXT_ACCEPT_PATH))
		accept_changed_form_path(entry, field);
}

static void on_list_row_activated(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *column, gpointer unused)
{
	(void)view;
	(void)path;
	(void)column;
	(void)unused;
	if (req.okay >= 0)
		gtk_dialog_response(GTK_DIALOG(dialog), req.okay);
}

/* The key a GTK label marks with an underscore before it, in lower case; 0
   when it marks none (two underscores show one) */
static gunichar marked_key(const char *label)
{
	for (const char *p = label; *p; p++)
	{
		if (*p == '_' && p[1] == '_')
			p++;
		else if (*p == '_' && p[1])
			return g_unichar_tolower(g_utf8_get_char(p + 1));
	}
	return 0;
}

/* The label without the underscore of its key */
static char *unmarked(const char *label)
{
	GString *out = g_string_new(0);
	gboolean dropped = FALSE;

	for (const char *p = label; *p; p++)
	{
		if (*p == '_' && p[1] == '_')
			g_string_append_c(out, *p++);
		else if (*p == '_' && p[1] && !dropped)
		{
			dropped = TRUE;
			continue;
		}
		g_string_append_c(out, *p);
	}
	return g_string_free(out, FALSE);
}

/* The keys of the buttons of a form. GTK presses a button on Alt and its key
   only when no other widget of the window has that key; otherwise it moves
   the focus between them. So a key goes from a button when an earlier button
   has it, and from the labels of the fields when any button has it */
static gunichar form_keys[MAX_BUTTONS];

static void take_form_keys(void)
{
	for (int i = 0; i < req.count; i++)
	{
		char *caption = to_utf8(req.labels[i]);

		form_keys[i] = marked_key(caption);
		for (int prior = 0; prior < i && form_keys[i]; prior++)
			if (form_keys[prior] == form_keys[i])
				form_keys[i] = 0;
		g_free(caption);
	}
}

/* A label for a widget of the form (button: its position, -1 for a field),
   without its key when a button has that key */
static char *form_caption(const char *label, int button)
{
	gunichar key = marked_key(label);

	for (int i = 0; key && i < req.count; i++)
		if (i != button && form_keys[i] == key)
			return unmarked(label);
	return g_strdup(label);
}

#define FORM_LIST_COLUMNS 4

/* A list field with tabs in its label has columns: the label names them,
   tab by tab, and each row has its texts in the same order. Without tabs
   the list has one column and no header. */
static void add_form_list(struct FormField *field, GtkGrid *grid, int row)
{
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	char **headers = strchr(field->label, '\t') ? g_strsplit(field->label, "\t", FORM_LIST_COLUMNS) : NULL;
	int columns = headers ? (int)g_strv_length(headers) : 1;
	GType types[FORM_LIST_COLUMNS] = {G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING};
	GtkListStore *items = gtk_list_store_newv(columns, types);

	for (unsigned int i = 0; i < field->choices->len; ++i)
	{
		GtkTreeIter entry;
		char *text = to_utf8(g_ptr_array_index(field->choices, i));
		char **cells = g_strsplit(text, "\t", columns);

		gtk_list_store_append(items, &entry);
		for (int c = 0; c < columns && cells[c]; ++c)
			gtk_list_store_set(items, &entry, c, cells[c], -1);
		g_strfreev(cells);
		g_free(text);
	}
	field->input = gtk_tree_view_new_with_model(GTK_TREE_MODEL(items));
	g_object_unref(items);
	for (int c = 0; c < columns; ++c)
	{
		GtkCellRenderer *renderer = gtk_cell_renderer_text_new();
		char *title = headers ? to_utf8(headers[c]) : NULL;
		GtkTreeViewColumn *column;

		gtk_cell_renderer_text_set_fixed_height_from_font(GTK_CELL_RENDERER_TEXT(renderer), 1);
		column = gtk_tree_view_column_new_with_attributes(title, renderer, "text", c, NULL);
		gtk_tree_view_column_set_resizable(column, headers != NULL);
		gtk_tree_view_column_set_expand(column, c == columns - 1);
		gtk_tree_view_append_column(GTK_TREE_VIEW(field->input), column);
		g_free(title);
	}
	g_strfreev(headers);
	gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(field->input), columns > 1);
	gtk_tree_view_set_search_column(GTK_TREE_VIEW(field->input), columns - 1);
	if (field->number >= field->minimum && field->number <= field->maximum)
	{
		GtkTreePath *path = gtk_tree_path_new_from_indices(field->number - field->minimum, -1);
		gtk_tree_view_set_cursor(GTK_TREE_VIEW(field->input), path, NULL, FALSE);
		gtk_tree_path_free(path);
	}
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 240);
	gtk_container_add(GTK_CONTAINER(scroll), field->input);
	gtk_grid_attach(grid, scroll, 0, row, 2, 1);
	g_signal_connect(field->input, "row-activated", G_CALLBACK(on_list_row_activated), NULL);
}

static void insert_path(GtkListStore *store, const char *path)
{
	GtkTreeIter row;
	char *display = to_utf8(path);
	gtk_list_store_insert_with_values(store, &row, -1, 0, display, 1, path, -1);
	g_free(display);
}

static void add_path_row(GtkWidget *widget, gpointer user_data)
{
	(void)widget;
	struct FormField *field = user_data;
	GtkEntry *entry = GTK_ENTRY(field->entry);
	const char *text = gtk_entry_get_text(entry);
	char *path = text[0] == '/' ? g_strconcat("ROOT:", text + 1, NULL) : g_strdup(text);
	if (*path && strlen(path) <= (size_t)field->maximum)
	{
		GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
		insert_path(GTK_LIST_STORE(model), path);
		gtk_entry_set_text(entry, "");
	}
	g_free(path);
}

static void remove_path_row(GtkButton *button, gpointer user_data)
{
	(void)button;
	struct FormField *field = user_data;
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(field->input));
	GtkTreeModel *model;
	GtkTreeIter row;
	if (gtk_tree_selection_get_selected(selection, &model, &row))
		gtk_list_store_remove(GTK_LIST_STORE(model), &row);
}

static void add_path_editor(struct FormField *field, GtkGrid *grid, int row)
{
	GtkWidget *editor = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkListStore *paths = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
	char *add_label = form_caption("_Add", -1), *remove_label = form_caption("_Remove", -1);
	GtkWidget *add = gtk_button_new_with_mnemonic(add_label);
	GtkWidget *remove = gtk_button_new_with_mnemonic(remove_label);
	GtkCellRenderer *renderer = gtk_cell_renderer_text_new();

	g_free(add_label);
	g_free(remove_label);

	if (field->choices)
		for (unsigned int i = 0; i < field->choices->len; ++i)
			insert_path(paths, g_ptr_array_index(field->choices, i));
	field->input = gtk_tree_view_new_with_model(GTK_TREE_MODEL(paths));
	g_object_unref(paths);
	gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(field->input), -1, NULL, renderer, "text", 0, NULL);
	gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(field->input), FALSE);
	gtk_tree_view_set_reorderable(GTK_TREE_VIEW(field->input), TRUE);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 210);
	gtk_container_add(GTK_CONTAINER(scroll), field->input);
	gtk_box_pack_start(GTK_BOX(editor), scroll, TRUE, TRUE, 0);
	field->entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(field->entry), "Add a directory");
	atk_object_set_name(gtk_widget_get_accessible(field->entry), "Add a directory");
	field->browse = gtk_button_new_with_label("Browse...");
	gtk_box_pack_start(GTK_BOX(actions), field->entry, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(actions), field->browse, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(actions), add, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(actions), remove, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(editor), actions, FALSE, FALSE, 0);
	gtk_widget_set_hexpand(editor, TRUE);
	gtk_grid_attach(grid, editor, 0, row, 2, 1);
	g_signal_connect(field->browse, "clicked", G_CALLBACK(browse_form_path), field);
	g_signal_connect(field->entry, "activate", G_CALLBACK(add_path_row), field);
	g_signal_connect(add, "clicked", G_CALLBACK(add_path_row), field);
	g_signal_connect(remove, "clicked", G_CALLBACK(remove_path_row), field);
}

/* The directory of HOME:, which the runtime takes from the passwd entry of
   the user, not from $HOME */
static const char *place_home(void)
{
	static char *home;

	if (!home)
	{
		struct passwd *entry = getpwuid(getuid());
		home = g_canonicalize_filename(
			entry && entry->pw_dir && entry->pw_dir[0] == '/' ? entry->pw_dir : g_get_home_dir(), "/");
	}
	return home;
}

/* A place's directory as Linux shows it: HOME: and ROOT: become the home
   directory and /, another AmigaDOS path stays */
static char *place_shown(const char *path)
{
	char *text = to_utf8(path), *shown;

	if (!g_ascii_strncasecmp(text, "ROOT:", 5))
		shown = g_strconcat("/", text + 5, NULL);
	else if (!g_ascii_strncasecmp(text, "HOME:", 5))
		shown = text[5] ? g_build_filename(place_home(), text + 5, NULL) : g_strdup(place_home());
	else
		return text;
	g_free(text);
	return shown;
}

/* The AmigaDOS path of a directory typed or chosen: HOME: for the home
   directory and what is in it, ROOT: for another absolute path; an AmigaDOS
   path (with a colon after its device) stays. A Linux path loses "." and
   ".." and repeated slashes first: AmigaDOS reads "//" as the parent. A
   colon in a name stays (DOpus gives it to AmigaDOS as U+F03A). NULL when
   it is none of them, has a control character or is too long. */
static char *place_path(const struct FormField *field, const char *text)
{
	const char *home = place_home();
	size_t home_length = strlen(home);
	char *trimmed = g_strstrip(g_strdup(text)), *linux_path = NULL, *path = NULL;

	if (trimmed[0] == '~' && (!trimmed[1] || trimmed[1] == '/'))
		linux_path = g_strconcat(home, "/", trimmed + 1, NULL);
	else if (trimmed[0] == '/')
		linux_path = g_strdup(trimmed);
	if (linux_path)
	{
		char *clean = g_canonicalize_filename(linux_path, "/");
		const char *rest = clean;

		while (rest[0] == '/' && rest[1] == '/')
			++rest;
		if (home_length > 1 && !strncmp(rest, home, home_length) && (!rest[home_length] || rest[home_length] == '/'))
			path = g_strconcat("HOME:", rest[home_length] ? rest + home_length + 1 : "", NULL);
		else
			path = g_strconcat("ROOT:", rest + 1, NULL);
		g_free(clean);
		g_free(linux_path);
	}
	else if (trimmed[0] != ':' && strchr(trimmed, ':'))
	{
		size_t length = strlen(trimmed);

		while (length > 1 && trimmed[length - 1] == '/')
			trimmed[--length] = 0;
		path = g_strdup(trimmed);
	}
	g_free(trimmed);
	if (path)
	{
		gboolean valid = strlen(path) <= (size_t)field->maximum;
		for (const char *c = path; valid && *c; ++c)
			valid = (unsigned char)*c >= ' ';
		if (!valid)
		{
			g_free(path);
			path = NULL;
		}
	}
	return path;
}

/* May an entry of the list have this name and this directory? A name the
   DOS list holds (field->reserved: a device, a volume or an assign of the
   runtime) only with its own path "NAME:", as HOME with HOME:. The device
   list shows no other place of such a name. */
static gboolean place_allowed(const struct FormField *field, const char *name, const char *path)
{
	gboolean allowed = TRUE;

	for (unsigned int i = 0; allowed && field->reserved && i < field->reserved->len; ++i)
	{
		char *reserved = to_utf8(g_ptr_array_index(field->reserved, i));
		if (!g_ascii_strcasecmp(reserved, name))
		{
			char *own = g_strconcat(name, ":", NULL), *shown_path = to_utf8(path);
			allowed = !g_ascii_strcasecmp(shown_path, own);
			g_free(own);
			g_free(shown_path);
		}
		g_free(reserved);
	}
	return allowed;
}

/* Is no row but self (NULL: none) named so? Names of assigns do not differ
   in case. */
static gboolean place_name_free(GtkTreeModel *model, const char *name, GtkTreeIter *self)
{
	GtkTreePath *own = self ? gtk_tree_model_get_path(model, self) : NULL;
	gboolean free_name = TRUE;
	GtkTreeIter row;

	for (gboolean valid = gtk_tree_model_get_iter_first(model, &row); free_name && valid;
		 valid = gtk_tree_model_iter_next(model, &row))
	{
		GtkTreePath *path = gtk_tree_model_get_path(model, &row);
		char *other = NULL;

		if (!own || gtk_tree_path_compare(path, own))
		{
			gtk_tree_model_get(model, &row, PLACE_NAME, &other, -1);
			free_name = g_ascii_strcasecmp(other, name) != 0;
			g_free(other);
		}
		gtk_tree_path_free(path);
	}
	if (own)
		gtk_tree_path_free(own);
	return free_name;
}

static void insert_place(GtkListStore *store, const char *name, const char *path, GtkTreeIter *row)
{
	char *shown_name = to_utf8(name), *shown = place_shown(path);
	gtk_list_store_insert_with_values(store, row, -1, PLACE_NAME, shown_name, PLACE_SHOWN, shown, PLACE_PATH, path, -1);
	g_free(shown_name);
	g_free(shown);
}

/* The rows of a place list from "NAME:path" lines */
static void fill_places(struct FormField *field, GPtrArray *rows)
{
	GtkListStore *store = GTK_LIST_STORE(gtk_tree_view_get_model(GTK_TREE_VIEW(field->input)));

	gtk_list_store_clear(store);
	for (unsigned int i = 0; rows && i < rows->len; ++i)
	{
		const char *line = g_ptr_array_index(rows, i), *colon = strchr(line, ':');
		char *name = g_strndup(line, colon - line);
		GtkTreeIter row;
		insert_place(store, name, colon + 1, &row);
		g_free(name);
	}
}

static void select_place(struct FormField *field, GtkTreeIter *row)
{
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
	GtkTreePath *path = gtk_tree_model_get_path(model, row);
	gtk_tree_view_set_cursor(GTK_TREE_VIEW(field->input), path, NULL, FALSE);
	gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(field->input), path, NULL, FALSE, 0, 0);
	gtk_tree_path_free(path);
}

/* Add: the name and the directory of the entries; without a name, the name
   of the directory */
static void add_place_row(GtkWidget *widget, gpointer user_data)
{
	(void)widget;
	struct FormField *field = user_data;
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
	char *path = place_path(field, gtk_entry_get_text(GTK_ENTRY(field->dir_entry)));
	char *name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(field->entry))));

	if (path && !*name)
	{
		char *shown = place_shown(path);
		g_free(name);
		name = g_path_get_basename(shown);
		g_free(shown);
	}
	if (path && place_name_valid(field, name, strlen(name)) && place_name_free(model, name, NULL) &&
		place_allowed(field, name, path) && gtk_tree_model_iter_n_children(model, NULL) < DIALOG_PLACE_ROWS_MAX)
	{
		GtkTreeIter row;
		insert_place(GTK_LIST_STORE(model), name, path, &row);
		select_place(field, &row);
		gtk_entry_set_text(GTK_ENTRY(field->entry), "");
		gtk_entry_set_text(GTK_ENTRY(field->dir_entry), "");
		gtk_widget_grab_focus(field->entry);
	}
	else
		gtk_widget_error_bell(field->input);
	g_free(name);
	g_free(path);
}

/* Enter in the name: on to the directory, or Add when it is there */
static void place_name_activated(GtkEntry *entry, gpointer user_data)
{
	struct FormField *field = user_data;
	if (*gtk_entry_get_text(GTK_ENTRY(field->dir_entry)))
		add_place_row(GTK_WIDGET(entry), field);
	else
		gtk_widget_grab_focus(field->dir_entry);
}

static void move_place_row(GtkButton *button, gpointer user_data)
{
	struct FormField *field = user_data;
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(field->input));
	gboolean up = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "up"));
	GtkTreeModel *model;
	GtkTreeIter row, other;

	if (!gtk_tree_selection_get_selected(selection, &model, &row))
		return;
	other = row;
	if (up ? gtk_tree_model_iter_previous(model, &other) : gtk_tree_model_iter_next(model, &other))
	{
		if (up)
			gtk_list_store_move_before(GTK_LIST_STORE(model), &row, &other);
		else
			gtk_list_store_move_after(GTK_LIST_STORE(model), &row, &other);
		select_place(field, &row);
	}
}

static void default_places(GtkButton *button, gpointer user_data)
{
	(void)button;
	struct FormField *field = user_data;
	fill_places(field, field->defaults);
}

static void browse_place(GtkButton *button, gpointer user_data)
{
	(void)button;
	struct FormField *field = user_data;
	GtkWidget *picker = gtk_file_chooser_dialog_new("Choose a directory",
													GTK_WINDOW(dialog),
													GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
													"_Cancel",
													GTK_RESPONSE_CANCEL,
													"_Select",
													GTK_RESPONSE_ACCEPT,
													NULL);
	const char *current = gtk_entry_get_text(GTK_ENTRY(field->dir_entry));

	if (current[0] == '/')
		gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(picker), current);
	if (run_nested(GTK_DIALOG(picker)) == GTK_RESPONSE_ACCEPT)
	{
		char *chosen = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(picker));
		char *path = chosen && g_utf8_validate(chosen, -1, NULL) ? place_path(field, chosen) : NULL;
		if (path)
			gtk_entry_set_text(GTK_ENTRY(field->dir_entry), chosen);
		else
		{
			GtkWidget *error = gtk_message_dialog_new(GTK_WINDOW(picker),
													  GTK_DIALOG_MODAL,
													  GTK_MESSAGE_ERROR,
													  GTK_BUTTONS_CLOSE,
													  "Choose a shorter path in UTF-8 with no colon.");
			run_nested(GTK_DIALOG(error));
			gtk_widget_destroy(error);
		}
		g_free(path);
		g_free(chosen);
	}
	gtk_widget_destroy(picker);
}

static void edit_place_name(GtkCellRendererText *cell, char *row_path, char *text, gpointer user_data)
{
	(void)cell;
	struct FormField *field = user_data;
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
	GtkTreeIter row;
	char *path = NULL;

	if (!gtk_tree_model_get_iter_from_string(model, &row, row_path))
		return;
	gtk_tree_model_get(model, &row, PLACE_PATH, &path, -1);
	if (place_name_valid(field, text, strlen(text)) && place_name_free(model, text, &row) &&
		place_allowed(field, text, path))
		gtk_list_store_set(GTK_LIST_STORE(model), &row, PLACE_NAME, text, -1);
	else
		gtk_widget_error_bell(field->input);
	g_free(path);
}

static void edit_place_directory(GtkCellRendererText *cell, char *row_path, char *text, gpointer user_data)
{
	(void)cell;
	struct FormField *field = user_data;
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(field->input));
	GtkTreeIter row;
	char *shown = NULL, *name = NULL, *path;

	if (!gtk_tree_model_get_iter_from_string(model, &row, row_path))
		return;
	gtk_tree_model_get(model, &row, PLACE_SHOWN, &shown, PLACE_NAME, &name, -1);
	if (strcmp(shown, text))
	{
		path = place_path(field, text);
		if (path && place_allowed(field, name, path))
		{
			g_free(shown);
			shown = place_shown(path);
			gtk_list_store_set(GTK_LIST_STORE(model), &row, PLACE_SHOWN, shown, PLACE_PATH, path, -1);
		}
		else
			gtk_widget_error_bell(field->input);
		g_free(path);
	}
	g_free(shown);
	g_free(name);
}

/* A button of the place list, in that box (NULL: placed by the caller) */
static GtkWidget *place_button(struct FormField *field, GtkWidget *box, const char *label, GCallback action)
{
	char *caption = form_caption(label, -1);
	GtkWidget *button = gtk_button_new_with_mnemonic(caption);
	g_free(caption);
	if (box)
		gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
	g_signal_connect(button, "clicked", action, field);
	return button;
}

/* An entry with its label (with its key) in a row of the grid */
static GtkWidget *place_entry(GtkWidget *grid, int row, int width, const char *label, const char *name)
{
	char *caption = form_caption(label, -1);
	GtkWidget *title = gtk_label_new_with_mnemonic(caption), *entry = gtk_entry_new();
	g_free(caption);
	gtk_label_set_mnemonic_widget(GTK_LABEL(title), entry);
	gtk_label_set_xalign(GTK_LABEL(title), 0);
	atk_object_set_name(gtk_widget_get_accessible(entry), name);
	gtk_widget_set_hexpand(entry, TRUE);
	gtk_grid_attach(GTK_GRID(grid), title, 0, row, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), entry, 1, row, width, 1);
	return entry;
}

/* Place list: the assigns and their directories, editable in their rows,
   reordered by dragging or the move buttons. The label above the list,
   with its key, leads into the list; the buttons stand beside it, the name
   and the directory to add below. */
static void add_place_editor(struct FormField *field, GtkGrid *grid, int row)
{
	GtkWidget *editor = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	GtkWidget *list = gtk_grid_new(), *entries = gtk_grid_new();
	GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkListStore *places = gtk_list_store_new(PLACE_COLUMNS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
	GtkCellRenderer *name = gtk_cell_renderer_text_new(), *directory = gtk_cell_renderer_text_new();
	GtkTreeViewColumn *column;

	field->input = gtk_tree_view_new_with_model(GTK_TREE_MODEL(places));
	g_object_unref(places);
	if (*field->label)
	{
		char *text = to_utf8(field->label), *caption = form_caption(text, -1);
		GtkWidget *label = gtk_label_new_with_mnemonic(caption);
		g_free(text);
		g_free(caption);
		gtk_label_set_mnemonic_widget(GTK_LABEL(label), field->input);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(label), 50);
		gtk_box_pack_start(GTK_BOX(editor), label, FALSE, FALSE, 0);
	}
	fill_places(field, field->choices);
	g_object_set(name, "editable", TRUE, NULL);
	g_object_set(directory, "editable", TRUE, "ellipsize", PANGO_ELLIPSIZE_MIDDLE, NULL);
	column = gtk_tree_view_column_new_with_attributes("Name", name, "text", PLACE_NAME, NULL);
	gtk_tree_view_column_set_resizable(column, TRUE);
	gtk_tree_view_append_column(GTK_TREE_VIEW(field->input), column);
	column = gtk_tree_view_column_new_with_attributes("Directory", directory, "text", PLACE_SHOWN, NULL);
	gtk_tree_view_column_set_expand(column, TRUE);
	gtk_tree_view_append_column(GTK_TREE_VIEW(field->input), column);
	gtk_tree_view_set_reorderable(GTK_TREE_VIEW(field->input), TRUE);
	g_signal_connect(name, "edited", G_CALLBACK(edit_place_name), field);
	g_signal_connect(directory, "edited", G_CALLBACK(edit_place_directory), field);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 190);
	gtk_container_add(GTK_CONTAINER(scroll), field->input);
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_grid_set_column_spacing(GTK_GRID(list), 8);
	gtk_grid_attach(GTK_GRID(list), scroll, 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(list), actions, 1, 0, 1, 1);
	place_button(field, actions, "_Add", G_CALLBACK(add_place_row));
	place_button(field, actions, "_Remove", G_CALLBACK(remove_path_row));
	g_object_set_data(
		G_OBJECT(place_button(field, actions, "Mo_ve up", G_CALLBACK(move_place_row))), "up", GINT_TO_POINTER(TRUE));
	place_button(field, actions, "Move do_wn", G_CALLBACK(move_place_row));
	gtk_widget_set_sensitive(place_button(field, actions, "_Defaults", G_CALLBACK(default_places)),
							 field->defaults && field->defaults->len);
	gtk_box_pack_start(GTK_BOX(editor), list, TRUE, TRUE, 0);

	gtk_grid_set_column_spacing(GTK_GRID(entries), 8);
	gtk_grid_set_row_spacing(GTK_GRID(entries), 6);
	field->entry = place_entry(entries, 0, 2, "_Name", "Name of the assign");
	field->dir_entry = place_entry(entries, 1, 1, "D_irectory", "Directory of the assign");
	field->browse = place_button(field, NULL, "_Browse...", G_CALLBACK(browse_place));
	gtk_grid_attach(GTK_GRID(entries), field->browse, 2, 1, 1, 1);
	gtk_box_pack_start(GTK_BOX(editor), entries, FALSE, FALSE, 0);
	gtk_widget_set_hexpand(editor, TRUE);
	gtk_grid_attach(grid, editor, 0, row, 2, 1);
	g_signal_connect(field->entry, "activate", G_CALLBACK(place_name_activated), field);
	g_signal_connect(field->dir_entry, "activate", G_CALLBACK(add_place_row), field);
}

static gboolean recall_history(GtkWidget *entry, GdkEventKey *event, gpointer data)
{
	struct FormField *field = data;
	int count = field->choices ? (int)field->choices->len : 0;
	if (!count || (event->state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK)) ||
		(event->keyval != GDK_KEY_Up && event->keyval != GDK_KEY_Down))
		return FALSE;
	if (event->keyval == GDK_KEY_Up)
		field->number = field->number < 0 ? count - 1 : MAX(0, field->number - 1);
	else
		field->number = MIN(count - 1, field->number + 1);
	char *text = to_utf8(g_ptr_array_index(field->choices, field->number));
	gtk_entry_set_text(GTK_ENTRY(entry), text);
	gtk_editable_set_position(GTK_EDITABLE(entry), -1);
	g_free(text);
	return TRUE;
}

static gboolean action_choice_enabled(GBinding *binding, const GValue *active, GValue *enabled, gpointer excluded)
{
	(void)binding;
	g_value_set_boolean(enabled, g_value_get_int(active) != GPOINTER_TO_INT(excluded));
	return TRUE;
}

static void form_action_clicked(GtkButton *button, gpointer response)
{
	(void)button;
	gtk_dialog_response(GTK_DIALOG(dialog), GPOINTER_TO_INT(response));
}

/* The entries of the groups of pages in the stack, in their order: a
   notebook with a scrolled window for each page, or the scrolled window of
   a group of one page */
static void form_groups(GtkStack *stack)
{
	for (guint g = 0; req.form_groups && g < req.form_groups->len; ++g)
	{
		struct FormGroup *group = g_ptr_array_index(req.form_groups, g);
		char *name = to_utf8(group->name);
		if (!group->pages->len)
		{
			g_free(name);
			continue;
		}
		group->entry = group->pages->len == 1 ? gtk_scrolled_window_new(NULL, NULL) : gtk_notebook_new();
		if (GTK_IS_NOTEBOOK(group->entry))
			gtk_notebook_set_scrollable(GTK_NOTEBOOK(group->entry), TRUE);
		for (guint i = 0; i < group->pages->len; ++i)
		{
			GtkWidget *scroll = group->entry;
			if (GTK_IS_NOTEBOOK(group->entry))
			{
				char *page = to_utf8(g_ptr_array_index(group->pages, i));
				scroll = gtk_scrolled_window_new(NULL, NULL);
				gtk_notebook_append_page(GTK_NOTEBOOK(group->entry), scroll, gtk_label_new(page));
				g_free(page);
			}
			g_ptr_array_add(group->slots, scroll);
		}
		gtk_stack_add_titled(stack, group->entry, name, name);
		g_free(name);
	}
}

/* The scrolled window of a page in a group, NULL for a page in none */
static GtkWidget *form_group_slot(const char *page)
{
	for (guint g = 0; req.form_groups && g < req.form_groups->len; ++g)
	{
		struct FormGroup *group = g_ptr_array_index(req.form_groups, g);
		for (guint i = 0; i < group->slots->len; ++i)
			if (!strcmp(g_ptr_array_index(group->pages, i), page))
				return g_ptr_array_index(group->slots, i);
	}
	return NULL;
}

/* The name of the group of a page, the page itself for a page in none */
static const char *form_group_name(const char *page)
{
	for (guint g = 0; req.form_groups && g < req.form_groups->len; ++g)
	{
		struct FormGroup *group = g_ptr_array_index(req.form_groups, g);
		for (guint i = 0; i < group->pages->len; ++i)
			if (!strcmp(g_ptr_array_index(group->pages, i), page))
				return group->name;
	}
	return page;
}

/* A page of a group that no field went to (Startup without run-dopus)
   leaves its notebook, and a group without pages the stack */
static void drop_empty_slots(GtkStack *stack)
{
	for (guint g = 0; req.form_groups && g < req.form_groups->len; ++g)
	{
		struct FormGroup *group = g_ptr_array_index(req.form_groups, g);
		gboolean empty = TRUE;
		if (!group->entry)
			continue;
		for (guint i = 0; i < group->slots->len; ++i)
		{
			GtkWidget *scroll = g_ptr_array_index(group->slots, i);
			if (gtk_bin_get_child(GTK_BIN(scroll)))
				empty = FALSE;
			else if (GTK_IS_NOTEBOOK(group->entry))
				gtk_notebook_remove_page(GTK_NOTEBOOK(group->entry),
										 gtk_notebook_page_num(GTK_NOTEBOOK(group->entry), scroll));
		}
		if (empty)
		{
			gtk_container_remove(GTK_CONTAINER(stack), group->entry);
			group->entry = NULL;
		}
		g_ptr_array_set_size(group->slots, 0);
	}
}

static void configure_preferences_window(GtkWindow *window)
{
	GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
	GdkSeat *seat = gdk_display_get_default_seat(display);
	GdkDevice *pointer = seat ? gdk_seat_get_pointer(seat) : NULL;
	GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
	int width = 900, height = 700;

	if (pointer)
	{
		int x, y;
		gdk_device_get_position(pointer, NULL, &x, &y);
		monitor = gdk_display_get_monitor_at_point(display, x, y);
	}
	if (monitor)
	{
		GdkRectangle area;
		gdk_monitor_get_workarea(monitor, &area);
		width = MIN(width, area.width * 9 / 10);
		height = MIN(height, area.height * 9 / 10);
	}
	gtk_window_set_default_size(window, width, height);
	/* Each dialog has its own helper process. This covers the sidebar,
	   page contents and the lists inside them. */
	g_object_set(gtk_widget_get_settings(GTK_WIDGET(window)), "gtk-overlay-scrolling", FALSE, NULL);
}

static gboolean starts_pen_row(unsigned int i)
{
	if (i + 2 >= req.field_count || req.fields[i].kind != DIALOG_FIELD_NUMBER)
		return FALSE;

	const struct FormField *pen = req.fields + i, *swatch = pen + 1, *custom = pen + 2;
	return swatch->kind == DIALOG_FIELD_COLOR && custom->kind == DIALOG_FIELD_CHECK &&
		   swatch->pen_field == (int)i + 1 && swatch->require_toggle == (int)i + 3 &&
		   pen->require_toggle == -swatch->require_toggle && !strcmp(pen->page, swatch->page) &&
		   !strcmp(pen->page, custom->page);
}

/* A field the form puts on the row of the check box before it
   (DIALOG_TEXT_BESIDE): a number or a choice that needs that check box, on
   its page */
static gboolean beside_check(unsigned int i)
{
	if (!i || i >= req.field_count || !(req.fields[i].text_options & DIALOG_TEXT_BESIDE))
		return FALSE;

	const struct FormField *field = req.fields + i, *check = field - 1;
	return (field->kind == DIALOG_FIELD_NUMBER || field->kind == DIALOG_FIELD_COMBO) &&
		   check->kind == DIALOG_FIELD_CHECK && field->require_toggle == (int)i && !strcmp(field->page, check->page);
}

static void wrap_pen_label(GtkWidget *label)
{
	gtk_label_set_max_width_chars(GTK_LABEL(label), 24);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
}

/* The search field of a form with pages, under the list of pages (Ctrl+F):
   a page stays when its name or a label on it has the text, and on it the
   rows whose labels have it, or all of them when the name has it. Neither
   case nor the mark of a key counts */
static gboolean form_text_has(const char *text, const char *needle)
{
	char *shown = to_utf8(text), *plain = unmarked(shown), *folded = g_utf8_casefold(plain, -1);
	gboolean found = strstr(folded, needle) != NULL;

	g_free(folded);
	g_free(plain);
	g_free(shown);
	return found;
}

/* The row of a grid shown or not; a widget the form hides stays hidden */
static void show_form_row(GtkWidget *grid, int row, gboolean shown)
{
	GList *children = gtk_container_get_children(GTK_CONTAINER(grid));

	for (GList *child = children; child; child = child->next)
	{
		int top;
		gtk_container_child_get(GTK_CONTAINER(grid), child->data, "top-attach", &top, NULL);
		if (top != row)
			continue;
		gpointer before = g_object_get_data(child->data, "form-shown");
		if (!before)
		{
			before = GINT_TO_POINTER(gtk_widget_get_visible(child->data) ? 2 : 1);
			g_object_set_data(child->data, "form-shown", before);
		}
		gtk_widget_set_visible(child->data, shown && GPOINTER_TO_INT(before) == 2);
	}
	g_list_free(children);
}

/* The entry of the list of pages for a field: its page, or the notebook of
   its tab */
static GtkWidget *form_page(const struct FormField *field)
{
	GtkWidget *parent = gtk_widget_get_parent(field->container);
	return GTK_IS_NOTEBOOK(parent) ? parent : field->container;
}

static void search_form(GtkSearchEntry *entry, gpointer data)
{
	char *needle = g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(entry)), -1);
	gboolean shown[DIALOG_FORM_FIELDS_MAX];
	GtkWidget *first = NULL;

	(void)data;
	for (unsigned int i = 0; i < req.field_count; ++i)
		shown[i] = !*needle || form_text_has(form_group_name(req.fields[i].page), needle) ||
				   form_text_has(req.fields[i].page, needle) || form_text_has(req.fields[i].label, needle);
	g_free(needle);
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		const struct FormField *field = req.fields + i;
		gboolean row_shown = FALSE;
		for (unsigned int j = 0; j < req.field_count; ++j)
			if (req.fields[j].grid == field->grid && req.fields[j].row == field->row)
				row_shown |= shown[j];
		show_form_row(field->grid, field->row, row_shown);
		gtk_widget_set_visible(field->container, FALSE);
		gtk_widget_set_visible(form_page(field), FALSE);
	}
	for (unsigned int i = 0; i < req.field_count; ++i)
		if (shown[i])
		{
			GtkWidget *page = form_page(req.fields + i);
			gtk_widget_set_visible(req.fields[i].container, TRUE);
			gtk_widget_set_visible(page, TRUE);
			if (!first)
				first = page;
		}
	GtkWidget *visible = gtk_stack_get_visible_child(GTK_STACK(form_stack));
	if (first && (!visible || !gtk_widget_get_visible(visible)))
		gtk_stack_set_visible_child(GTK_STACK(form_stack), first);
}

static gboolean form_search_key(GtkWidget *widget, GdkEventKey *event, gpointer search)
{
	(void)widget;
	if ((event->state & gtk_accelerator_get_default_mod_mask()) != GDK_CONTROL_MASK ||
		gdk_keyval_to_lower(event->keyval) != GDK_KEY_f)
		return FALSE;
	gtk_widget_grab_focus(search);
	return TRUE;
}

/* Ctrl+Page Down and Ctrl+Page Up: the next or the previous tab of the group
   shown, also from the list of pages (Tab there goes to the next entry) */
static gboolean form_tab_key(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
	GtkWidget *shown = gtk_stack_get_visible_child(GTK_STACK(form_stack));
	(void)widget;
	(void)data;
	if ((event->state & gtk_accelerator_get_default_mod_mask()) != GDK_CONTROL_MASK ||
		(event->keyval != GDK_KEY_Page_Down && event->keyval != GDK_KEY_Page_Up) || !GTK_IS_NOTEBOOK(shown))
		return FALSE;
	if (event->keyval == GDK_KEY_Page_Down)
		gtk_notebook_next_page(GTK_NOTEBOOK(shown));
	else
		gtk_notebook_prev_page(GTK_NOTEBOOK(shown));
	return TRUE;
}

/* The fields with DIALOG_TEXT_DISK_LABEL: when UDisks2 can change the name
   of their file system, that name to edit; otherwise their text to read */
static void prepare_disk_labels(void)
{
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		struct FormField *field = req.fields + i;
		char *name;

		if (!(field->text_options & DIALOG_TEXT_DISK_LABEL))
			continue;
		if ((name = dialog_udisks_label(field->device, &field->disk_object)))
		{
			g_free(field->text);
			field->text = name;
			field->text_options = (field->text_options & ~DIALOG_TEXT_READ_ONLY) | DIALOG_TEXT_BASENAME;
		}
		else
			field->text_options |= DIALOG_TEXT_READ_ONLY;
	}
}

/* A field is available while its conditions allow it. A colour field that
   shows its pen instead has that colour at full strength, not faded as the
   theme draws a disabled swatch; a field out of use is faded with its label. */
static void update_available(GObject *condition, GParamSpec *spec, gpointer data)
{
	struct FormField *field = data;
	gboolean unused = out_of_use(field), available = !unused && required_on(field);

	(void)condition;
	(void)spec;
	// beside a check box its label goes grey with it
	gtk_widget_set_sensitive(field->beside ? field->beside : field->input, available);
	if (field->browse)
		gtk_widget_set_sensitive(field->browse, available);
	if (field->caption)
		gtk_widget_set_sensitive(field->caption, !unused);
	if (!field->pen_field)
		return;
	GtkStyleContext *style = gtk_widget_get_style_context(field->input);
	if (unused)
		gtk_style_context_remove_class(style, "dopus-pen");
	else
		gtk_style_context_add_class(style, "dopus-pen");
	show_pen(field);
}

static void bind_conditions(struct FormField *field)
{
	GtkWidget *conditions[] = {condition_input(abs(field->require_toggle)), condition_input(field->unless_field)};

	for (unsigned int i = 0; i < G_N_ELEMENTS(conditions); ++i)
		if (conditions[i])
			g_signal_connect(conditions[i], "notify::active", G_CALLBACK(update_available), field);
	if (conditions[0] || conditions[1])
		update_available(NULL, NULL, field);
}

static GtkWidget *build_form(const char *title)
{
	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *stack = gtk_stack_new();
	GtkWidget *page_list = gtk_stack_sidebar_new();
	GtkWidget *grid = NULL, *scroll = NULL;
	GtkWidget *message = NULL;
	const char *page = NULL;
	int row = 0, column = 0;
	gboolean pen_row = FALSE, beside_button = FALSE;
	GtkWidget *line = NULL; /* the row of a check box with a field beside it */

	prepare_disk_labels();
	dialog = gtk_dialog_new();
	form_stack = stack;
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	const gboolean paged = req.fields[0].page[0] != 0;
	if (req.preferences_window)
		configure_preferences_window(GTK_WINDOW(dialog));
	else
		gtk_window_set_default_size(GTK_WINDOW(dialog), paged ? 640 : 420, paged ? 440 : -1);
	gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(page_list), GTK_STACK(stack));
	GtkBox *content = GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog)));
	if (req.text->len)
	{
		char *text = to_utf8(req.text->str);
		message = gtk_label_new(text);
		gtk_label_set_xalign(GTK_LABEL(message), 0);
		gtk_widget_set_margin_start(message, 16);
		gtk_widget_set_margin_end(message, 16);
		gtk_widget_set_margin_top(message, 16);
		gtk_box_pack_start(content, message, FALSE, FALSE, 0);
		g_free(text);
	}
	gtk_box_pack_start(content, root, TRUE, TRUE, 0);
	GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_box_pack_start(GTK_BOX(side), page_list, TRUE, TRUE, 0);
	if (paged)
	{
		GtkWidget *search = gtk_search_entry_new();
		gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Search (Ctrl+F)");
		// As wide as the list of pages, which keeps its width: an entry asks
		// for 150 pixels by default
		gtk_entry_set_width_chars(GTK_ENTRY(search), 10);
		atk_object_set_name(gtk_widget_get_accessible(search), "Search the settings");
		gtk_widget_set_margin_start(search, 6);
		gtk_widget_set_margin_end(search, 6);
		gtk_widget_set_margin_top(search, 6);
		gtk_widget_set_margin_bottom(search, 6);
		gtk_box_pack_end(GTK_BOX(side), search, FALSE, FALSE, 0);
		g_signal_connect(search, "search-changed", G_CALLBACK(search_form), NULL);
		g_signal_connect(dialog, "key-press-event", G_CALLBACK(form_search_key), search);
		g_signal_connect(dialog, "key-press-event", G_CALLBACK(form_tab_key), NULL);
	}
	gtk_box_pack_start(GTK_BOX(root), side, FALSE, TRUE, 0);
	gtk_widget_set_no_show_all(side, !paged);
	gtk_box_pack_start(GTK_BOX(root), stack, TRUE, TRUE, 0);

	take_form_keys();
	form_groups(GTK_STACK(stack));
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		struct FormField *field = req.fields + i;
		char *shown = to_utf8(field->label), *caption = form_caption(shown, -1);
		GtkWidget *label = NULL;

		g_free(shown);

		if (!page || strcmp(page, field->page))
		{
			page = field->page;
			row = 0;
			grid = gtk_grid_new();
			gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
			gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
			gtk_container_set_border_width(GTK_CONTAINER(grid), 16);
			if (paged)
				gtk_widget_set_valign(grid, GTK_ALIGN_START);
			if (!(scroll = form_group_slot(page)))
			{
				char *name = to_utf8(page);
				scroll = paged ? gtk_scrolled_window_new(NULL, NULL) : grid;
				gtk_stack_add_titled(GTK_STACK(stack), scroll, name, name);
				g_free(name);
			}
			if (scroll != grid)
				gtk_container_add(GTK_CONTAINER(scroll), grid);
		}

		field->container = scroll;
		field->grid = grid;
		field->row = row;
		if (!column)
			pen_row = starts_pen_row(i);
		if (field->kind == DIALOG_FIELD_LIST)
			add_form_list(field, GTK_GRID(grid), row);
		else if (field->kind == DIALOG_FIELD_PATH_LIST)
			add_path_editor(field, GTK_GRID(grid), row);
		else if (field->kind == DIALOG_FIELD_PLACE_LIST)
			add_place_editor(field, GTK_GRID(grid), row);
		else if (field->kind == DIALOG_FIELD_BUTTON && (field->text_options & DIALOG_TEXT_BESIDE) && row && !column)
		{
			// After the field of the row before, where Browse... would be
			char *name = to_utf8(field->label);
			field->input = form_button(field, name);
			gtk_grid_attach(GTK_GRID(grid), field->input, 2, row - 1, 1, 1);
			field->row = row - 1;
			beside_button = TRUE;
			g_free(name);
		}
		else if (field->kind == DIALOG_FIELD_CHECK)
		{
			field->input = gtk_check_button_new_with_mnemonic(caption);
			if (pen_row)
				wrap_pen_label(gtk_bin_get_child(GTK_BIN(field->input)));
			field->number = field->number != 0;
			gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(field->input), field->number);
			if (!pen_row && beside_check(i + 1))
			{
				// One box for the row, which the search shows or hides whole
				line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 24);
				gtk_box_pack_start(GTK_BOX(line), field->input, FALSE, FALSE, 0);
				gtk_grid_attach(GTK_GRID(grid), line, column, row, 2, 1);
			}
			else
				gtk_grid_attach(GTK_GRID(grid), field->input, column, row, pen_row ? 1 : 2, 1);
		}
		else
		{
			field->caption = label = gtk_label_new_with_mnemonic(caption);
			if (pen_row)
				wrap_pen_label(label);
			gtk_widget_set_halign(label, GTK_ALIGN_START);
			if (!line)
				gtk_grid_attach(GTK_GRID(grid), label, column, row, 1, 1);
			if (field->kind == DIALOG_FIELD_NUMBER)
			{
				field->number = CLAMP(field->number, field->minimum, field->maximum);
				field->input = gtk_spin_button_new_with_range(field->minimum, field->maximum, 1);
				gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(field->input), TRUE);
				gtk_spin_button_set_value(GTK_SPIN_BUTTON(field->input), field->number);
				if (pen_row)
					gtk_entry_set_width_chars(GTK_ENTRY(field->input), 3);
				gtk_widget_set_halign(field->input, GTK_ALIGN_START);
			}
			else if (field->kind == DIALOG_FIELD_COMBO)
			{
				field->number = CLAMP(field->number, field->minimum, field->maximum);
				field->input = gtk_combo_box_text_new();
				for (unsigned int j = 0; j < field->choices->len; ++j)
				{
					char *option = to_utf8(g_ptr_array_index(field->choices, j));
					gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(field->input), option);
					g_free(option);
				}
				gtk_combo_box_set_active(GTK_COMBO_BOX(field->input), field->number - field->minimum);
			}
			else if (field->kind == DIALOG_FIELD_IMAGE)
			{
				field->input = gtk_image_new_from_pixbuf(field->image);
				gtk_widget_set_halign(field->input, GTK_ALIGN_START);
				gtk_widget_set_valign(label, GTK_ALIGN_START);
			}
			else if (field->kind == DIALOG_FIELD_BUTTON)
				field->input = form_button(field, gtk_label_get_text(GTK_LABEL(label)));
			else if (field->kind == DIALOG_FIELD_PIE)
			{
				char *used = to_utf8(g_ptr_array_index(field->choices, 0));
				char *free_part = to_utf8(g_ptr_array_index(field->choices, 1));
				field->input = dialog_pie_new(field->number, used, free_part);
				gtk_widget_set_valign(label, GTK_ALIGN_START);
				g_free(used);
				g_free(free_part);
			}
			else if (field->kind == DIALOG_FIELD_TEXT && (field->text_options & DIALOG_TEXT_READ_ONLY))
			{
				// A value to read, not to edit: text, without the box of a field
				char *text = to_utf8(field->text);
				field->input = dialog_value_label(text);
				gtk_widget_set_valign(label, GTK_ALIGN_START);
				g_free(text);
			}
			else if (field->kind == DIALOG_FIELD_METER)
			{
				field->input = gtk_progress_bar_new();
				gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(field->input), CLAMP(field->number, 0, 100) / 100.0);
				gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(field->input), TRUE);
			}
			else if (field->kind == DIALOG_FIELD_FONT)
			{
				char *description = font_value_description(field->text);
				field->font_description = normal_description(description);
				field->input = gtk_font_button_new_with_font(description);
				gtk_font_button_set_title(GTK_FONT_BUTTON(field->input), caption);
				gtk_font_chooser_set_filter_func(GTK_FONT_CHOOSER(field->input), outline_face, NULL, NULL);
				gtk_widget_set_halign(field->input, GTK_ALIGN_START);
				g_free(description);
			}
			else if (field->kind == DIALOG_FIELD_COLOR)
			{
				GdkRGBA colour = value_rgba(field->number);
				field->input = gtk_color_button_new_with_rgba(&colour);
				gtk_color_button_set_title(GTK_COLOR_BUTTON(field->input), caption);
				gtk_widget_set_halign(field->input, GTK_ALIGN_START);
			}
			else
			{
				char *text = to_utf8(field->text);
				field->input = gtk_entry_new();
				gtk_entry_set_max_length(GTK_ENTRY(field->input), field->maximum);
				gtk_entry_set_width_chars(GTK_ENTRY(field->input), 12);
				if (field->text_options & DIALOG_TEXT_PASSWORD)
				{
					gtk_entry_set_visibility(GTK_ENTRY(field->input), FALSE);
					gtk_entry_set_input_purpose(GTK_ENTRY(field->input), GTK_INPUT_PURPOSE_PASSWORD);
				}
				if (field->text_options & DIALOG_TEXT_CENTER)
					gtk_entry_set_alignment(GTK_ENTRY(field->input), 0.5);
				else if (field->text_options & DIALOG_TEXT_RIGHT)
					gtk_entry_set_alignment(GTK_ENTRY(field->input), 1.0);
				gtk_entry_set_text(GTK_ENTRY(field->input), text);
				if (field->text_options & DIALOG_TEXT_INTEGER)
					gtk_entry_set_input_purpose(GTK_ENTRY(field->input), GTK_INPUT_PURPOSE_NUMBER);
				if (field->text_options & DIALOG_TEXT_HISTORY)
					g_signal_connect(field->input, "key-press-event", G_CALLBACK(recall_history), field);
				if (field->text_options & DIALOG_TEXT_READ_ONLY)
					gtk_editable_set_editable(GTK_EDITABLE(field->input), FALSE);
				gtk_entry_set_activates_default(GTK_ENTRY(field->input), req.okay >= 0);
				gtk_widget_set_hexpand(field->input, TRUE);
				g_free(text);
			}
			gtk_label_set_mnemonic_widget(GTK_LABEL(label), field->input);
			atk_object_set_name(gtk_widget_get_accessible(field->input), gtk_label_get_text(GTK_LABEL(label)));
			if (line)
			{
				field->beside = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
				gtk_box_pack_start(GTK_BOX(field->beside), label, FALSE, FALSE, 0);
				gtk_box_pack_start(GTK_BOX(field->beside), field->input, FALSE, FALSE, 0);
				gtk_box_pack_start(GTK_BOX(line), field->beside, FALSE, FALSE, 0);
				field->row = row - 1;
			}
			else
				gtk_grid_attach(GTK_GRID(grid), field->input, column + 1, row, 1, 1);
			if (field->kind == DIALOG_FIELD_TEXT && (field->text_options & DIALOG_TEXT_CODES) &&
				GTK_IS_ENTRY(field->input))
				gtk_grid_attach(GTK_GRID(grid),
								form_codes_button(field, gtk_label_get_text(GTK_LABEL(label))),
								2,
								field->row,
								1,
								1);
			if (field->kind == DIALOG_FIELD_FILE || field->kind == DIALOG_FIELD_DIRECTORY)
			{
				if (field->text_options & DIALOG_TEXT_DROP_PATH)
				{
					gtk_drag_dest_set(
						field->input, GTK_DEST_DEFAULT_MOTION | GTK_DEST_DEFAULT_HIGHLIGHT, NULL, 0, GDK_ACTION_COPY);
					gtk_drag_dest_add_uri_targets(field->input);
					g_signal_connect(field->input, "drag-drop", G_CALLBACK(dialog_request_drop), NULL);
					g_signal_connect(field->input, "drag-data-received", G_CALLBACK(drop_form_path), field);
				}
				if (field->text_options & DIALOG_TEXT_ACCEPT_PATH)
				{
					gtk_entry_set_activates_default(GTK_ENTRY(field->input), FALSE);
					g_signal_connect(field->input, "activate", G_CALLBACK(accept_changed_form_path), field);
				}
				field->browse = gtk_button_new_with_label("Browse...");
				char *name = g_strdup_printf("Browse %s", gtk_label_get_text(GTK_LABEL(label)));
				atk_object_set_name(gtk_widget_get_accessible(field->browse), name);
				g_free(name);
				gtk_grid_attach(GTK_GRID(grid), field->browse, 2, row, 1, 1);
				g_signal_connect(field->browse, "clicked", G_CALLBACK(browse_form_path), field);
			}
		}
		if (field->beside)
			line = NULL;  // on the row of the check box, which went on already
		else if (beside_button)
			beside_button = FALSE;
		else if (pen_row && field->kind != DIALOG_FIELD_CHECK)
			column += 2;
		else
		{
			column = 0;
			++row;
		}
		g_free(caption);
	}
	drop_empty_slots(GTK_STACK(stack));
	link_pens();
	for (unsigned int i = 0; i < req.field_count; ++i)
		bind_conditions(req.fields + i);

	GtkWidget *tools = NULL;
	if (req.count > 8)
	{
		tools = gtk_flow_box_new();
		gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(tools), GTK_SELECTION_NONE);
		gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(tools), 2);
		gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(tools), 5);
		gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(tools), 6);
		gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(tools), 4);
		gtk_widget_set_margin_start(tools, 12);
		gtk_widget_set_margin_end(tools, 12);
		gtk_widget_set_margin_bottom(tools, 6);
		gtk_box_pack_start(content, tools, FALSE, TRUE, 0);
	}
	for (int i = 0; i < req.count; ++i)
	{
		char *shown = to_utf8(req.labels[i]), *caption = form_caption(shown, i);
		GtkWidget *button;
		g_free(shown);
		if (tools && i >= 3)
		{
			button = gtk_button_new_with_mnemonic(caption);
			gtk_flow_box_insert(GTK_FLOW_BOX(tools), button, -1);
			g_signal_connect(button, "clicked", G_CALLBACK(form_action_clicked), GINT_TO_POINTER(i));
			if (req.okay == i)
			{
				gtk_widget_set_can_default(button, TRUE);
				gtk_window_set_default(GTK_WINDOW(dialog), button);
			}
		}
		else
		{
			button = gtk_dialog_add_button(GTK_DIALOG(dialog), caption, i);
			gtk_button_set_use_underline(GTK_BUTTON(button), TRUE);
		}
		if ((req.inactive_buttons & (1u << i)) && !req.action_choice)
			gtk_widget_set_sensitive(button, FALSE);
		else if ((req.inactive_buttons & (1u << i)) && req.action_choice > 0 &&
				 req.action_choice <= (int)req.field_count)
		{
			struct FormField *source = &req.fields[req.action_choice - 1];
			if (source->kind == DIALOG_FIELD_COMBO)
				g_object_bind_property_full(source->input,
											"active",
											button,
											"sensitive",
											G_BINDING_SYNC_CREATE,
											action_choice_enabled,
											NULL,
											GINT_TO_POINTER(req.inactive_value - source->minimum),
											NULL);
		}
		g_free(caption);
	}
	if (req.okay >= 0 && req.okay < (tools ? 3 : req.count))
		gtk_dialog_set_default_response(GTK_DIALOG(dialog), req.okay);
	if (!paged)
	{
		const struct FormField *focus = &req.fields[req.form_focus < req.field_count ? req.form_focus : 0];
		GtkWidget *widget = focus->input;
		// An empty list, or a value only to read (a caret in it would look
		// like a field to edit): the default button
		if (((focus->kind == DIALOG_FIELD_LIST && focus->number < focus->minimum) || GTK_IS_LABEL(widget)) &&
			req.okay >= 0)
			widget = gtk_window_get_default_widget(GTK_WINDOW(dialog));
		if (widget && gtk_widget_get_can_focus(widget))
			gtk_window_set_focus(GTK_WINDOW(dialog), widget);
	}
	g_signal_connect(dialog, "response", G_CALLBACK(on_form_response), NULL);
	return message;
}

static void icon_response(GtkDialog *widget, int response, gpointer unused)
{
	if (response == req.okay && (!dialog_icon_stack_valid(req.fields + ICONFORM_STACK) ||
								 !dialog_tooltypes_commit(req.fields[ICONFORM_TOOLS].input)))
		return;
	if (response > 0 && response != req.form_cancel)
		answer("button", response);	 // Next skips any unfinished edits.
	else
		on_form_response(widget, response, unused);
}

static GtkWidget *build_dialog_form(const char *title)
{
	if (req.fields[req.field_count - 1].kind != DIALOG_FIELD_TOOLTYPES)
		return build_form(title);

	dialog = dialog_icon_window(title, req.fields, to_utf8);
	form_stack = gtk_widget_get_parent(req.fields[0].container);
	for (int i = 0; i < req.count; ++i)
	{
		char *caption = to_utf8(req.labels[i]);
		GtkWidget *button = gtk_dialog_add_button(GTK_DIALOG(dialog), caption, i);
		gtk_button_set_use_underline(GTK_BUTTON(button), TRUE);
		gtk_widget_set_size_request(button, 100, -1);
		GtkWidget *box = gtk_widget_get_parent(button);
		if (GTK_IS_BUTTON_BOX(box))
			gtk_button_box_set_layout(GTK_BUTTON_BOX(box), GTK_BUTTONBOX_EDGE);
		g_free(caption);
	}
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), req.okay);
	gtk_window_set_focus(GTK_WINDOW(dialog), gtk_window_get_default_widget(GTK_WINDOW(dialog)));
	g_signal_connect(dialog, "response", G_CALLBACK(icon_response), NULL);
	struct FormField *tool = &req.fields[ICONFORM_DEFAULT];
	if (tool->browse)
		g_signal_connect(tool->browse, "clicked", G_CALLBACK(browse_form_path), tool);
	return NULL;
}

/************************************ Main ************************************/

/* Pause stops the operation at its next block or file, Resume lets it go on */
static void toggle_progress_pause(GtkDialog *widget)
{
	GtkWidget *button = gtk_dialog_get_widget_for_response(widget, PROGRESS_PAUSE);

	progress_paused = !progress_paused;
	progress_rate_pause(&progress_rate, g_get_monotonic_time(), progress_paused);
	if (button)
		gtk_button_set_label(GTK_BUTTON(button), progress_paused ? "_Resume" : "_Pause");
	printf("pause %d\n", progress_paused);
	fflush(stdout);
	show_progress_rate(NULL);
}

static void on_progress_response(GtkDialog *widget, int response, gpointer unused)
{
	(void)unused;
	if (req.progress < 2)
		return;
	if (response == PROGRESS_PAUSE)
	{
		toggle_progress_pause(widget);
		return;
	}
	printf("button 0\n");
	fflush(stdout);
	gtk_dialog_set_response_sensitive(widget, PROGRESS_PAUSE, FALSE);
	gtk_dialog_set_response_sensitive(widget, GTK_RESPONSE_CANCEL, FALSE);
	gtk_window_set_deletable(GTK_WINDOW(widget), FALSE);
	req.progress = 1;
}

static void build_progress(const char *title)
{
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

	dialog = gtk_dialog_new();
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_role(GTK_WINDOW(dialog), "dopus-progress");
	gtk_window_set_focus_on_map(GTK_WINDOW(dialog), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 420, -1);
	gtk_container_set_border_width(GTK_CONTAINER(content), 16);
	gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), content, TRUE, TRUE, 0);
	for (unsigned int i = 0; i < G_N_ELEMENTS(progress_labels); ++i)
	{
		progress_labels[i] = gtk_label_new(NULL);
		gtk_label_set_xalign(GTK_LABEL(progress_labels[i]), 0);
		gtk_label_set_ellipsize(GTK_LABEL(progress_labels[i]), PANGO_ELLIPSIZE_MIDDLE);
		gtk_label_set_selectable(GTK_LABEL(progress_labels[i]), TRUE);
		gtk_widget_set_no_show_all(progress_labels[i], TRUE);
		gtk_box_pack_start(GTK_BOX(content), progress_labels[i], FALSE, FALSE, 0);
	}
	for (unsigned int i = 0; i < G_N_ELEMENTS(progress_bars); ++i)
	{
		progress_bars[i] = gtk_progress_bar_new();
		gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(progress_bars[i]), TRUE);
		gtk_widget_set_no_show_all(progress_bars[i], TRUE);
		gtk_box_pack_start(GTK_BOX(content), progress_bars[i], FALSE, FALSE, 0);
	}
	progress_rate_label = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(progress_rate_label), 0);
	gtk_label_set_ellipsize(GTK_LABEL(progress_rate_label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_no_show_all(progress_rate_label, TRUE);
	gtk_box_pack_start(GTK_BOX(content), progress_rate_label, FALSE, FALSE, 0);
	g_timeout_add_seconds(1, show_progress_rate, NULL);
	// progress 2: Abort; 3: Pause too, for an owner that waits while paused
	if (req.progress == 3)
		gtk_dialog_add_button(GTK_DIALOG(dialog), "_Pause", PROGRESS_PAUSE);
	if (req.progress >= 2)
		gtk_dialog_add_button(GTK_DIALOG(dialog), "_Abort", GTK_RESPONSE_CANCEL);
	gtk_window_set_deletable(GTK_WINDOW(dialog), req.progress >= 2);
	g_signal_connect(dialog, "response", G_CALLBACK(on_progress_response), NULL);
}

/* The icon of DOpus: window-icon.argb (prepare-run.sh) beside the
   directory of the helper; NULL without it */
static GdkPixbuf *app_icon(const char *program)
{
	char *dopus = g_path_get_dirname(program);
	char *bundle = g_path_get_dirname(dopus);
	char *path = g_build_filename(bundle, "window-icon.argb", NULL);
	GdkPixbuf *icon = NULL;
	char *bytes = NULL;
	gsize length = 0;

	if (g_file_get_contents(path, &bytes, &length, NULL) && length >= 8)
	{
		guint32 width, height;
		memcpy(&width, bytes, sizeof(width));
		memcpy(&height, bytes + 4, sizeof(height));
		width = GUINT32_FROM_LE(width);
		height = GUINT32_FROM_LE(height);
		if (width && height && width <= 128 && height <= 128 && length == 8 + width * height * 4 &&
			(icon = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height)))
		{
			guchar *pixels = gdk_pixbuf_get_pixels(icon);
			int stride = gdk_pixbuf_get_rowstride(icon);
			for (unsigned int y = 0; y < height; y++)
				for (unsigned int x = 0; x < width; x++)
				{
					const guchar *src = (const guchar *)bytes + 8 + (y * width + x) * 4;
					guchar *dst = pixels + y * stride + x * 4;
					dst[0] = src[2];
					dst[1] = src[1];
					dst[2] = src[0];
					dst[3] = src[3];
				}
		}
	}
	g_free(bytes);
	g_free(path);
	g_free(bundle);
	g_free(dopus);
	return icon;
}

static void load_app_icon(const char *program)
{
	GdkPixbuf *icon = app_icon(program);

	if (icon)
	{
		gtk_window_set_default_icon(icon);
		g_object_unref(icon);
	}
}

/* The icon in the tray: no display, only the session bus */
static int run_tray(const char *program)
{
	char *labels[MAX_BUTTONS];
	char *title = to_utf8(req.title);
	GdkPixbuf *icon = app_icon(program);
	const struct DialogTrayUpdate update = {req.update_version, req.update_state, req.update_check};
	int code;

	for (int i = 0; i < req.count; ++i)
		labels[i] = to_utf8(req.labels[i]);
	code = dialog_tray_run(title, labels, req.count, icon, &update);
	for (int i = 0; i < req.count; ++i)
		g_free(labels[i]);
	if (icon)
		g_object_unref(icon);
	g_free(title);
	return code;
}

static gboolean animate_logo(gpointer widget)
{
	static unsigned int frame;
	if (gtk_widget_get_mapped(GTK_WIDGET(widget)))
	{
		frame = (frame + 1) % req.logo->len;
		gtk_image_set_from_pixbuf(GTK_IMAGE(widget), g_ptr_array_index(req.logo, frame));
	}
	return G_SOURCE_CONTINUE;
}

static gint64 credits_resume;

static gboolean pause_credits(GtkWidget *widget, GdkEvent *event, gpointer unused)
{
	(void)widget;
	(void)event;
	(void)unused;
	credits_resume = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	return FALSE;
}

static gboolean scroll_credits(gpointer widget)
{
	GtkWidget *scroll = widget;
	if (!gtk_widget_get_mapped(scroll) || g_get_monotonic_time() < credits_resume)
		return G_SOURCE_CONTINUE;

	GtkAdjustment *position = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
	double value = gtk_adjustment_get_value(position);
	double limit = gtk_adjustment_get_upper(position) - gtk_adjustment_get_page_size(position);
	if (limit > 0)
	{
		if (value >= limit)
		{
			gtk_adjustment_set_value(position, 0);
			credits_resume = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
		}
		else
			gtk_adjustment_set_value(position, value + 1);
	}
	return G_SOURCE_CONTINUE;
}

static void build_about(const char *title)
{
	GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkWidget *credits = gtk_text_view_new();
	char *info = to_utf8(req.text->str);
	char *people = to_utf8(req.credits->str);
	GtkWidget *text = gtk_label_new(info);
	GtkWidget *logo = gtk_image_new_from_pixbuf(g_ptr_array_index(req.logo, 0));

	dialog = gtk_dialog_new_with_buttons(title, NULL, 0, "_Close", GTK_RESPONSE_CLOSE, NULL);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 540, 410);
	GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
	gtk_box_set_spacing(GTK_BOX(content), 12);
	gtk_container_set_border_width(GTK_CONTAINER(content), 12);
	gtk_widget_set_valign(logo, GTK_ALIGN_START);
	gtk_widget_set_margin_top(logo, 12);
	gtk_box_pack_start(GTK_BOX(header), logo, FALSE, FALSE, 0);
	gtk_label_set_selectable(GTK_LABEL(text), TRUE);
	gtk_label_set_xalign(GTK_LABEL(text), 0);
	gtk_label_set_width_chars(GTK_LABEL(text), 42);
	gtk_label_set_line_wrap(GTK_LABEL(text), TRUE);
	gtk_box_pack_start(GTK_BOX(header), text, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(content), header, FALSE, FALSE, 0);

	gtk_text_view_set_editable(GTK_TEXT_VIEW(credits), FALSE);
	gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(credits), FALSE);
	gtk_text_view_set_justification(GTK_TEXT_VIEW(credits), GTK_JUSTIFY_CENTER);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(credits), GTK_WRAP_WORD_CHAR);
	gtk_text_view_set_left_margin(GTK_TEXT_VIEW(credits), 12);
	gtk_text_view_set_right_margin(GTK_TEXT_VIEW(credits), 12);
	gtk_text_view_set_top_margin(GTK_TEXT_VIEW(credits), 8);
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(credits)), people, -1);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 110);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 240);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), FALSE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_container_add(GTK_CONTAINER(scroll), credits);
	gtk_box_pack_start(GTK_BOX(content), scroll, TRUE, TRUE, 0);
	g_signal_connect(scroll, "scroll-event", G_CALLBACK(pause_credits), NULL);
	g_signal_connect(credits, "button-press-event", G_CALLBACK(pause_credits), NULL);
	g_signal_connect(credits, "key-press-event", G_CALLBACK(pause_credits), NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CLOSE);
	g_signal_connect(dialog, "response", G_CALLBACK(on_response), NULL);
	g_timeout_add(50, animate_logo, logo);
	credits_resume = g_get_monotonic_time() + 4 * G_TIME_SPAN_SECOND;
	g_timeout_add(40, scroll_credits, scroll);
	g_free(info);
	g_free(people);
}

static gboolean clock_position(GtkWidget *window, GdkEventConfigure *event, gpointer unused)
{
	(void)event;
	(void)unused;
	int left, top;
	gtk_window_get_position(GTK_WINDOW(window), &left, &top);
	left = CLAMP(left, 0, 32767);
	top = CLAMP(top, 0, 32767);
	if (left != req.clock_left || top != req.clock_top)
	{
		req.clock_left = left;
		req.clock_top = top;
		printf("position %d\n", left * 65536 + top);
		fflush(stdout);
	}
	return FALSE;
}

static void build_clock(const char *title)
{
	dialog = gtk_dialog_new_with_buttons(title, NULL, 0, "_Close", GTK_RESPONSE_CLOSE, NULL);
	clock_label = gtk_label_new("");
	gtk_widget_set_margin_start(clock_label, 12);
	gtk_widget_set_margin_end(clock_label, 12);
	gtk_widget_set_margin_top(clock_label, 8);
	gtk_widget_set_margin_bottom(clock_label, 8);
	gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), clock_label, TRUE, TRUE, 0);
	gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CLOSE);
	g_signal_connect(dialog, "response", G_CALLBACK(on_response), NULL);
	g_signal_connect(dialog, "configure-event", G_CALLBACK(clock_position), NULL);
}

/* --write-font <directory> <name> <font file> <face> <fixed: 0 or 1>
   <points> <dpi>: a font of AxRT for linuxfonts.py (fontwriter_write());
   prints its YSize */
static int write_font(int argc, char **argv)
{
	char error[FONT_WRITER_ERROR];
	char *family;
	int ysize;

	if (argc != 9)
	{
		g_printerr("usage: dopus-dialog --write-font <directory> <name> <file> <face> <fixed> <points> <dpi>\n");
		return 2;
	}
	family = font_file_family(argv[4], atoi(argv[5]));
	ysize = fontwriter_write(argv[2],
							 argv[3],
							 argv[4],
							 atoi(argv[5]),
							 family,
							 atoi(argv[6]) != 0,
							 fontwriter_em(g_ascii_strtod(argv[7], NULL), g_ascii_strtod(argv[8], NULL)),
							 error,
							 sizeof(error));
	g_free(family);
	if (ysize < 0)
	{
		g_printerr("dopus-dialog: %s\n", error);
		return 1;
	}
	printf("%d\n", ysize);
	return 0;
}

/* The image in the clipboard as a new file of directory: Clipboard.png,
   else Clipboard-2.png and so on; never replaces a file */
static gboolean save_clipboard_image(const char *directory)
{
	GtkClipboard *clipboard = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
	GdkPixbuf *pixbuf = gtk_clipboard_wait_for_image(clipboard);
	if (!pixbuf)
		return FALSE;

	GFile *folder = g_file_new_for_path(directory);
	gboolean saved = FALSE;
	for (unsigned int index = 1; index < 10000; ++index)
	{
		char name[32];
		if (index == 1)
			g_strlcpy(name, "Clipboard.png", sizeof(name));
		else
			g_snprintf(name, sizeof(name), "Clipboard-%u.png", index);
		GFile *file = g_file_get_child(folder, name);
		GError *error = NULL;
		GFileOutputStream *stream = g_file_create(file, G_FILE_CREATE_NONE, NULL, &error);
		if (stream)
		{
			saved = gdk_pixbuf_save_to_stream(pixbuf, G_OUTPUT_STREAM(stream), "png", NULL, NULL, NULL);
			if (!g_output_stream_close(G_OUTPUT_STREAM(stream), NULL, NULL))
				saved = FALSE;
			if (!saved)
				g_file_delete(file, NULL, NULL);
			g_object_unref(stream);
		}
		gboolean exists = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_EXISTS);
		g_clear_error(&error);
		g_object_unref(file);
		if (!exists)
			break;
	}
	g_object_unref(folder);
	g_object_unref(pixbuf);
	return saved;
}

/* --icon-theme: the icon theme, then the GTK theme and whether its dark
   variant is preferred; the exit status */
static int print_themes(void)
{
	gchar *icons = NULL, *windows = NULL;
	gboolean dark = FALSE;

	if (!gtk_init_check(NULL, NULL))
		return 1;
	g_object_get(gtk_settings_get_default(),
				 "gtk-icon-theme-name",
				 &icons,
				 "gtk-theme-name",
				 &windows,
				 "gtk-application-prefer-dark-theme",
				 &dark,
				 NULL);
	if (icons)
		printf("%s\n%s %d\n", icons, windows ? windows : "", dark);
	g_free(windows);
	g_free(icons);
	return icons ? 0 : 1;
}

int main(int argc, char **argv)
{
	GIOChannel *input;
	GtkWidget *label = NULL;
	char *title, *text;
	int pos;

	if (argc > 1 && !strcmp(argv[1], "--write-font"))
		return write_font(argc, argv);
	if (argc > 1 && !strcmp(argv[1], "--icon"))
		return render_icon(argc, argv);
	if (argc > 1 && !strcmp(argv[1], "--scrollbar-theme"))
		return scrollbar_theme_main(argc, argv);
	if (argc > 1 && !strcmp(argv[1], "--icon-file"))
		return theme_icon_file(argc, argv);
	if (argc > 1 && !strcmp(argv[1], "--send"))
		return dialog_remote_send(argc - 2, argv + 2);
	if (argc > 2 && !strcmp(argv[1], "--checksum"))
	{
		// The names stay out of the options of GTK
		g_set_prgname("dopus-dialog");
		if (!gtk_init_check(NULL, NULL))
			return 1;
		load_app_icon(argv[0]);
		return dialog_checksum_run(argc - 2, argv + 2);
	}
	if (argc == 2 && !strcmp(argv[1], "--icon-theme"))
		return print_themes();
	if (!valid_request())
		return 1;
	g_set_prgname("dopus-dialog");
	if (req.tray)
		return run_tray(argv[0]);
	if (req.remote)
		return dialog_remote_run();
	if (!gtk_init_check(&argc, &argv))
		return 1;
	if (req.clipboard_directory[0])
	{
		gboolean saved = save_clipboard_image(req.clipboard_directory);
		printf("code %d\n", saved);
		return saved ? 0 : 1;
	}
	load_app_icon(argv[0]);

	title = to_utf8(req.title);
	if (req.chooser)
	{
		build_chooser(title);
		text = NULL;
	}
	else if (req.keyfinder)
	{
		build_keyfinder(title);
		text = NULL;
	}
	else if (req.console)
	{
		char *shown = to_utf8(req.console);
		dialog = dialog_console_build(title, shown);
		g_free(shown);
		g_signal_connect(dialog, "response", G_CALLBACK(on_response), NULL);
		text = NULL;
	}
	else if (req.progress)
	{
		build_progress(title);
		text = NULL;
	}
	else if (req.clock)
	{
		build_clock(title);
		text = NULL;
	}
	else if (req.viewer.mode)
	{
		req.viewer.title = title;
		req.viewer.path = req.viewer_path;
		req.viewer.search = req.viewer_search ? to_utf8(req.viewer_search) : NULL;
		dialog = dialog_viewer_build(&req.viewer);
		g_free((char *)req.viewer.search);
		if (!dialog)
			return 1;
		text = NULL;
	}
	else if (req.panel.kind)
	{
		req.panel.title = title;
		dialog = dialog_panel_build(&req.panel);
		text = NULL;
	}
	else if (req.about)
	{
		build_about(title);
		text = NULL;
	}
	else if (req.field_count)
	{
		label = build_dialog_form(title);
		text = NULL;
	}
	else
	{
		take_marked_keys();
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
	/* Labels and list updates use the same DOpus font encoding as the
	   initial request. Decode them for GTK only after framing a full line. */
	g_io_channel_set_encoding(input, NULL, NULL);
	/* A lister gets thousands of lines at once */
	g_io_channel_set_buffer_size(input, 65536);
	g_io_add_watch(input, G_IO_IN | G_IO_HUP | G_IO_ERR, on_input, 0);

	// Size the message and buttons before placing the still hidden window.
	if (label)
		gtk_widget_show_all(gtk_bin_get_child(GTK_BIN(dialog)));
	if (!req.viewer.mode && !req.panel.kind)
		place(label);
	if (!req.panel.kind)
		gtk_widget_show_all(dialog);
	gtk_main();

	if (req.panel.kind || req.viewer.mode)
		gtk_widget_destroy(dialog);
	g_free(title);
	g_free(text);
	g_string_free(req.text, TRUE);
	g_string_free(req.credits, TRUE);
	if (req.logo)
		g_ptr_array_unref(req.logo);
	g_free(applied_pattern_text);
	for (unsigned int i = 0; i < req.field_count; ++i)
	{
		g_free(req.fields[i].page);
		g_free(req.fields[i].label);
		g_free(req.fields[i].text);
		if (req.fields[i].choices)
			g_ptr_array_unref(req.fields[i].choices);
		if (req.fields[i].defaults)
			g_ptr_array_unref(req.fields[i].defaults);
		if (req.fields[i].reserved)
			g_ptr_array_unref(req.fields[i].reserved);
		g_free(req.fields[i].device);
		g_free(req.fields[i].disk_object);
		g_clear_object(&req.fields[i].image);
	}
	g_clear_object(&req.form_image);
	g_free(req.keyfinder);
	g_free(req.console);
	g_free(req.viewer_search);
	g_free(req.form_page);
	if (req.form_groups)
		g_ptr_array_unref(req.form_groups);
	g_free(req.form_label);
	g_free(req.form_value);
	g_free(req.form_device);
	if (req.form_choices)
		g_ptr_array_unref(req.form_choices);
	if (req.form_defaults)
		g_ptr_array_unref(req.form_defaults);
	if (req.form_reserved)
		g_ptr_array_unref(req.form_reserved);
	g_queue_clear_full(&pending_matches, g_free);
	if (filter_results)
		g_hash_table_destroy(filter_results);
	return 0;
}
