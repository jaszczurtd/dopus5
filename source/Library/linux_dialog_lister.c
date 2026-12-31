/* Directory Opus 5, AxRT (Linux) port.
 *
 * A lister of GTK widgets. DOpus keeps the directory, the selection and
 * every function; this window shows what DOpus sends in "panel-" lines and
 * tells what the user does. Fields of a line are parted by tabs, with a
 * tab, a line end and a backslash in a field written as \t, \n and \\.
 */
#include "linux_dialog_lister.h"
#include "linux_dialog_ilbm.h"
#include "linux_dialog_key.h"
#include "linux_dialog_namecell.h"
#include "linux_dialog_panel.h"
#include "linux_dialog_preview_pane.h"
#include "linux_filechooser_protocol.h"
#include "../Program/linux_preview_host.h"
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LISTER_FIELDS = 12 };
/* COL_INK: the colour of the text of a row, none for that of the desktop */
enum {
	COL_ICON,
	COL_ICON_REVISION,
	COL_FLAGS,
	COL_INK,
	COL_STRIPE,
	COL_NAME,
	COL_FIELD,
	COL_COUNT = COL_FIELD + LISTER_FIELDS
};

/* Room around the texts and icons of a row, in pixels */
enum { ROW_PAD = 4, CELL_PAD = 8 };

/* The window is at least this wide when its preview opens by itself, and
   the preview waits this long for the selection to settle */
enum { PREVIEW_WINDOW_MIN = 620, PREVIEW_DELAY_MS = 150 };

/* A menu is up this long after it was asked for, or it did not come up */
enum { MENU_CHECK_MS = 500 };

/* Amiga qualifiers of the events sent to DOpus */
enum { QUAL_SHIFT = 0x0001, QUAL_CONTROL = 0x0008, QUAL_ALT = 0x0010, QUAL_COMMAND = 0x0040 };

/* How long the left button rests on a row before its name is edited, as in
   a lister of DOpus, and how often and how far the list scrolls while the
   pointer is past its edge */
enum { EDIT_HOLD_MS = 750, SWEEP_SCROLL_MS = 50, SWEEP_SCROLL_STEP = 24 };

/* The left button held in the list, as in a lister of DOpus: the row it
   went down on changes its selection, and so does every row the pointer
   then passes. From the room below the rows a frame selects the rows it
   covers instead. */
typedef struct
{
	gboolean armed;	   /* the button is down */
	gboolean frame;	   /* it went down below the rows */
	gboolean on;	   /* rows passed are selected, not deselected */
	gboolean moved;	   /* the pointer left the place of the press */
	double x, y;	   /* the press, in the coordinates of the whole list */
	double at_x, at_y; /* the pointer now, in those of its visible part */
	int from, last;	   /* the row of the press and the row passed last */
	GArray *kept;	   /* the selection a frame adds to */
	guint scroll;	   /* the list scrolls while the pointer is past its edge */
	guint hold;		   /* the button rests on a row */
} Sweep;

typedef struct
{
	GtkWidget *window, *info, *lock, *status, *tools, *view, *path, *menu, *history;
	GtkWidget *commands, *parent; /* the Lister menu and the menu of the parent, in the status bar */
	GtkWidget *bar;				  /* the buttons above the list (the Trash view) */
	GtkWidget *peek, *preview;	  /* the button of the preview and the preview beside the list */
	GtkTreeViewColumn *name_column;
	GtkCellRenderer *name_cell, *icon_cell;
	GtkListStore *model, *names; /* the rows, and the directories the path field completes to */
	GHashTable *icons;
	GIcon *folder, *drive, *assign;
	GdkRGBA stripe; /* the background of every second row */
	gboolean striped, reverse;
	int sorted;			  /* the field the list is sorted by, -1 for none */
	char *completed;	  /* the directory whose names the path field offers, as typed */
	char *completed_path; /* and as the file system names it */
	GPtrArray *recent;	  /* the directories the lister showed before, the latest first */
	GPtrArray *submenus;  /* the open menu at each depth while it is built */
	GdkEvent *menu_event; /* the press a menu was asked for */
	char *menu_path;	  /* file under the pointer when the row menu was requested */
	char *copy_label;
	int copy_id;
	GArray *selected;	  /* the selection DOpus knows, a byte for each row */
	char *directory;	  /* host path of the rows, NULL for none */
	Window shadow;
	unsigned long revision;
	guint state_idle; /* the state property waits to be written */
	unsigned int rows, tool_count, fields;
	char *longest[LISTER_FIELDS]; /* the longest text of each column but the name */
	double opacity;
	gboolean filling, shown, menu_picked, hold_selection;
	gboolean gone;			   /* the window was destroyed: its widgets take no more lines */
	gboolean busy;			   /* DOpus works on the lister and takes nothing done in the list */
	gboolean typing;		   /* the user changes the path field: it offers names */
	gboolean path_given;	   /* DOpus is setting the path field */
	gboolean editing;		   /* the user gives a row a new name */
	gboolean previews;		   /* the list is one whose files a preview can show */
	gboolean peeking;		   /* the user wants the preview */
	gboolean peek_set;		   /* ... and said so, or the window chose once */
	int name_rows;			   /* the most rows a name breaks into */
	int wrap_rows, wrap_width; /* the rows and the width the name cell breaks at now */
	unsigned int bar_count;
	unsigned int fills, updates; /* how often all rows came anew, and rows that changed in place */
	guint preview_timer;
	guint menu_timer; /* a menu was asked to come up */
	guint wrap_idle;  /* the name column has a new width */
	Sweep sweep;
	unsigned int list_flags; /* DIALOG_LIST_* of the rows */
} ListerWindow;

static void sweep_end(ListerWindow *lw);

/************************************ Lines ************************************/

static void lister_event(const char *format, ...) G_GNUC_PRINTF(1, 2);

/* A line of text for DOpus (DIALOGHOST_LINE) */
static void lister_event(const char *format, ...)
{
	char text[128], hex[2 * sizeof(text) + 1];
	va_list args;

	va_start(args, format);
	g_vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	chooser_encode(hex, text);
	printf("line %s\n", hex);
	fflush(stdout);
}

static void lister_code(int code)
{
	printf("code %d\n", code);
	fflush(stdout);
}

/* The next field of a line, without its escapes; *line moves past it */
static char *next_field(const char **line)
{
	GString *field = g_string_new(NULL);
	const char *p = *line;

	for (; *p && *p != '\t'; ++p)
	{
		char c = *p;

		if (c == '\\' && p[1])
		{
			++p;
			c = *p == 't' ? '\t' : *p == 'n' ? '\n' : *p;
		}
		g_string_append_c(field, c);
	}
	*line = *p ? p + 1 : p;
	char *valid = g_utf8_make_valid(field->str, field->len);
	g_string_free(field, TRUE);
	return valid;
}

static long next_number(const char **line)
{
	char *field = next_field(line);
	long number = strtol(field, NULL, 10);

	g_free(field);
	return number;
}

static unsigned int event_qualifiers(guint state)
{
	return (state & GDK_SHIFT_MASK ? QUAL_SHIFT : 0) | (state & GDK_CONTROL_MASK ? QUAL_CONTROL : 0) |
		   (state & GDK_MOD1_MASK ? QUAL_ALT : 0) | (state & GDK_SUPER_MASK ? QUAL_COMMAND : 0);
}

static unsigned int current_qualifiers(void)
{
	GdkModifierType state = 0;

	gtk_get_current_event_state(&state);
	return event_qualifiers(state);
}

/************************************ Shadow ************************************/

/* The Intuition window follows this one: its dialogs and its saved position
   keep their place. The window may close at any time. */
static void shadow_follow(ListerWindow *lw)
{
	GdkWindow *window = gtk_widget_get_window(lw->window);
	int x, y, width, height;

	if (!lw->shadow || !window || !GDK_IS_X11_WINDOW(window))
		return;
	gdk_window_get_origin(window, &x, &y);
	gtk_window_get_size(GTK_WINDOW(lw->window), &width, &height);
	GdkDisplay *display = gdk_window_get_display(window);
	gdk_x11_display_error_trap_push(display);
	XMoveResizeWindow(GDK_DISPLAY_XDISPLAY(display), lw->shadow, x, y, MAX(width, 1), MAX(height, 1));
	gdk_x11_display_error_trap_pop_ignored(display);
}

/* This window takes the _AXRT_WINDOW of the Intuition window, by which the
   dialogs of DOpus find the window they belong to, and the Intuition
   window leaves the screen in case its runtime mapped it. */
static void shadow_take(GtkWidget *widget, gpointer data)
{
	ListerWindow *lw = data;
	GdkWindow *window = gtk_widget_get_window(widget);
	Atom type, property;
	int format;
	unsigned long count, after;
	unsigned char *value = NULL;

	if (!lw->shadow || !GDK_IS_X11_WINDOW(window))
		return;
	GdkDisplay *display = gdk_window_get_display(window);
	Display *dpy = GDK_DISPLAY_XDISPLAY(display);
	property = XInternAtom(dpy, "_AXRT_WINDOW", False);
	gdk_x11_display_error_trap_push(display);
	XUnmapWindow(dpy, lw->shadow);
	if (XGetWindowProperty(
			dpy, lw->shadow, property, 0, 3, True, XA_CARDINAL, &type, &format, &count, &after, &value) == Success &&
		value && type == XA_CARDINAL && format == 32 && count == 3)
		XChangeProperty(dpy, GDK_WINDOW_XID(window), property, XA_CARDINAL, 32, PropModeReplace, value, 3);
	if (value)
		XFree(value);
	gdk_x11_display_error_trap_pop_ignored(display);
}

static gboolean lister_configure(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	(void)widget;
	(void)event;
	shadow_follow(data);
	return FALSE;
}

/************************************ State ************************************/

enum { STATE_ROWS = 200, STATE_HEIGHTS = 12, STATE_DELAY_MS = 80 };

static gboolean preview_shown(const ListerWindow *lw)
{
	return lw->previews && lw->peeking;
}

/* A row with its flags and its name, after the colour of its text when it
   has one of its own ("ink <row> <rrggbb> <opacity in percent>") */
static void state_row(GString *state, GtkTreeModel *model, GtkTreeIter *row, unsigned int index, gboolean selected)
{
	unsigned int flags = 0;
	char *name = NULL;
	GdkRGBA *ink = NULL;

	gtk_tree_model_get(model, row, COL_FLAGS, &flags, COL_NAME, &name, COL_INK, &ink, -1);
	flags = (flags & ~DIALOG_ROW_SELECTED) | (selected ? DIALOG_ROW_SELECTED : 0);
	if (ink)
		g_string_append_printf(state,
							   "ink %u %02x%02x%02x %d\n",
							   index,
							   (int)(ink->red * 255 + 0.5),
							   (int)(ink->green * 255 + 0.5),
							   (int)(ink->blue * 255 + 0.5),
							   (int)(ink->alpha * 100 + 0.5));
	g_string_append_printf(state, "row %u %s\n", flags, name ? name : "");
	g_clear_pointer(&ink, gdk_rgba_free);
	g_free(name);
}

/* The middle of a widget in the window: "<word> <x> <y>" and what follows */
static void state_part(ListerWindow *lw, GString *state, const char *word, GtkWidget *widget, const char *rest)
{
	int x, y;

	if (gtk_widget_get_mapped(widget) && gtk_widget_translate_coordinates(widget,
																		  lw->window,
																		  gtk_widget_get_allocated_width(widget) / 2,
																		  gtk_widget_get_allocated_height(widget) / 2,
																		  &x,
																		  &y))
		g_string_append_printf(state, "%s %d %d%s\n", word, x, y, rest);
}

/* The parts of the window a program may point at: the buttons of the
   status bar ("part <name> <x> <y>") and those above the list ("button <x>
   <y> <label>"), and how high the first rows are */
static void state_parts(ListerWindow *lw, GString *state)
{
	GList *buttons = gtk_container_get_children(GTK_CONTAINER(lw->bar));
	GdkRectangle cell;

	state_part(lw, state, "part preview", lw->peek, "");
	state_part(lw, state, "part commands", lw->commands, "");
	state_part(lw, state, "part parent", lw->parent, "");
	state_part(lw, state, "part lock", lw->lock, "");
	state_part(lw, state, "part status", lw->status, "");
	for (GList *button = buttons; button; button = button->next)
	{
		char *label = g_strconcat(" ", gtk_button_get_label(button->data), NULL);

		state_part(lw, state, "button", button->data, label);
		g_free(label);
	}
	g_list_free(buttons);
	g_string_append(state, "heights");
	for (unsigned int row = 0; row < MIN(lw->rows, STATE_HEIGHTS); ++row)
	{
		GtkTreePath *path = gtk_tree_path_new_from_indices(row, -1);

		gtk_tree_view_get_background_area(GTK_TREE_VIEW(lw->view), path, NULL, &cell);
		g_string_append_printf(state, " %d", cell.height);
		gtk_tree_path_free(path);
	}
	g_string_append_printf(state,
						   "\nfills %u\nupdates %u\nwrap %d\nediting %d\npreview %d ",
						   lw->fills,
						   lw->updates,
						   lw->name_rows,
						   lw->editing,
						   preview_shown(lw));
	dialog_preview_pane_state(lw->preview, state);
	g_string_append_c(state, '\n');
}

/* Where the first row is in the window and how high a row is, for a
   program that points at rows */
static void state_place(ListerWindow *lw, GString *state)
{
	GtkTreeView *view = GTK_TREE_VIEW(lw->view);
	GtkTreePath *first = gtk_tree_path_new_first();
	GdkRectangle cell;
	int x, y;

	gtk_tree_view_get_background_area(view, first, NULL, &cell);
	gtk_tree_view_convert_bin_window_to_widget_coords(view, cell.x, cell.y, &x, &y);
	if (lw->rows && gtk_widget_translate_coordinates(lw->view, lw->window, x, y, &x, &y))
		g_string_append_printf(state, "place %d %d %d\n", x, y, cell.height);
	gtk_tree_path_free(first);
}

/* The property _DOPUS_LISTER of the window tells other programs of the
   desktop what the lister shows: its status, path and columns, the number
   of its rows and tools, whether the rows are striped and open at one
   click, how many earlier directories and names to complete the path field
   has, whether DOpus is busy with the lister, the parts a program may
   point at, how often all rows came anew and how many rows changed in
   place, the rows a name breaks into, whether a name is being edited,
   the preview (shown or not, then dialog_preview_pane_state()), and its
   first rows with their flags (DIALOG_ROW_*) as they are selected now */
static gboolean state_write(gpointer data)
{
	ListerWindow *lw = data;
	GdkWindow *window = gtk_widget_get_window(lw->window);
	GtkTreeModel *model = GTK_TREE_MODEL(lw->model);
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	GString *state = g_string_new(NULL);
	GList *columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(lw->view));
	GtkTreeIter row;
	unsigned int count = 0;

	lw->state_idle = 0;
	g_string_append_printf(state,
						   "status %s\ninfo %s\npath %s\ntools %u\nrows %u\nselected %d\n"
						   "striped %d\nsingle %d\nhistory %u\nnames %d\nbusy %d\n",
						   gtk_button_get_label(GTK_BUTTON(lw->status)),
						   gtk_label_get_text(GTK_LABEL(lw->info)),
						   gtk_entry_get_text(GTK_ENTRY(lw->path)),
						   lw->tool_count,
						   lw->rows,
						   gtk_tree_selection_count_selected_rows(selection),
						   lw->striped,
						   gtk_tree_view_get_activate_on_single_click(GTK_TREE_VIEW(lw->view)),
						   lw->recent->len,
						   gtk_tree_model_iter_n_children(GTK_TREE_MODEL(lw->names), NULL),
						   lw->busy);
	for (GList *item = columns; item; item = item->next)
		g_string_append_printf(state,
							   "column %s%s\n",
							   gtk_tree_view_column_get_title(item->data),
							   !gtk_tree_view_column_get_sort_indicator(item->data)					   ? ""
							   : gtk_tree_view_column_get_sort_order(item->data) == GTK_SORT_ASCENDING ? " +"
																									   : " -");
	g_list_free(columns);
	state_place(lw, state);
	state_parts(lw, state);
	for (gboolean more = gtk_tree_model_get_iter_first(model, &row); more && count < STATE_ROWS;
		 more = gtk_tree_model_iter_next(model, &row), ++count)
		state_row(state, model, &row, count, gtk_tree_selection_iter_is_selected(selection, &row));
	if (window)
		gdk_property_change(window,
							gdk_atom_intern_static_string("_DOPUS_LISTER"),
							gdk_atom_intern_static_string("UTF8_STRING"),
							8,
							GDK_PROP_MODE_REPLACE,
							(const guchar *)state->str,
							state->len);
	g_string_free(state, TRUE);
	return G_SOURCE_REMOVE;
}

/* The state is written a little later: by then the list has laid out its
   new rows, and several changes in a row make one write */
static void state_changed(ListerWindow *lw)
{
	if (!lw->gone && !lw->state_idle)
		lw->state_idle = g_timeout_add(STATE_DELAY_MS, state_write, lw);
}

/************************************ Window ************************************/

static gboolean lister_delete(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	(void)widget;
	(void)event;
	(void)data;
	lister_code(DIALOG_LISTER_CLOSE);
	return TRUE;
}

/* A window that goes away some other way (its X window destroyed) closes
   its lister as well */
static void lister_destroyed(GtkWidget *widget, gpointer data)
{
	ListerWindow *lw = data;

	(void)widget;
	lw->gone = TRUE;
	g_clear_handle_id(&lw->state_idle, g_source_remove);
	g_clear_handle_id(&lw->preview_timer, g_source_remove);
	/* Not when DOpus ended the helper, which closes the window on its way out */
	if (gtk_main_level() > 0)
		lister_code(DIALOG_LISTER_CLOSE);
}

static void lister_active(GObject *window, GParamSpec *spec, gpointer data)
{
	(void)spec;
	(void)data;
	lister_code(gtk_window_is_active(GTK_WINDOW(window)) ? DIALOG_LISTER_ACTIVE : DIALOG_LISTER_INACTIVE);
}

static void lister_free(gpointer data)
{
	ListerWindow *lw = data;

	if (lw->state_idle)
		g_source_remove(lw->state_idle);
	if (lw->preview_timer)
		g_source_remove(lw->preview_timer);
	if (lw->menu_timer)
		g_source_remove(lw->menu_timer);
	if (lw->wrap_idle)
		g_source_remove(lw->wrap_idle);
	sweep_end(lw);
	g_clear_object(&lw->model);
	g_clear_object(&lw->names);
	g_clear_object(&lw->folder);
	g_clear_object(&lw->drive);
	g_clear_object(&lw->assign);
	g_free(lw->completed);
	g_free(lw->completed_path);
	g_ptr_array_free(lw->recent, TRUE);
	if (lw->history)
		gtk_widget_destroy(lw->history);
	for (int field = 0; field < LISTER_FIELDS; ++field)
		g_free(lw->longest[field]);
	g_hash_table_destroy(lw->icons);
	g_ptr_array_free(lw->submenus, TRUE);
	g_array_free(lw->selected, TRUE);
	g_clear_pointer(&lw->menu_event, gdk_event_free);
	g_free(lw->menu_path);
	g_free(lw->copy_label);
	g_free(lw->directory);
	g_free(lw);
}

/************************************ Status ************************************/

static gboolean info_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	(void)widget;
	(void)data;
	if (event->button != 1 || event->type != GDK_BUTTON_PRESS)
		return FALSE;
	lister_event("n %u", event_qualifiers(event->state));
	return TRUE;
}

/* The menus of the status bar have their own item numbers. None of
   them refers to the file of an earlier row menu. */
static void bar_menu_clicked(GtkButton *button, gpointer data)
{
	ListerWindow *lw = data;

	g_clear_pointer(&lw->menu_path, g_free);
	g_clear_pointer(&lw->menu_event, gdk_event_free);
	lw->menu_event = gtk_get_current_event();
	lister_event("%s", (const char *)g_object_get_data(G_OBJECT(button), "event"));
}

static void lock_toggled(GtkToggleButton *button, gpointer data)
{
	ListerWindow *lw = data;

	if (!lw->filling)
		lister_event("k %d", gtk_toggle_button_get_active(button));
}

/* "<word>\t<state>\t<buttons>\t<information>": the state (DialogListerState)
   gives the button the colour of a source or a destination; the buttons
   are DIALOG_STATUS_* */
static void show_status(ListerWindow *lw, const char *line)
{
	static const char *const classes[] = {"off", "source", "dest", "busy"};
	char *word = next_field(&line);
	long state = next_number(&line);
	unsigned int buttons = next_number(&line);
	gboolean lock = (buttons & DIALOG_STATUS_LOCK) != 0;
	char *info = next_field(&line);
	GtkStyleContext *style = gtk_widget_get_style_context(lw->status);

	gtk_button_set_label(GTK_BUTTON(lw->status), word);
	gtk_label_set_text(GTK_LABEL(lw->info), info);
	for (unsigned int i = 0; i < G_N_ELEMENTS(classes); ++i)
		gtk_style_context_remove_class(style, classes[i]);
	gtk_style_context_add_class(style, classes[CLAMP(state, 0, (long)G_N_ELEMENTS(classes) - 1)]);
	lw->filling = TRUE;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(lw->lock), lock);
	lw->filling = FALSE;
	gtk_widget_set_visible(lw->commands, (buttons & DIALOG_STATUS_COMMANDS) != 0);
	g_free(word);
	g_free(info);
}

/************************************ Toolbar ************************************/

static void tool_send(int index, int kind)
{
	printf("button %d\n", 4 * index + kind);
	fflush(stdout);
}

/* The middle and the right button on a tool, and the left one with Shift
   for the middle; the left button alone goes through "clicked", so the
   keyboard and the menu of the tools that do not fit reach it too */
static gboolean tool_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	(void)widget;
	if (event->type != GDK_BUTTON_PRESS)
		return FALSE;
	if (event->button == 2 || (event->button == 1 && (event->state & GDK_SHIFT_MASK)))
		tool_send(GPOINTER_TO_INT(data), DIALOG_PANEL_MIDDLE);
	else if (event->button == 3)
		tool_send(GPOINTER_TO_INT(data), DIALOG_PANEL_SECONDARY);
	else
		return FALSE;
	return TRUE;
}

static void tool_clicked(GtkToolButton *button, gpointer data)
{
	(void)button;
	tool_send(GPOINTER_TO_INT(data), DIALOG_PANEL_PRIMARY);
}

static GdkPixbuf *tool_image(const char *file)
{
	GdkPixbuf *image = NULL;
	char *bytes;
	gsize length;

	if (!*file || !g_file_get_contents(file, &bytes, &length, NULL))
		return NULL;
	image = dialog_ilbm_decode((const guint8 *)bytes, length);
	g_free(bytes);
	return image ? image : gdk_pixbuf_new_from_file(file, NULL);
}

/* "<image file>\t<name>": a tool with the image DOpus has for it. A button
   without a function keeps its place */
static void add_tool(ListerWindow *lw, const char *line)
{
	char *file = next_field(&line), *name = next_field(&line);
	GdkPixbuf *image = tool_image(file);
	GtkToolItem *tool = gtk_tool_button_new(image ? gtk_image_new_from_pixbuf(image) : NULL, name);

	gtk_tool_item_set_is_important(tool, !image);
	gtk_widget_set_sensitive(GTK_WIDGET(tool), *file || *name);
	gtk_tool_item_set_tooltip_text(tool, name);
	g_signal_connect(tool, "clicked", G_CALLBACK(tool_clicked), GINT_TO_POINTER(lw->tool_count));
	g_signal_connect(gtk_bin_get_child(GTK_BIN(tool)),
					 "button-press-event",
					 G_CALLBACK(tool_press),
					 GINT_TO_POINTER(lw->tool_count));
	gtk_toolbar_insert(GTK_TOOLBAR(lw->tools), tool, -1);
	++lw->tool_count;
	g_clear_object(&image);
	g_free(file);
	g_free(name);
}

static void destroy_child(GtkWidget *child, gpointer data)
{
	(void)data;
	gtk_widget_destroy(child);
}

/************************************ Editing a name ************************************/

/* The name of a row opens for editing; not a line of a device list, and
   not while DOpus works on the list */
static gboolean edit_row(ListerWindow *lw, int row)
{
	GtkTreeIter iter;
	unsigned int flags = DIALOG_ROW_PLAIN;
	GtkTreePath *path;

	if (!lw->directory || lw->busy || !lw->name_cell || row < 0 || (unsigned int)row >= lw->rows)
		return FALSE;
	path = gtk_tree_path_new_from_indices(row, -1);
	if (gtk_tree_model_get_iter(GTK_TREE_MODEL(lw->model), &iter, path))
		gtk_tree_model_get(GTK_TREE_MODEL(lw->model), &iter, COL_FLAGS, &flags, -1);
	gboolean named = !(flags & (DIALOG_ROW_PLAIN | DIALOG_ROW_DEVICE | DIALOG_ROW_ASSIGN));
	if (named)
	{
		/* The cell takes edits for this start alone: a click on a name
		   must not open it */
		g_object_set(lw->name_cell, "editable", TRUE, NULL);
		lw->hold_selection = TRUE;
		gtk_tree_view_set_cursor_on_cell(GTK_TREE_VIEW(lw->view), path, lw->name_column, lw->name_cell, TRUE);
		lw->hold_selection = FALSE;
		g_object_set(lw->name_cell, "editable", FALSE, NULL);
	}
	gtk_tree_path_free(path);
	return named;
}

/* The name without its suffix is selected, to be typed over */
static gboolean edit_select_stem(gpointer data)
{
	GtkEntry *entry = data;
	const char *text = gtk_entry_get_text(entry);
	const char *dot = strrchr(text, '.');

	if (gtk_widget_get_realized(GTK_WIDGET(entry)) && dot && dot != text)
		gtk_editable_select_region(GTK_EDITABLE(entry), 0, g_utf8_pointer_to_offset(text, dot));
	g_object_unref(entry);
	return G_SOURCE_REMOVE;
}

static void edit_started(GtkCellRenderer *cell, GtkCellEditable *editable, const char *path, gpointer data)
{
	ListerWindow *lw = data;

	(void)cell;
	(void)path;
	lw->editing = TRUE;
	state_changed(lw);
	if (GTK_IS_ENTRY(editable))
		g_idle_add(edit_select_stem, g_object_ref(editable));
}

static void edit_canceled(GtkCellRenderer *cell, gpointer data)
{
	ListerWindow *lw = data;

	(void)cell;
	lw->editing = FALSE;
	state_changed(lw);
}

/* A new name for a row: DOpus renames the file ("action <row> <revision
   and name in hex>") and sends the rows again */
static void edit_done(GtkCellRendererText *cell, const char *path, const char *text, gpointer data)
{
	ListerWindow *lw = data;
	GtkTreeIter iter;
	char *old = NULL;

	(void)cell;
	lw->editing = FALSE;
	state_changed(lw);
	if (!gtk_tree_model_get_iter_from_string(GTK_TREE_MODEL(lw->model), &iter, path))
		return;
	gtk_tree_model_get(GTK_TREE_MODEL(lw->model), &iter, COL_NAME, &old, -1);
	if (*text && !strchr(text, '/') && strlen(text) <= NAME_MAX && g_strcmp0(text, old))
	{
		char *line = g_strdup_printf("%lu %s", lw->revision, text);
		char *hex = g_malloc(2 * strlen(line) + 1);

		chooser_encode(hex, line);
		printf("action %s %s\n", path, hex);
		fflush(stdout);
		g_free(hex);
		g_free(line);
	}
	g_free(old);
}

/************************************ Columns ************************************/

/* GTK supplies the text colour of a selected row. Fade the cells together
   over the row background, including icons and wrapped names. */
typedef struct
{
	GtkCellAreaBox parent;
	ListerWindow *lister; /* only the name column has icons */
	guint64 icon_revision;
	gboolean cut;
} ListerCells;

typedef GtkCellAreaBoxClass ListerCellsClass;

G_DEFINE_TYPE(ListerCells, lister_cells, GTK_TYPE_CELL_AREA_BOX)

static void cells_apply(GtkCellArea *area, GtkTreeModel *model, GtkTreeIter *iter, gboolean expander, gboolean expanded)
{
	ListerCells *cells = (ListerCells *)area;
	unsigned int flags;

	gtk_tree_model_get(model, iter, COL_FLAGS, &flags, -1);
	cells->cut = (flags & DIALOG_ROW_CUT) != 0;
	if (cells->lister)
		gtk_tree_model_get(model, iter, COL_ICON_REVISION, &cells->icon_revision, -1);
	GTK_CELL_AREA_CLASS(lister_cells_parent_class)->apply_attributes(area, model, iter, expander, expanded);
}

/* GTK measures rows outside the viewport too. Only request the application
   icon when it actually paints a cell, after applying the row's theme icon. */
static void application_icon(ListerCells *cells)
{
	ListerWindow *lw = cells->lister;
	g_autofree char *name = NULL;
	int size = 16;

	g_object_get(lw->name_cell, "text", &name, NULL);
	g_autofree char *path = g_build_filename(lw->directory, name, NULL);
	gtk_icon_size_lookup(GTK_ICON_SIZE_MENU, &size, NULL);
	cairo_surface_t *image = dialog_preview_pane_icon(lw->preview, path, size, cells->icon_revision);
	if (image)
	{
		g_object_set(lw->icon_cell, "surface", image, NULL);
		cairo_surface_destroy(image);
	}
}

static void cells_render(GtkCellArea *area,
						 GtkCellAreaContext *context,
						 GtkWidget *widget,
						 cairo_t *cr,
						 const GdkRectangle *background,
						 const GdkRectangle *cell,
						 GtkCellRendererState flags,
						 gboolean focus)
{
	ListerCells *cells = (ListerCells *)area;
	gboolean cut = cells->cut;

	if (cells->icon_revision)
		application_icon(cells);
	if (cut)
	{
		cairo_save(cr);
		gdk_cairo_rectangle(cr, background);
		cairo_clip(cr);
		cairo_push_group(cr);
	}
	GTK_CELL_AREA_CLASS(lister_cells_parent_class)->render(area, context, widget, cr, background, cell, flags, focus);
	if (cut)
	{
		cairo_pop_group_to_source(cr);
		cairo_paint_with_alpha(cr, 0.5);
		cairo_restore(cr);
	}
}

static void lister_cells_class_init(ListerCellsClass *class)
{
	GtkCellAreaClass *area = GTK_CELL_AREA_CLASS(class);

	area->apply_attributes = cells_apply;
	area->render = cells_render;
}

static void lister_cells_init(ListerCells *cells)
{
	cells->cut = FALSE;
}

static void column_clicked(GtkTreeViewColumn *column, gpointer data)
{
	(void)data;
	lister_event("o %d %u", GPOINTER_TO_INT(g_object_get_data(G_OBJECT(column), "field")), current_qualifiers());
}

/* The names break at the width their column has now. The rows are
   measured again only when that changes: asking for it resets the width of
   the column, which then tells of a new width once more */
static void wrap_names(ListerWindow *lw)
{
	int icon = 16, width = 0;

	if (!lw->name_cell)
		return;
	gtk_icon_size_lookup(GTK_ICON_SIZE_MENU, &icon, NULL);
	/* The room of the text: the column without the icon and the frame of
	   the cell, a little less than GTK may leave it */
	if (lw->name_rows > 1)
		width = MAX(gtk_tree_view_column_get_width(lw->name_column) - icon - 2 * CELL_PAD - 6, 0);
	if (width == lw->wrap_width && lw->name_rows == lw->wrap_rows)
		return;
	lw->wrap_width = width;
	lw->wrap_rows = lw->name_rows;
	dialog_name_cell_wrap(lw->name_cell, lw->name_rows, width);
	gtk_tree_view_column_queue_resize(lw->name_column);
}

static gboolean wrap_later(gpointer data)
{
	ListerWindow *lw = data;

	lw->wrap_idle = 0;
	wrap_names(lw);
	return G_SOURCE_REMOVE;
}

/* The column got its width while the list was laid out: rows asked to be
   measured again then are not, so the names break once that is over */
static void name_width_changed(GObject *column, GParamSpec *spec, gpointer data)
{
	ListerWindow *lw = data;

	(void)column;
	(void)spec;
	if (!lw->wrap_idle)
		lw->wrap_idle = g_idle_add(wrap_later, lw);
}

static void name_column(ListerWindow *lw, GtkTreeViewColumn *column)
{
	ListerCells *cells = (ListerCells *)gtk_cell_layout_get_area(GTK_CELL_LAYOUT(column));
	GtkCellRenderer *icon = gtk_cell_renderer_pixbuf_new();
	GtkCellRenderer *text = dialog_name_cell_new();

	cells->lister = lw;
	g_object_set(icon, "xpad", CELL_PAD, "ypad", ROW_PAD, "yalign", 0.0, NULL);
	g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END, "ypad", ROW_PAD, "yalign", 0.0, NULL);
	lw->name_column = column;
	lw->name_cell = text;
	lw->icon_cell = icon;
	g_signal_connect(text, "editing-started", G_CALLBACK(edit_started), lw);
	g_signal_connect(text, "editing-canceled", G_CALLBACK(edit_canceled), lw);
	g_signal_connect(text, "edited", G_CALLBACK(edit_done), lw);
	g_signal_connect(column, "notify::width", G_CALLBACK(name_width_changed), lw);
	gtk_tree_view_column_pack_start(column, icon, FALSE);
	gtk_tree_view_column_pack_start(column, text, TRUE);
	gtk_tree_view_column_set_attributes(column, icon, "gicon", COL_ICON, "cell-background-rgba", COL_STRIPE, NULL);
	gtk_tree_view_column_set_attributes(
		column, text, "text", COL_NAME, "foreground-rgba", COL_INK, "cell-background-rgba", COL_STRIPE, NULL);
	gtk_tree_view_column_set_expand(column, TRUE);
	gtk_tree_view_column_set_min_width(column, 120);
	gtk_tree_view_set_search_column(GTK_TREE_VIEW(lw->view), COL_NAME);
}

/* "<field>:<right>:<title>": the field of DOpus (0 is the name) and
   whether it is right justified */
static void add_column(ListerWindow *lw, const char *text)
{
	int field = 0, right = 0, used = 0;

	if (sscanf(text, "%d:%d:%n", &field, &right, &used) != 2 || !used || lw->fields >= LISTER_FIELDS)
		return;
	GtkTreeViewColumn *column = gtk_tree_view_column_new_with_area(g_object_new(lister_cells_get_type(), NULL));
	gtk_tree_view_column_set_title(column, text + used);
	gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
	gtk_tree_view_column_set_resizable(column, TRUE);
	gtk_tree_view_column_set_clickable(column, TRUE);
	if (field == 0)
		name_column(lw, column);
	else
	{
		GtkCellRenderer *cell = dialog_name_cell_new();

		g_object_set(cell,
					 "xalign",
					 right ? 1.0 : 0.0,
					 "ellipsize",
					 PANGO_ELLIPSIZE_END,
					 "xpad",
					 CELL_PAD,
					 "ypad",
					 ROW_PAD,
					 "yalign",
					 0.0,
					 NULL);
		gtk_tree_view_column_pack_start(column, cell, TRUE);
		/* The texts of the columns other than the name come in their order */
		gtk_tree_view_column_set_attributes(column,
											cell,
											"text",
											COL_FIELD + lw->fields,
											"foreground-rgba",
											COL_INK,
											"cell-background-rgba",
											COL_STRIPE,
											NULL);
		g_object_set_data(G_OBJECT(column), "text", GINT_TO_POINTER(lw->fields + 1));
		++lw->fields;
	}
	g_object_set_data(G_OBJECT(column), "field", GINT_TO_POINTER(field));
	g_signal_connect(column, "clicked", G_CALLBACK(column_clicked), NULL);
	gtk_tree_view_append_column(GTK_TREE_VIEW(lw->view), column);
}

/* The title of the column the list is sorted by shows the order. The list
   forgets it whenever its rows change, so it is marked again then */
static void mark_sorted(ListerWindow *lw)
{
	GList *columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(lw->view));

	for (GList *item = columns; item; item = item->next)
	{
		gboolean sorted = lw->sorted >= 0 && GPOINTER_TO_INT(g_object_get_data(item->data, "field")) == lw->sorted;

		gtk_tree_view_column_set_sort_indicator(item->data, sorted);
		gtk_tree_view_column_set_sort_order(item->data, lw->reverse ? GTK_SORT_DESCENDING : GTK_SORT_ASCENDING);
	}
	g_list_free(columns);
}

/* A column is as wide as its longest text and its title, until the user
   gives it a width of their own */
static void fit_columns(ListerWindow *lw)
{
	GList *columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(lw->view));

	for (GList *item = columns; item; item = item->next)
	{
		GtkTreeViewColumn *column = item->data;
		int field = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(column), "text"));
		int fitted = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(column), "fitted"));
		int width, title;

		if (!field || (fitted && gtk_tree_view_column_get_fixed_width(column) != fitted))
			continue;
		PangoLayout *layout = gtk_widget_create_pango_layout(lw->view, lw->longest[field - 1]);
		pango_layout_get_pixel_size(layout, &width, NULL);
		pango_layout_set_text(layout, gtk_tree_view_column_get_title(column), -1);
		pango_layout_get_pixel_size(layout, &title, NULL);
		g_object_unref(layout);
		width = MAX(width, title + 16) + 2 * CELL_PAD + 8;
		gtk_tree_view_column_set_fixed_width(column, width);
		g_object_set_data(G_OBJECT(column), "fitted", GINT_TO_POINTER(width));
	}
	g_list_free(columns);
}

/* "<sorted field>\t<reverse>\t<column>..." */
static void show_columns(ListerWindow *lw, const char *line)
{
	GList *old = gtk_tree_view_get_columns(GTK_TREE_VIEW(lw->view));

	lw->sorted = next_number(&line);
	lw->reverse = next_number(&line) != 0;

	for (GList *column = old; column; column = column->next)
		gtk_tree_view_remove_column(GTK_TREE_VIEW(lw->view), column->data);
	g_list_free(old);
	lw->fields = 0;
	lw->name_column = NULL;
	lw->name_cell = lw->icon_cell = NULL;
	/* A new name cell has one row for a name */
	lw->wrap_rows = 1;
	lw->wrap_width = 0;
	while (*line)
	{
		char *column = next_field(&line);

		add_column(lw, column);
		g_free(column);
	}
	wrap_names(lw);
}

/* The Linux name of a row as shown, without opening the file again. */
static char *row_file(ListerWindow *lw, GtkTreePath *row)
{
	GtkTreeModel *model = GTK_TREE_MODEL(lw->model);
	GtkTreeIter iter;
	char *name, *path;

	if (!lw->directory || !row || !gtk_tree_model_get_iter(model, &iter, row))
		return NULL;
	gtk_tree_model_get(model, &iter, COL_NAME, &name, -1);
	path = g_build_filename(lw->directory, name, NULL);
	g_free(name);
	return path;
}

/************************************ Preview ************************************/

enum { PREVIEW_FILES_MAX = 32 };

static void preview_ready(gpointer data, gboolean row_icons)
{
	ListerWindow *lw = data;

	if (lw->gone)
		return;
	if (row_icons)
		gtk_widget_queue_draw(lw->view);
	else
		state_changed(lw);
}

/* The preview shows the files selected now */
static gboolean preview_update(gpointer data)
{
	ListerWindow *lw = data;
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	GList *rows = preview_shown(lw) && lw->directory ? gtk_tree_selection_get_selected_rows(selection, NULL) : NULL;
	GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);

	lw->preview_timer = 0;
	for (GList *row = rows; row && paths->len < PREVIEW_FILES_MAX; row = row->next)
	{
		char *path = row_file(lw, row->data);

		if (path)
			g_ptr_array_add(paths, path);
	}
	g_ptr_array_add(paths, NULL);
	dialog_preview_pane_show(lw->preview, (char **)paths->pdata, g_list_length(rows));
	g_ptr_array_free(paths, TRUE);
	g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);
	state_changed(lw);
	return G_SOURCE_REMOVE;
}

/* The selection changed: the preview follows once it has settled */
static void preview_changed(ListerWindow *lw)
{
	if (!lw->preview_timer)
		lw->preview_timer = g_timeout_add(PREVIEW_DELAY_MS, preview_update, lw);
}

/* The preview and its button are there for a list of files; a window
   wide enough opens with the preview, a narrow one without */
static void preview_apply(ListerWindow *lw)
{
	if (lw->previews && !lw->peek_set)
	{
		int width = 0;

		gtk_window_get_size(GTK_WINDOW(lw->window), &width, NULL);
		lw->peeking = width >= PREVIEW_WINDOW_MIN;
		lw->peek_set = TRUE;
	}
	lw->filling = TRUE;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(lw->peek), lw->peeking);
	lw->filling = FALSE;
	gtk_widget_set_visible(lw->peek, lw->previews);
	gtk_widget_set_visible(lw->preview, preview_shown(lw));
	preview_changed(lw);
}

static void peek_toggled(GtkToggleButton *button, gpointer data)
{
	ListerWindow *lw = data;

	if (lw->filling)
		return;
	lw->peeking = gtk_toggle_button_get_active(button);
	lw->peek_set = TRUE;
	preview_apply(lw);
}

/* "<word>\t<word>...": the words of the preview in the language of DOpus */
static void show_words(ListerWindow *lw, const char *line)
{
	GPtrArray *words = g_ptr_array_new_with_free_func(g_free);

	while (*line)
		g_ptr_array_add(words, next_field(&line));
	g_ptr_array_add(words, NULL);
	dialog_preview_pane_words(lw->preview, (char **)words->pdata);
	g_ptr_array_free(words, TRUE);
}

/************************************ Rows ************************************/

static GIcon *file_icon(ListerWindow *lw, const char *name)
{
	char *type = g_content_type_guess(name, NULL, 0, NULL);
	GIcon *icon = g_hash_table_lookup(lw->icons, type);

	if (!icon)
	{
		icon = g_content_type_get_icon(type);
		g_hash_table_insert(lw->icons, type, icon);
	}
	else
		g_free(type);
	return icon;
}

static GIcon *row_icon(ListerWindow *lw, unsigned int flags, const char *name)
{
	if (flags & DIALOG_ROW_PLAIN)
		return NULL;
	if (flags & DIALOG_ROW_DIR)
		return lw->folder;
	if (flags & DIALOG_ROW_ASSIGN)
		return lw->assign;
	return flags & DIALOG_ROW_DEVICE ? lw->drive : file_icon(lw, name);
}

/* A name breaks into up to that many rows; with one row for every name
   the list knows the height of its rows without asking each */
static void set_name_rows(ListerWindow *lw, long rows)
{
	rows = CLAMP(rows, 1, 16);
	if (rows == lw->name_rows)
		return;
	lw->name_rows = rows;
	gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(lw->view), rows == 1);
	wrap_names(lw);
}

/* "<revision>\t<opacity of dimmed rows>\t<flags>\t<name rows>\t<directory>":
   new rows follow; the flags are DIALOG_LIST_* */
static void begin_rows(ListerWindow *lw, const char *line)
{
	lw->revision = next_number(&line);
	long opacity = next_number(&line);
	unsigned int list = next_number(&line);
	long name_rows = next_number(&line);
	GtkStyleContext *style = gtk_widget_get_style_context(lw->view);
	GdkRGBA text;

	sweep_end(lw);
	dialog_preview_pane_reset_icons(lw->preview);
	++lw->fills;
	lw->list_flags = list;
	set_name_rows(lw, name_rows);
	lw->opacity = CLAMP(opacity, 0, 100) / 100.0;
	/* A stripe is the colour of the text, thin over the background of the list */
	lw->striped = (list & DIALOG_LIST_STRIPED) != 0;
	gtk_style_context_get_color(style, GTK_STATE_FLAG_NORMAL, &text);
	lw->stripe = text;
	lw->stripe.alpha = 0.05;
	gtk_tree_view_set_activate_on_single_click(GTK_TREE_VIEW(lw->view), (list & DIALOG_LIST_SINGLE_CLICK) != 0);
	g_free(lw->directory);
	lw->directory = next_field(&line);
	if (lw->directory[0] != '/')
		g_clear_pointer(&lw->directory, g_free);
	lw->previews = lw->directory && (list & DIALOG_LIST_PREVIEW);
	lw->filling = TRUE;
	gtk_tree_view_set_model(GTK_TREE_VIEW(lw->view), NULL);
	gtk_list_store_clear(lw->model);
	g_array_set_size(lw->selected, 0);
	lw->rows = 0;
	for (int field = 0; field < LISTER_FIELDS; ++field)
		g_clear_pointer(&lw->longest[field], g_free);
}

/* The colour of the text of a row: the one DOpus gives the entry ("rrggbb",
   "-" for none), thinner for a dimmed row; FALSE for the colour of the
   desktop */
static gboolean row_ink(ListerWindow *lw, unsigned int flags, const char *colour, GdkRGBA *ink)
{
	unsigned int red, green, blue;

	if (sscanf(colour, "%2x%2x%2x", &red, &green, &blue) == 3)
	{
		ink->red = red / 255.0;
		ink->green = green / 255.0;
		ink->blue = blue / 255.0;
		ink->alpha = 1.0;
	}
	else if (flags & DIALOG_ROW_DIM)
		gtk_style_context_get_color(gtk_widget_get_style_context(lw->view), GTK_STATE_FLAG_NORMAL, ink);
	else
		return FALSE;
	if (flags & DIALOG_ROW_DIM)
		ink->alpha *= lw->opacity;
	return TRUE;
}

/* A change of size or date can mean a new icon. Selection, Cut and
   colours do not affect the fields following the name. */
static guint64 icon_revision(const ListerWindow *lw, unsigned int flags, const char *name, const char *fields)
{
	if (!lw->directory || (flags & (DIALOG_ROW_PLAIN | DIALOG_ROW_DIR | DIALOG_ROW_DEVICE | DIALOG_ROW_ASSIGN)) ||
		!previewicons_candidate(name))
		return 0;
	return (guint64)g_str_hash(fields) + 1;
}

/* "<flags>\t<colour>\t<name>\t<field>...", the fields of the columns after
   the name: what a row shows. Is one of its texts the longest of its
   column so far? */
static gboolean row_values(ListerWindow *lw, GtkTreeIter *row, unsigned int index, const char *line)
{
	unsigned int flags = next_number(&line);
	char *ink = next_field(&line);
	char *name = next_field(&line);
	GdkRGBA text, *colour = row_ink(lw, flags, ink, &text) ? &text : NULL;
	gboolean longer = FALSE;

	gtk_list_store_set(lw->model,
					   row,
					   COL_ICON,
					   row_icon(lw, flags, name),
					   COL_ICON_REVISION,
					   icon_revision(lw, flags, name, line),
					   COL_FLAGS,
					   flags,
					   COL_INK,
					   colour,
					   COL_STRIPE,
					   lw->striped && (index & 1) ? &lw->stripe : NULL,
					   COL_NAME,
					   name,
					   -1);
	for (unsigned int field = 0; field < lw->fields; ++field)
	{
		char *value = next_field(&line);

		gtk_list_store_set(lw->model, row, COL_FIELD + field, *value ? value : NULL, -1);
		if (!lw->longest[field] || g_utf8_strlen(value, -1) > g_utf8_strlen(lw->longest[field], -1))
		{
			g_free(lw->longest[field]);
			lw->longest[field] = value;
			longer = TRUE;
		}
		else
			g_free(value);
	}
	g_free(ink);
	g_free(name);
	return longer;
}

/* One more of the rows that come anew, with its selection */
static void add_row(ListerWindow *lw, const char *line)
{
	guint8 selected = (strtoul(line, NULL, 10) & DIALOG_ROW_SELECTED) != 0;
	GtkTreeIter row;

	gtk_list_store_append(lw->model, &row);
	row_values(lw, &row, lw->rows, line);
	g_array_append_val(lw->selected, selected);
	++lw->rows;
}

/* "<revision>\t<row>\t" and what that row shows now: the other rows, the
   selection and the place of the list stay */
static void set_row(ListerWindow *lw, const char *line)
{
	unsigned long revision = next_number(&line);
	long index = next_number(&line);
	GtkTreeIter row;

	if (revision != lw->revision || lw->filling ||
		!gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(lw->model), &row, NULL, index))
		return;
	++lw->updates;
	if (row_values(lw, &row, index, line))
		fit_columns(lw);
}

/* The list selects the rows of an array, which has a byte for each row */
static void select_rows(ListerWindow *lw, const GArray *rows)
{
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	GtkTreePath *from = NULL;

	gtk_tree_selection_unselect_all(selection);
	for (unsigned int row = 0; row <= rows->len; ++row)
	{
		gboolean on = row < rows->len && g_array_index(rows, guint8, row);

		if (on && !from)
			from = gtk_tree_path_new_from_indices(row, -1);
		else if (!on && from)
		{
			GtkTreePath *to = gtk_tree_path_new_from_indices(row - 1, -1);

			gtk_tree_selection_select_range(selection, from, to);
			gtk_tree_path_free(to);
			g_clear_pointer(&from, gtk_tree_path_free);
		}
	}
}

static gboolean restore_scroll(gpointer data)
{
	GtkWidget *view = data;
	GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view));
	double *value = g_object_get_data(G_OBJECT(view), "scroll");

	if (value)
		gtk_adjustment_set_value(scroll, MIN(*value, gtk_adjustment_get_upper(scroll)));
	g_object_set_data(G_OBJECT(view), "scroll", NULL);
	g_object_unref(view);
	return G_SOURCE_REMOVE;
}

/* The rows are in: the list shows them where it was */
static void end_rows(ListerWindow *lw)
{
	GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(lw->view));
	double *value = g_new(double, 1);

	*value = gtk_adjustment_get_value(scroll);
	gtk_tree_view_set_model(GTK_TREE_VIEW(lw->view), GTK_TREE_MODEL(lw->model));
	gtk_tree_view_set_search_column(GTK_TREE_VIEW(lw->view), COL_NAME);
	fit_columns(lw);
	mark_sorted(lw);
	select_rows(lw, lw->selected);
	lw->filling = FALSE;
	preview_apply(lw);
	g_object_set_data_full(G_OBJECT(lw->view), "scroll", value, g_free);
	g_idle_add(restore_scroll, g_object_ref(lw->view));
}

/* "<revision>\t<from>-<to>,...": the rows DOpus has selected */
static void show_selection(ListerWindow *lw, const char *line)
{
	if ((unsigned long)next_number(&line) != lw->revision)
		return;
	memset(lw->selected->data, 0, lw->selected->len);
	while (*line)
	{
		char *end;
		unsigned long from = strtoul(line, &end, 10), to = from;

		if (end == line)
			break;
		if (*end == '-')
			to = strtoul(end + 1, &end, 10);
		for (; from <= to && from < lw->selected->len; ++from)
			g_array_index(lw->selected, guint8, from) = 1;
		line = *end == ',' ? end + 1 : end;
	}
	lw->filling = TRUE;
	select_rows(lw, lw->selected);
	lw->filling = FALSE;
	preview_changed(lw);
}

/* Tells DOpus the rows whose selection the user changed, in runs */
static void selection_changed(GtkTreeSelection *selection, gpointer data)
{
	ListerWindow *lw = data;
	unsigned int count = lw->selected->len, run = count; /* no run of changed rows yet */
	gboolean changed = FALSE;

	if (lw->filling || !count)
		return;
	guint8 *now = g_malloc0(count);
	GList *rows = gtk_tree_selection_get_selected_rows(selection, NULL);
	for (GList *row = rows; row; row = row->next)
	{
		unsigned int index = gtk_tree_path_get_indices(row->data)[0];

		if (index < count)
			now[index] = 1;
	}
	g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);
	for (unsigned int row = 0; row <= count; ++row)
	{
		gboolean differs = row < count && now[row] != g_array_index(lw->selected, guint8, row);

		/* A run ends where the rows stop changing or change the other way */
		if (run < count && (!differs || now[row] != now[run]))
		{
			lister_event("s %lu %d %u %u", lw->revision, now[run], run, row - 1);
			changed = TRUE;
			run = count;
		}
		if (differs && run == count)
			run = row;
	}
	memcpy(lw->selected->data, now, count);
	g_free(now);
	state_changed(lw);
	preview_changed(lw);
	if (changed)
		lister_event("S %lu", lw->revision);
}

/* The rows may have moved in the window: the state tells their place */
static void view_resized(GtkWidget *view, GtkAllocation *allocation, gpointer data)
{
	(void)view;
	(void)allocation;
	state_changed(data);
}

static void row_activated(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *column, gpointer data)
{
	ListerWindow *lw = data;

	(void)view;
	(void)column;
	lister_event("a %lu %d %u", lw->revision, gtk_tree_path_get_indices(path)[0], current_qualifiers());
}

/************************************ Menu ************************************/

/* "<id>\t<label>": identify Copy Path even in a translated menu. */
static void copy_command(ListerWindow *lw, const char *line)
{
	lw->copy_id = next_number(&line);
	g_free(lw->copy_label);
	lw->copy_label = next_field(&line);
}

/* DOpus owns the clipboard so the path survives closing this helper. */
static void copy_path(GtkMenuItem *item, gpointer data)
{
	const char *path = data;
	char hex[CHOOSER_PATH_HEX];

	(void)item;
	if (!path || strlen(path) >= CHOOSER_PATH_BYTES)
		return;
	chooser_encode(hex, path);
	printf("action %d %s\n", DIALOG_LISTER_COPY_PATH, hex);
	fflush(stdout);
}

/* DOpus waits for the answer to a menu: no choice, told once */
static gboolean menu_none(gpointer data)
{
	ListerWindow *lw = data;

	if (!lw->menu_picked)
	{
		g_clear_pointer(&lw->menu_path, g_free);
		lister_code(DIALOG_LISTER_MENU_NONE);
	}
	lw->menu_picked = TRUE;
	return G_SOURCE_REMOVE;
}

/* A menu that did not come up (another program holds the pointer) has no
   choice either */
static gboolean menu_check(gpointer data)
{
	ListerWindow *lw = data;

	lw->menu_timer = 0;
	if (!lw->menu || !gtk_widget_get_mapped(lw->menu))
		menu_none(lw);
	return G_SOURCE_REMOVE;
}

static void menu_closed(GtkMenuShell *menu, gpointer data)
{
	(void)menu;
	g_idle_add(menu_none, data);
}

static void menu_chosen(GtkMenuItem *item, gpointer data)
{
	ListerWindow *lw = data;
	int id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "id"));

	if (gtk_menu_item_get_submenu(item))
		return;
	/* Copy the name as it was at the click, even if the file has moved. */
	if (id == lw->copy_id && lw->menu_path)
	{
		copy_path(item, lw->menu_path);
		menu_none(lw);
		return;
	}
	lw->menu_picked = TRUE;
	g_clear_pointer(&lw->menu_path, g_free);
	lister_event("p %d", id);
}

static void begin_menu(ListerWindow *lw)
{
	if (lw->menu)
		gtk_widget_destroy(lw->menu);
	lw->menu = gtk_menu_new();
	gtk_menu_attach_to_widget(GTK_MENU(lw->menu), lw->window, NULL);
	g_signal_connect(lw->menu, "deactivate", G_CALLBACK(menu_closed), lw);
	g_ptr_array_set_size(lw->submenus, 0);
	g_ptr_array_add(lw->submenus, lw->menu);
	lw->menu_picked = FALSE;
}

/* "<depth>\t<id>\t<flags>\t<label>": an entry of the menu being built */
static void add_menu_item(ListerWindow *lw, const char *line)
{
	unsigned int depth = next_number(&line);
	int id = next_number(&line);
	unsigned int flags = next_number(&line);
	char *label = next_field(&line);
	GtkWidget *item;

	if (!lw->menu || depth >= lw->submenus->len)
	{
		g_free(label);
		return;
	}
	g_ptr_array_set_size(lw->submenus, depth + 1);
	if (flags & DIALOG_MENU_BAR)
		item = gtk_separator_menu_item_new();
	else if (flags & DIALOG_MENU_CHECK)
	{
		item = gtk_check_menu_item_new_with_label(label);
		gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), (flags & DIALOG_MENU_CHECKED) != 0);
	}
	else
		item = gtk_menu_item_new_with_label(label);
	gtk_widget_set_sensitive(item, !(flags & DIALOG_MENU_DISABLED));
	g_object_set_data(G_OBJECT(item), "id", GINT_TO_POINTER(id));
	if (flags & DIALOG_MENU_SUB)
	{
		GtkWidget *submenu = gtk_menu_new();

		gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), submenu);
		g_ptr_array_add(lw->submenus, submenu);
	}
	g_signal_connect(item, "activate", G_CALLBACK(menu_chosen), lw);
	gtk_menu_shell_append(GTK_MENU_SHELL(g_ptr_array_index(lw->submenus, depth)), item);
	g_free(label);
}

static void show_menu(ListerWindow *lw)
{
	if (!lw->menu)
	{
		lister_code(DIALOG_LISTER_MENU_NONE);
		return;
	}
	gtk_widget_show_all(lw->menu);
	if (lw->menu_event)
		gtk_menu_popup_at_pointer(GTK_MENU(lw->menu), lw->menu_event);
	else
		gtk_menu_popup_at_widget(GTK_MENU(lw->menu), lw->view, GDK_GRAVITY_CENTER, GDK_GRAVITY_NORTH_WEST, NULL);
	if (!lw->menu_timer)
		lw->menu_timer = g_timeout_add(MENU_CHECK_MS, menu_check, lw);
}

/* The menu of the row under the pointer, -1 for the list itself. A row
   outside the selection becomes the selection first. */
static void ask_menu(ListerWindow *lw, GtkTreePath *path, GdkEvent *event)
{
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));

	if (path && !gtk_tree_selection_path_is_selected(selection, path))
	{
		gtk_tree_selection_unselect_all(selection);
		gtk_tree_selection_select_path(selection, path);
	}
	g_clear_pointer(&lw->menu_event, gdk_event_free);
	lw->menu_event = event ? gdk_event_copy(event) : NULL;
	g_free(lw->menu_path);
	lw->menu_path = row_file(lw, path);
	lister_event("m %lu %d", lw->revision, path ? gtk_tree_path_get_indices(path)[0] : -1);
}

/************************************ Mouse and keys ************************************/

static gboolean keep_selection(GtkTreeSelection *selection,
							   GtkTreeModel *model,
							   GtkTreePath *path,
							   gboolean selected,
							   gpointer data)
{
	(void)selection;
	(void)model;
	(void)path;
	(void)selected;
	return !((ListerWindow *)data)->hold_selection;
}

/* The cursor of the keyboard goes to a row; the selection stays */
static void cursor_to(ListerWindow *lw, int row)
{
	GtkTreePath *path = gtk_tree_path_new_from_indices(row, -1);

	lw->hold_selection = TRUE;
	gtk_tree_view_set_cursor(GTK_TREE_VIEW(lw->view), path, NULL, FALSE);
	lw->hold_selection = FALSE;
	gtk_tree_path_free(path);
}

/* Rows from one to another are selected or not; DOpus hears of it once */
static void set_rows(ListerWindow *lw, int from, int to, gboolean on)
{
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	int first = MAX(MIN(from, to), 0), last = MIN(MAX(from, to), (int)lw->rows - 1);

	if (first > last)
		return;
	GtkTreePath *start = gtk_tree_path_new_from_indices(first, -1), *end = gtk_tree_path_new_from_indices(last, -1);
	lw->filling = TRUE;
	if (on)
		gtk_tree_selection_select_range(selection, start, end);
	else
		gtk_tree_selection_unselect_range(selection, start, end);
	lw->filling = FALSE;
	gtk_tree_path_free(start);
	gtk_tree_path_free(end);
	selection_changed(selection, lw);
}

/* The row at a height of the visible part of the list, the number of rows
   below the last. GTK gives the row above for the top line of some rows */
static int row_under(ListerWindow *lw, int y)
{
	GtkTreeView *view = GTK_TREE_VIEW(lw->view);
	GtkTreePath *path = NULL;
	GdkRectangle area;
	int row;

	if (!gtk_tree_view_get_path_at_pos(view, 0, y, &path, NULL, NULL, NULL))
		return lw->rows;
	gtk_tree_view_get_background_area(view, path, NULL, &area);
	row = gtk_tree_path_get_indices(path)[0] + (y >= area.y + area.height);
	gtk_tree_path_free(path);
	return row;
}

/* The same, the nearest row for a place above or below that part */
static int row_at(ListerWindow *lw, double y)
{
	int height = gdk_window_get_height(gtk_tree_view_get_bin_window(GTK_TREE_VIEW(lw->view)));

	return row_under(lw, CLAMP((int)y, 0, MAX(height - 1, 0)));
}

/************************************ Sweeping ************************************/

static void sweep_end(ListerWindow *lw)
{
	Sweep *sweep = &lw->sweep;

	if (sweep->scroll)
		g_source_remove(sweep->scroll);
	if (sweep->hold)
		g_source_remove(sweep->hold);
	g_clear_pointer(&sweep->kept, g_array_unref);
	if (sweep->frame && sweep->moved)
		gtk_widget_queue_draw(lw->view);
	memset(sweep, 0, sizeof(*sweep));
}

/* The selected files leave the list as a drag: the pointer left it to the
   side, or the right button went down as well */
static void sweep_drag(ListerWindow *lw, GdkEvent *event)
{
	GtkTargetList *targets = gtk_target_list_new(NULL, 0);
	gboolean files = lw->sweep.on && !lw->sweep.frame && lw->directory;

	sweep_end(lw);
	gtk_target_list_add_uri_targets(targets, 0);
	if (files)
		gtk_drag_begin_with_coordinates(lw->view, targets, GDK_ACTION_COPY | GDK_ACTION_MOVE, 1, event, -1, -1);
	gtk_target_list_unref(targets);
}

/* The frame selects the rows from that of the press to that of the
   pointer, beside the rows selected before it */
static void frame_rows(ListerWindow *lw, int row)
{
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	const Sweep *sweep = &lw->sweep;
	int first = MIN(sweep->from, row), last = MIN(MAX(sweep->from, row), (int)lw->rows - 1);

	lw->filling = TRUE;
	select_rows(lw, sweep->kept);
	if (first <= last)
	{
		GtkTreePath *start = gtk_tree_path_new_from_indices(first, -1);
		GtkTreePath *end = gtk_tree_path_new_from_indices(last, -1);

		gtk_tree_selection_select_range(selection, start, end);
		gtk_tree_path_free(start);
		gtk_tree_path_free(end);
	}
	lw->filling = FALSE;
	selection_changed(selection, lw);
	gtk_widget_queue_draw(lw->view);
}

/* The pointer is over another row: the rows it passed follow the first */
static void sweep_rows(ListerWindow *lw)
{
	Sweep *sweep = &lw->sweep;
	int row = row_at(lw, sweep->at_y);

	if (sweep->frame)
	{
		if (sweep->moved)
			frame_rows(lw, row);
		return;
	}
	row = MIN(row, (int)lw->rows - 1);
	if (row == sweep->last || row < 0)
		return;
	set_rows(lw, sweep->last, row, sweep->on);
	sweep->last = row;
}

static gboolean sweep_scroll(gpointer data)
{
	ListerWindow *lw = data;
	GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(lw->view));
	double value = gtk_adjustment_get_value(scroll);

	value += lw->sweep.at_y < 0 ? -SWEEP_SCROLL_STEP : SWEEP_SCROLL_STEP;
	gtk_adjustment_set_value(scroll, value);
	sweep_rows(lw);
	return G_SOURCE_CONTINUE;
}

/* The button rested on a row: its name opens for editing */
static gboolean sweep_held(gpointer data)
{
	ListerWindow *lw = data;
	int row = lw->sweep.from;

	lw->sweep.hold = 0;
	sweep_end(lw);
	edit_row(lw, row);
	return G_SOURCE_REMOVE;
}

static void sweep_moved(ListerWindow *lw, GdkEventMotion *event)
{
	Sweep *sweep = &lw->sweep;
	GdkWindow *bin = gtk_tree_view_get_bin_window(GTK_TREE_VIEW(lw->view));
	GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(lw->view));
	gboolean past = event->y < 0 || event->y >= gdk_window_get_height(bin);

	sweep->at_x = event->x;
	sweep->at_y = event->y;
	if (!sweep->frame && (event->x < 0 || event->x >= gdk_window_get_width(bin)))
	{
		sweep_drag(lw, (GdkEvent *)event);
		return;
	}
	if (!sweep->moved &&
		gtk_drag_check_threshold(lw->view, sweep->x, sweep->y - gtk_adjustment_get_value(scroll), event->x, event->y))
	{
		sweep->moved = TRUE;
		if (sweep->hold)
			g_source_remove(sweep->hold);
		sweep->hold = 0;
	}
	sweep_rows(lw);
	if (past && !sweep->scroll)
		sweep->scroll = g_timeout_add(SWEEP_SCROLL_MS, sweep_scroll, lw);
	else if (!past && sweep->scroll)
	{
		g_source_remove(sweep->scroll);
		sweep->scroll = 0;
	}
}

static gboolean view_motion(GtkWidget *widget, GdkEventMotion *event, gpointer data)
{
	ListerWindow *lw = data;

	if (!lw->sweep.armed || event->window != gtk_tree_view_get_bin_window(GTK_TREE_VIEW(widget)))
		return FALSE;
	if (event->state & GDK_BUTTON1_MASK)
		sweep_moved(lw, event);
	else
		sweep_end(lw);
	return TRUE;
}

/* The frame, drawn over the rows as the desktop draws its frames */
static gboolean view_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
	const ListerWindow *lw = data;
	const Sweep *sweep = &lw->sweep;
	GdkWindow *bin = gtk_tree_view_get_bin_window(GTK_TREE_VIEW(widget));
	GtkStyleContext *style = gtk_widget_get_style_context(widget);

	if (!sweep->armed || !sweep->frame || !sweep->moved)
		return FALSE;
	double top = sweep->y - gtk_adjustment_get_value(gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(widget)));
	double x = MIN(sweep->x, sweep->at_x), y = MIN(top, sweep->at_y);
	double width = fabs(sweep->x - sweep->at_x), height = fabs(top - sweep->at_y);

	cairo_save(cr);
	gtk_cairo_transform_to_window(cr, widget, bin);
	cairo_rectangle(cr, 0, 0, gdk_window_get_width(bin), gdk_window_get_height(bin));
	cairo_clip(cr);
	gtk_style_context_save(style);
	gtk_style_context_add_class(style, GTK_STYLE_CLASS_RUBBERBAND);
	gtk_render_background(style, cr, x, y, width, height);
	gtk_render_frame(style, cr, x, y, width, height);
	gtk_style_context_restore(style);
	cairo_restore(cr);
	return FALSE;
}

/* The left button went down on a row (its number) or below the rows */
static void sweep_begin(ListerWindow *lw, const GdkEventButton *event, int row)
{
	Sweep *sweep = &lw->sweep;
	GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(lw->view));

	sweep_end(lw);
	sweep->armed = TRUE;
	sweep->frame = row >= (int)lw->rows;
	sweep->from = sweep->last = row;
	sweep->x = sweep->at_x = event->x;
	sweep->at_y = event->y;
	sweep->y = event->y + gtk_adjustment_get_value(scroll);
	sweep->on = TRUE;
	if (sweep->frame)
	{
		sweep->kept = g_array_sized_new(FALSE, TRUE, sizeof(guint8), lw->selected->len);
		g_array_append_vals(sweep->kept, lw->selected->data, lw->selected->len);
		return;
	}
	GtkTreePath *path = gtk_tree_path_new_from_indices(row, -1);
	sweep->on = !gtk_tree_selection_path_is_selected(selection, path);
	gtk_tree_path_free(path);
	set_rows(lw, row, row, sweep->on);
	cursor_to(lw, row);
	if (lw->list_flags & DIALOG_LIST_EDIT_HOLD)
		sweep->hold = g_timeout_add(EDIT_HOLD_MS, sweep_held, lw);
}

/* The left button in the list, as in a lister of DOpus: a click changes
   the selection of its row, a second click opens the row */
static gboolean press_left(ListerWindow *lw, const GdkEventButton *event, int row)
{
	gtk_widget_grab_focus(lw->view);
	if (event->type == GDK_2BUTTON_PRESS && row < (int)lw->rows)
	{
		sweep_end(lw);
		set_rows(lw, row, row, FALSE);
		lister_event("a %lu %d %u", lw->revision, row, event_qualifiers(event->state));
	}
	else if (event->type == GDK_BUTTON_PRESS)
		sweep_begin(lw, event, row);
	return TRUE;
}

/* The other buttons: the right one asks for the menu of the row, or drags
   the selected files while the left one is down; the middle one edits a
   name */
static gboolean press_other(ListerWindow *lw, GdkEventButton *event, GtkTreePath *path)
{
	if (event->type != GDK_BUTTON_PRESS)
		return FALSE;
	if (event->button == 3 && lw->sweep.armed)
		sweep_drag(lw, (GdkEvent *)event);
	else if (event->button == 3)
		ask_menu(lw, path, (GdkEvent *)event);
	else if (event->button == 2 && path && (lw->list_flags & DIALOG_LIST_EDIT_MIDDLE))
	{
		sweep_end(lw);
		edit_row(lw, gtk_tree_path_get_indices(path)[0]);
	}
	else
		return FALSE;
	return TRUE;
}

static gboolean view_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	ListerWindow *lw = data;
	GtkTreeView *view = GTK_TREE_VIEW(widget);
	gboolean handled;

	if (event->window != gtk_tree_view_get_bin_window(view))
		return FALSE;
	int row = row_under(lw, event->y);
	GtkTreePath *path = row < (int)lw->rows ? gtk_tree_path_new_from_indices(row, -1) : NULL;
	/* A list that opens a row at one click (the device list) selects nothing */
	if (event->button == 1 && !gtk_tree_view_get_activate_on_single_click(view))
		handled = press_left(lw, event, row);
	else
		handled = press_other(lw, event, path);
	g_clear_pointer(&path, gtk_tree_path_free);
	return handled;
}

static gboolean view_release(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
	ListerWindow *lw = data;

	(void)widget;
	if (!lw->sweep.armed || event->button != 1)
		return FALSE;
	sweep_end(lw);
	return TRUE;
}

/* Keys the list itself answers: it moves, selects and searches by name.
   With Alt or Super every key is a key of DOpus */
static gboolean list_key(const GdkEventKey *event)
{
	static const guint keys[] = {
		GDK_KEY_Up,
		GDK_KEY_Down,
		GDK_KEY_Page_Up,
		GDK_KEY_Page_Down,
		GDK_KEY_Home,
		GDK_KEY_End,
		GDK_KEY_KP_Up,
		GDK_KEY_KP_Down,
		GDK_KEY_KP_Page_Up,
		GDK_KEY_KP_Page_Down,
		GDK_KEY_KP_Home,
		GDK_KEY_KP_End,
		GDK_KEY_Return,
		GDK_KEY_KP_Enter,
		GDK_KEY_space,
		GDK_KEY_Left,
		GDK_KEY_Right,
	};

	if (event->is_modifier)
		return TRUE;
	if (event->state & (GDK_MOD1_MASK | GDK_SUPER_MASK))
		return FALSE;
	for (unsigned int i = 0; i < G_N_ELEMENTS(keys); ++i)
		if (event->keyval == keys[i])
			return TRUE;
	return !(event->state & GDK_CONTROL_MASK) && g_unichar_isprint(gdk_keyval_to_unicode(event->keyval));
}

/* The keys of the row with the cursor: the menu key for its menu and F2
   for a new name, when the row can have one */
static gboolean own_key(ListerWindow *lw, GtkTreeView *view, const GdkEventKey *event)
{
	guint modifiers = event->state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK);
	gboolean menu = event->keyval == GDK_KEY_Menu || (event->keyval == GDK_KEY_F10 && modifiers == GDK_SHIFT_MASK);
	GtkTreePath *path = NULL;
	gboolean taken = menu;

	if (!menu && (event->keyval != GDK_KEY_F2 || modifiers))
		return FALSE;
	gtk_tree_view_get_cursor(view, &path, NULL);
	if (menu)
		ask_menu(lw, path, NULL);
	else
		taken = path && edit_row(lw, gtk_tree_path_get_indices(path)[0]);
	g_clear_pointer(&path, gtk_tree_path_free);
	return taken;
}

/* Every other key is a key of DOpus: function keys, Delete, its shortcuts */
static gboolean view_key(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
	ListerWindow *lw = data;

	if (own_key(lw, GTK_TREE_VIEW(widget), event))
		return TRUE;
	if (list_key(event))
		return FALSE;
	int code = dialog_key_rawcode(event);
	if (code < 0)
		return FALSE;
	printf("rawkey %d\n", (code << 16) | (int)event_qualifiers(event->state));
	fflush(stdout);
	return TRUE;
}

/************************************ Dragging ************************************/

static void view_drag_get(GtkWidget *widget,
						  GdkDragContext *context,
						  GtkSelectionData *data,
						  guint info,
						  guint time,
						  gpointer user)
{
	ListerWindow *lw = user;
	GList *rows = gtk_tree_selection_get_selected_rows(gtk_tree_view_get_selection(GTK_TREE_VIEW(widget)), NULL);
	GPtrArray *uris = g_ptr_array_new_with_free_func(g_free);

	(void)context;
	(void)info;
	(void)time;
	for (GList *row = rows; row && lw->directory; row = row->next)
	{
		char *path = row_file(lw, row->data);

		if (!path)
			continue;
		char *uri = g_filename_to_uri(path, NULL, NULL);
		if (uri)
			g_ptr_array_add(uris, uri);
		g_free(path);
	}
	g_ptr_array_add(uris, NULL);
	gtk_selection_data_set_uris(data, (char **)uris->pdata);
	g_ptr_array_free(uris, TRUE);
	g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);
}

/* The directory row a drop at that place goes into: its number + 1, 0 for
   the directory of the lister */
static unsigned int drop_row(ListerWindow *lw, GtkTreeView *view, int x, int y)
{
	GtkTreeIter iter;
	unsigned int flags = 0;
	int bin_x, bin_y;

	gtk_tree_view_convert_widget_to_bin_window_coords(view, x, y, &bin_x, &bin_y);
	int row = row_under(lw, bin_y);
	if (gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(lw->model), &iter, NULL, row))
		gtk_tree_model_get(GTK_TREE_MODEL(lw->model), &iter, COL_FLAGS, &flags, -1);
	return flags & DIALOG_ROW_DIR ? row + 1 : 0;
}

static void view_drop(GtkWidget *widget,
					  GdkDragContext *context,
					  int x,
					  int y,
					  GtkSelectionData *selection,
					  unsigned int info,
					  unsigned int time,
					  gpointer data)
{
	ListerWindow *lw = data;
	char **uris = gtk_selection_data_get_uris(selection);
	unsigned int row = drop_row(lw, GTK_TREE_VIEW(widget), x, y);
	gboolean accepted = FALSE;

	(void)info;
	/* The files of this list dropped on the list itself stay where they are */
	if (gtk_drag_get_source_widget(context) == widget && !row)
		g_clear_pointer(&uris, g_strfreev);
	for (char **uri = uris; uri && *uri; ++uri)
	{
		char *machine = NULL, *path = g_filename_from_uri(*uri, &machine, NULL);

		if (path && (!machine || !*machine || !strcmp(machine, "localhost")) &&
			chooser_path_fits(path, DIALOG_PANEL_PATH_BYTES, FALSE))
		{
			char encoded[2 * DIALOG_PANEL_PATH_BYTES + 1];
			unsigned int field = row * DIALOG_DROP_STRIDE;

			if (g_file_test(path, G_FILE_TEST_IS_DIR))
				field |= DIALOG_DROP_DIR;
			if (g_file_test(path, G_FILE_TEST_IS_SYMLINK))
				field |= DIALOG_DROP_LINK;
			chooser_encode(encoded, path);
			printf("field %u %s\n", field, encoded);
			accepted = TRUE;
		}
		g_free(machine);
		g_free(path);
	}
	if (accepted)
		lister_code(DIALOG_LISTER_DROP);
	g_strfreev(uris);
	gtk_drag_finish(context, accepted, FALSE, time);
}

/************************************ Path ************************************/

static void path_entered(GtkEntry *entry, gpointer data)
{
	const char *text = gtk_entry_get_text(entry);
	char *encoded;

	((ListerWindow *)data)->typing = FALSE;
	if (!*text || strlen(text) >= CHOOSER_PATH_BYTES)
		return;
	encoded = g_malloc(2 * strlen(text) + 1);
	chooser_encode(encoded, text);
	printf("path %s\n", encoded);
	fflush(stdout);
	g_free(encoded);
}

enum { PATH_NAMES_MAX = 2000 };

static void path_names_listed(GObject *source, GAsyncResult *result, gpointer data)
{
	ListerWindow *lw = data;
	GList *files = g_file_enumerator_next_files_finish(G_FILE_ENUMERATOR(source), result, NULL);
	GFile *parent = g_file_enumerator_get_container(G_FILE_ENUMERATOR(source));
	char *directory = g_file_get_path(parent);

	/* Only the names of the directory the field is in now */
	for (GList *file = files; file && lw->completed && !g_strcmp0(directory, lw->completed_path); file = file->next)
	{
		const char *name = g_file_info_get_name(file->data);

		if (g_file_info_get_file_type(file->data) == G_FILE_TYPE_DIRECTORY && g_utf8_validate(name, -1, NULL))
		{
			char *path = g_strconcat(lw->completed, name, "/", NULL);

			gtk_list_store_insert_with_values(lw->names, NULL, -1, 0, path, -1);
			g_free(path);
		}
	}
	g_list_free_full(files, g_object_unref);
	g_free(directory);
	g_object_unref(source);
	/* Names that came after the last key still open the list under the
	   field, but only while the user types there */
	if (lw->typing && gtk_widget_has_focus(lw->path))
		g_signal_emit_by_name(lw->path, "changed");
	state_changed(lw);
}

static void path_names_opened(GObject *source, GAsyncResult *result, gpointer data)
{
	GFileEnumerator *names = g_file_enumerate_children_finish(G_FILE(source), result, NULL);

	if (names)
		g_file_enumerator_next_files_async(names, PATH_NAMES_MAX, G_PRIORITY_DEFAULT, NULL, path_names_listed, data);
}

/* The path field completes the name being typed to the directories beside
   it; a directory that answers slowly (a share) holds nothing up */
static void path_changed(GtkEditable *entry, gpointer data)
{
	ListerWindow *lw = data;
	const char *text = gtk_entry_get_text(GTK_ENTRY(entry));
	const char *slash = strrchr(text, '/');
	char *directory = text[0] == '/' && slash ? g_strndup(text, slash - text + 1) : NULL;

	lw->typing = !lw->path_given;
	if (!g_strcmp0(directory, lw->completed))
	{
		g_free(directory);
		return;
	}
	g_free(lw->completed);
	g_free(lw->completed_path);
	lw->completed = directory;
	lw->completed_path = NULL;
	gtk_list_store_clear(lw->names);
	if (!directory)
		return;
	GFile *parent = g_file_new_for_path(directory);
	lw->completed_path = g_file_get_path(parent);
	g_file_enumerate_children_async(parent,
									G_FILE_ATTRIBUTE_STANDARD_NAME "," G_FILE_ATTRIBUTE_STANDARD_TYPE,
									G_FILE_QUERY_INFO_NONE,
									G_PRIORITY_DEFAULT,
									NULL,
									path_names_opened,
									lw);
	g_object_unref(parent);
}

/* A directory chosen from the list under the path field is read at once */
static gboolean path_completed(GtkEntryCompletion *completion, GtkTreeModel *model, GtkTreeIter *row, gpointer data)
{
	ListerWindow *lw = data;
	char *path = NULL;

	(void)completion;
	gtk_tree_model_get(model, row, 0, &path, -1);
	gtk_entry_set_text(GTK_ENTRY(lw->path), path ? path : "");
	g_signal_emit_by_name(lw->path, "activate");
	g_free(path);
	return TRUE;
}

static void history_chosen(GtkMenuItem *item, gpointer data)
{
	ListerWindow *lw = data;

	gtk_entry_set_text(GTK_ENTRY(lw->path), gtk_menu_item_get_label(item));
	g_signal_emit_by_name(lw->path, "activate");
}

/* The arrow of the path field: the directories the lister showed before */
static void path_icon(GtkEntry *entry, GtkEntryIconPosition position, GdkEvent *event, gpointer data)
{
	ListerWindow *lw = data;

	if (gdk_event_triggers_context_menu(event))
	{
		gboolean handled;

		g_signal_emit_by_name(entry, "popup-menu", &handled);
		return;
	}
	if (position != GTK_ENTRY_ICON_SECONDARY || !lw->recent->len)
		return;
	if (lw->history)
		gtk_widget_destroy(lw->history);
	lw->history = gtk_menu_new();
	gtk_menu_attach_to_widget(GTK_MENU(lw->history), GTK_WIDGET(entry), NULL);
	for (unsigned int i = 0; i < lw->recent->len; ++i)
	{
		const char *path = g_ptr_array_index(lw->recent, i);
		GtkWidget *item;

		/* Not the directory the field shows already */
		if (!strcmp(path, gtk_entry_get_text(entry)))
			continue;
		item = gtk_menu_item_new_with_label(path);
		g_signal_connect(item, "activate", G_CALLBACK(history_chosen), lw);
		gtk_menu_shell_append(GTK_MENU_SHELL(lw->history), item);
	}
	gtk_widget_show_all(lw->history);
	gtk_menu_popup_at_widget(
		GTK_MENU(lw->history), GTK_WIDGET(entry), GDK_GRAVITY_NORTH_EAST, GDK_GRAVITY_SOUTH_EAST, event);
}

/* "<path>\t<path>...": the directories for the arrow of the path field,
   the latest last */
static void show_history(ListerWindow *lw, const char *line)
{
	g_ptr_array_set_size(lw->recent, 0);
	while (*line)
	{
		char *path = next_field(&line);

		if (*path)
			g_ptr_array_insert(lw->recent, 0, path);
		else
			g_free(path);
	}
	gtk_entry_set_icon_sensitive(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_SECONDARY, lw->recent->len > 0);
}

/* Keep the editing commands of GtkEntry. Copy Path always refers to the
   directory on display, even while the user is typing another path. */
static void path_popup(GtkEntry *entry, GtkWidget *menu, gpointer data)
{
	ListerWindow *lw = data;
	GtkWidget *item, *separator;
	char *path = lw->directory ? g_canonicalize_filename(lw->directory, NULL) : NULL;

	(void)entry;
	separator = gtk_separator_menu_item_new();
	item = gtk_menu_item_new_with_label(lw->copy_label);
	gtk_widget_set_sensitive(item, path != NULL);
	g_object_set_data_full(G_OBJECT(item), "path", path, g_free);
	g_signal_connect(item, "activate", G_CALLBACK(copy_path), path);
	gtk_menu_shell_append(GTK_MENU_SHELL(menu), separator);
	gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
	gtk_widget_show(separator);
	gtk_widget_show(item);
}

static GtkWidget *build_path(ListerWindow *lw)
{
	GtkEntryCompletion *completion = gtk_entry_completion_new();

	lw->path = gtk_entry_new();
	lw->names = gtk_list_store_new(1, G_TYPE_STRING);
	lw->recent = g_ptr_array_new_with_free_func(g_free);
	gtk_entry_completion_set_model(completion, GTK_TREE_MODEL(lw->names));
	gtk_entry_completion_set_text_column(completion, 0);
	gtk_entry_completion_set_minimum_key_length(completion, 1);
	g_signal_connect(completion, "match-selected", G_CALLBACK(path_completed), lw);
	gtk_entry_set_completion(GTK_ENTRY(lw->path), completion);
	g_object_unref(completion);
	gtk_entry_set_icon_from_icon_name(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_PRIMARY, "folder");
	gtk_entry_set_icon_activatable(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_PRIMARY, FALSE);
	gtk_entry_set_icon_from_icon_name(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_SECONDARY, "pan-down-symbolic");
	gtk_entry_set_icon_tooltip_text(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_SECONDARY, "Directories shown before");
	gtk_entry_set_icon_sensitive(GTK_ENTRY(lw->path), GTK_ENTRY_ICON_SECONDARY, FALSE);
	atk_object_set_name(gtk_widget_get_accessible(lw->path), "Path");
	g_object_set(lw->path, "margin", 4, NULL);
	g_signal_connect(lw->path, "activate", G_CALLBACK(path_entered), lw);
	g_signal_connect(lw->path, "changed", G_CALLBACK(path_changed), lw);
	g_signal_connect(lw->path, "icon-press", G_CALLBACK(path_icon), lw);
	g_signal_connect(lw->path, "populate-popup", G_CALLBACK(path_popup), lw);
	return lw->path;
}

/* The look of the parts GTK has no theme class for: a compact status bar
   whose button has the colour of a source or a destination, and tools that
   stand side by side on a shaded bar */
static void lister_style(GtkWidget *window)
{
	static const char css[] =
		".dopus-lister button.parent-edge { min-width: 5px; padding: 0; border-radius: 0; border-width: 0 1px 0 0; }"
		".dopus-lister .dopus-status button { min-height: 0; padding: 2px 10px; }"
		".dopus-lister .dopus-status button.source, .dopus-lister .dopus-status button.dest {"
		" color: #ffffff; font-weight: bold; text-shadow: none; background-image: none; }"
		".dopus-lister .dopus-status button.source { background-color: #58b368; border-color: #45995a; }"
		".dopus-lister .dopus-status button.dest { background-color: #d9605a; border-color: #b84a45; }"
		".dopus-lister toolbar { padding: 1px 3px; border-bottom: 1px solid @borders;"
		" background-image: linear-gradient(to bottom, shade(@theme_bg_color, 0.78), shade(@theme_bg_color, 0.97)); }"
		".dopus-lister toolbar button { padding: 2px; margin: 0; min-width: 0; min-height: 0; }";
	GtkCssProvider *style = gtk_css_provider_new();

	gtk_css_provider_load_from_data(style, css, -1, NULL);
	gtk_style_context_add_provider_for_screen(
		gtk_widget_get_screen(window), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	gtk_style_context_add_class(gtk_widget_get_style_context(window), "dopus-lister");
	g_object_unref(style);
}

/************************************ Building ************************************/

/* A small button of the status bar with an icon of the desktop */
static GtkWidget *status_button(gboolean toggle, const char *icon, const char *name, const char *tip)
{
	GtkWidget *button = toggle ? gtk_toggle_button_new() : gtk_button_new();
	GtkWidget *image = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_MENU);

	gtk_image_set_pixel_size(GTK_IMAGE(image), 16);
	gtk_button_set_image(GTK_BUTTON(button), image);
	gtk_widget_set_tooltip_text(button, tip);
	atk_object_set_name(gtk_widget_get_accessible(button), name);
	gtk_widget_set_focus_on_click(button, FALSE);
	return button;
}

static GtkWidget *build_status(ListerWindow *lw)
{
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *area = gtk_event_box_new();

	lw->info = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(lw->info), 0.0);
	gtk_label_set_ellipsize(GTK_LABEL(lw->info), PANGO_ELLIPSIZE_END);
	gtk_container_add(GTK_CONTAINER(area), lw->info);
	gtk_widget_set_tooltip_text(area, "Click to make this lister the source; with Shift the destination");
	g_signal_connect(area, "button-press-event", G_CALLBACK(info_press), lw);
	lw->peek = status_button(TRUE, "view-dual-symbolic", "Preview", "Preview of the selected files");
	gtk_widget_set_no_show_all(lw->peek, TRUE);
	g_signal_connect(lw->peek, "toggled", G_CALLBACK(peek_toggled), lw);
	lw->commands = status_button(FALSE, "pan-down-symbolic", "Lister menu", "Commands of the Lister menu");
	gtk_widget_set_no_show_all(lw->commands, TRUE);
	g_object_set_data(G_OBJECT(lw->commands), "event", "c");
	g_signal_connect(lw->commands, "clicked", G_CALLBACK(bar_menu_clicked), lw);
	lw->parent = status_button(FALSE, "go-up-symbolic", "Parent", "Parent, root and the directories shown before");
	g_object_set_data(G_OBJECT(lw->parent), "event", "u");
	g_signal_connect(lw->parent, "clicked", G_CALLBACK(bar_menu_clicked), lw);
	lw->lock = status_button(TRUE, "changes-prevent-symbolic", "Lock format", "Lock the format of this lister");
	g_signal_connect(lw->lock, "toggled", G_CALLBACK(lock_toggled), lw);
	lw->status = gtk_button_new_with_label("");
	gtk_widget_set_tooltip_text(lw->status, "Menu of this lister");
	atk_object_set_name(gtk_widget_get_accessible(lw->status), "Lister status");
	gtk_widget_set_focus_on_click(lw->status, FALSE);
	g_object_set_data(G_OBJECT(lw->status), "event", "t");
	g_signal_connect(lw->status, "clicked", G_CALLBACK(bar_menu_clicked), lw);
	gtk_box_pack_start(GTK_BOX(bar), area, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(bar), lw->peek, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), lw->commands, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), lw->parent, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), lw->lock, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bar), lw->status, FALSE, FALSE, 0);
	gtk_style_context_add_class(gtk_widget_get_style_context(bar), "dopus-status");
	g_object_set(bar, "margin-start", 8, "margin-end", 6, "margin-top", 3, "margin-bottom", 3, NULL);
	return bar;
}

static GtkWidget *build_list(ListerWindow *lw)
{
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	GtkWidget *panes = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	GType types[COL_COUNT];
	GtkTreeSelection *selection;

	types[COL_ICON] = G_TYPE_ICON;
	types[COL_ICON_REVISION] = G_TYPE_UINT64;
	types[COL_FLAGS] = G_TYPE_UINT;
	types[COL_INK] = GDK_TYPE_RGBA;
	types[COL_STRIPE] = GDK_TYPE_RGBA;
	for (int column = COL_NAME; column < COL_COUNT; ++column)
		types[column] = G_TYPE_STRING;
	lw->model = gtk_list_store_newv(COL_COUNT, types);
	lw->view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(lw->model));
	lw->name_rows = 1;
	gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(lw->view), TRUE);
	gtk_tree_view_set_enable_search(GTK_TREE_VIEW(lw->view), TRUE);
	atk_object_set_name(gtk_widget_get_accessible(lw->view), "Files");
	selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(lw->view));
	gtk_tree_selection_set_mode(selection, GTK_SELECTION_MULTIPLE);
	gtk_tree_selection_set_select_function(selection, keep_selection, lw, NULL);
	g_signal_connect(selection, "changed", G_CALLBACK(selection_changed), lw);
	g_signal_connect(lw->view, "row-activated", G_CALLBACK(row_activated), lw);
	g_signal_connect(lw->view, "size-allocate", G_CALLBACK(view_resized), lw);
	g_signal_connect(lw->view, "button-press-event", G_CALLBACK(view_press), lw);
	g_signal_connect(lw->view, "button-release-event", G_CALLBACK(view_release), lw);
	g_signal_connect(lw->view, "motion-notify-event", G_CALLBACK(view_motion), lw);
	g_signal_connect_after(lw->view, "draw", G_CALLBACK(view_draw), lw);
	g_signal_connect(lw->view, "key-press-event", G_CALLBACK(view_key), lw);
	/* The selected rows leave as files in a drag the sweep starts (sweep_drag()) */
	g_signal_connect(lw->view, "drag-data-get", G_CALLBACK(view_drag_get), lw);
	gtk_drag_dest_set(
		lw->view, GTK_DEST_DEFAULT_MOTION | GTK_DEST_DEFAULT_HIGHLIGHT, NULL, 0, GDK_ACTION_COPY | GDK_ACTION_MOVE);
	gtk_drag_dest_add_uri_targets(lw->view);
	g_signal_connect(lw->view, "drag-drop", G_CALLBACK(dialog_request_drop), NULL);
	g_signal_connect(lw->view, "drag-data-received", G_CALLBACK(view_drop), lw);
	gtk_container_add(GTK_CONTAINER(scroll), lw->view);
	lw->preview = dialog_preview_pane_new(preview_ready, lw);
	gtk_paned_pack1(GTK_PANED(panes), scroll, TRUE, TRUE);
	gtk_paned_pack2(GTK_PANED(panes), lw->preview, FALSE, FALSE);
	return panes;
}

/* Like the left border of an Intuition lister, including Shift for a
   parent in a new lister. A release outside the button cancels the click. */
static void parent_clicked(GtkButton *button, gpointer data)
{
	ListerWindow *lw = data;

	(void)button;
	gtk_widget_grab_focus(lw->view);
	lister_event("g %u", current_qualifiers());
}

static GtkWidget *with_parent_edge(ListerWindow *lw, GtkWidget *contents)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *edge = gtk_button_new();

	gtk_style_context_add_class(gtk_widget_get_style_context(edge), "parent-edge");
	gtk_widget_set_focus_on_click(edge, FALSE);
	gtk_widget_set_tooltip_text(edge, "Parent");
	atk_object_set_name(gtk_widget_get_accessible(edge), "Parent");
	g_signal_connect(edge, "clicked", G_CALLBACK(parent_clicked), lw);
	gtk_box_pack_start(GTK_BOX(box), edge, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), contents, TRUE, TRUE, 0);
	return box;
}

GtkWidget *dialog_lister_build(const struct DialogPanel *request)
{
	ListerWindow *lw = g_new0(ListerWindow, 1);
	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	lw->shadow = dialog_parent_window(gdk_display_get_default());
	lw->icons = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
	lw->folder = g_themed_icon_new("folder");
	lw->drive = g_themed_icon_new("drive-harddisk");
	/* An assign is a folder that stands for another place */
	GIcon *link = g_themed_icon_new("emblem-symbolic-link");
	GEmblem *emblem = g_emblem_new(link);
	lw->assign = g_emblemed_icon_new(lw->folder, emblem);
	g_object_unref(emblem);
	g_object_unref(link);
	lw->submenus = g_ptr_array_new();
	lw->selected = g_array_new(FALSE, TRUE, sizeof(guint8));
	lw->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(lw->window), request->title);
	gtk_window_set_role(GTK_WINDOW(lw->window), "dopus-lister");
	gtk_window_set_default_size(GTK_WINDOW(lw->window), MAX(request->width, 200), MAX(request->height, 120));
	/* The place is that of the window inside its frame, as DOpus saves it */
	gtk_window_set_gravity(GTK_WINDOW(lw->window), GDK_GRAVITY_STATIC);
	if (request->left >= 0 && request->top >= 0)
		gtk_window_move(GTK_WINDOW(lw->window), request->left, request->top);
	/* The helper keeps the window until it ends, also when the window was
	   destroyed from outside */
	g_object_ref(lw->window);
	g_object_set_data_full(G_OBJECT(lw->window), "lister", lw, lister_free);
	g_signal_connect(lw->window, "delete-event", G_CALLBACK(lister_delete), lw);
	g_signal_connect(lw->window, "destroy", G_CALLBACK(lister_destroyed), lw);
	g_signal_connect(lw->window, "realize", G_CALLBACK(shadow_take), lw);
	g_signal_connect(lw->window, "configure-event", G_CALLBACK(lister_configure), lw);
	g_signal_connect(lw->window, "notify::is-active", G_CALLBACK(lister_active), lw);

	/* Tools that do not fit go to a menu at the end of the bar */
	lw->tools = gtk_toolbar_new();
	gtk_toolbar_set_style(GTK_TOOLBAR(lw->tools), GTK_TOOLBAR_BOTH_HORIZ);
	gtk_toolbar_set_show_arrow(GTK_TOOLBAR(lw->tools), TRUE);
	lister_style(lw->window);
	gtk_box_pack_start(GTK_BOX(root), build_status(lw), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(root), lw->tools, FALSE, FALSE, 0);
	lw->bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_box_set_homogeneous(GTK_BOX(lw->bar), TRUE);
	g_object_set(lw->bar, "margin", 3, NULL);
	gtk_widget_set_no_show_all(lw->bar, TRUE);
	gtk_box_pack_start(GTK_BOX(root), lw->bar, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(root), build_list(lw), TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(root), build_path(lw), FALSE, FALSE, 0);
	root = with_parent_edge(lw, root);
	gtk_container_add(GTK_CONTAINER(lw->window), root);
	gtk_widget_show_all(root);
	/* Show the children first. preview_apply() toggles only the pane. */
	gtk_widget_hide(lw->preview);
	gtk_widget_grab_focus(lw->view);
	return lw->window;
}

/************************************ Updates ************************************/

static void show_busy(ListerWindow *lw, const char *line)
{
	GdkWindow *window = gtk_widget_get_window(lw->window);
	GdkCursor *cursor =
		*line == '1' && window ? gdk_cursor_new_from_name(gdk_window_get_display(window), "progress") : NULL;

	lw->busy = *line == '1';

	if (window)
		gdk_window_set_cursor(window, cursor);
	g_clear_object(&cursor);
}

/* The first state is in: the window comes up with it */
static void show_first(ListerWindow *lw, const char *line)
{
	(void)line;
	if (lw->shown)
		return;
	lw->shown = TRUE;
	gtk_widget_show(lw->window);
	shadow_follow(lw);
}

static void show_cursor(ListerWindow *lw, const char *line)
{
	GtkTreePath *path = gtk_tree_path_new_from_indices((int)strtol(line, NULL, 10), -1);

	gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(lw->view), path, NULL, FALSE, 0, 0);
	gtk_tree_path_free(path);
}

static void show_title(ListerWindow *lw, const char *line)
{
	char *title = next_field(&line);

	gtk_window_set_title(GTK_WINDOW(lw->window), title);
	g_free(title);
}

/* The path DOpus shows; the field is not being typed in then */
static void show_path(ListerWindow *lw, const char *line)
{
	char *path = next_field(&line);

	lw->path_given = TRUE;
	gtk_entry_set_text(GTK_ENTRY(lw->path), path);
	lw->path_given = FALSE;
	g_free(path);
}

static void end_rows_line(ListerWindow *lw, const char *line)
{
	(void)line;
	end_rows(lw);
}

static void clear_tools(ListerWindow *lw, const char *line)
{
	(void)line;
	gtk_container_foreach(GTK_CONTAINER(lw->tools), destroy_child, NULL);
	lw->tool_count = 0;
}

static void show_tools(ListerWindow *lw, const char *line)
{
	(void)line;
	gtk_widget_show_all(lw->tools);
	gtk_widget_set_visible(lw->tools, lw->tool_count > 0);
}

static void bar_clicked(GtkButton *button, gpointer data)
{
	(void)data;
	lister_event("b %d", GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "number")));
}

/* "<label>\t<label>...": the buttons above the list, none for most lists */
static void show_bar(ListerWindow *lw, const char *line)
{
	gtk_container_foreach(GTK_CONTAINER(lw->bar), destroy_child, NULL);
	for (lw->bar_count = 0; *line; ++lw->bar_count)
	{
		char *label = next_field(&line);
		GtkWidget *button = gtk_button_new_with_label(label);

		g_object_set_data(G_OBJECT(button), "number", GINT_TO_POINTER(lw->bar_count));
		g_signal_connect(button, "clicked", G_CALLBACK(bar_clicked), NULL);
		gtk_widget_set_focus_on_click(button, FALSE);
		gtk_box_pack_start(GTK_BOX(lw->bar), button, TRUE, TRUE, 0);
		gtk_widget_show(button);
		g_free(label);
	}
	gtk_widget_set_visible(lw->bar, lw->bar_count > 0);
}

static void begin_menu_line(ListerWindow *lw, const char *line)
{
	(void)line;
	begin_menu(lw);
}

static void show_menu_line(ListerWindow *lw, const char *line)
{
	(void)line;
	show_menu(lw);
}

void dialog_lister_update(GtkWidget *window, const char *line)
{
	static const struct
	{
		const char *key;
		void (*show)(ListerWindow *, const char *);
	} lines[] = {
		{"panel-row", add_row},
		{"panel-row-set", set_row},
		{"panel-rows", begin_rows},
		{"panel-rows-end", end_rows_line},
		{"panel-bar", show_bar},
		{"panel-words", show_words},
		{"panel-copy-path", copy_command},
		{"panel-select", show_selection},
		{"panel-columns", show_columns},
		{"panel-status", show_status},
		{"panel-title", show_title},
		{"panel-path", show_path},
		{"panel-history", show_history},
		{"panel-busy", show_busy},
		{"panel-cursor", show_cursor},
		{"panel-tools-clear", clear_tools},
		{"panel-tool", add_tool},
		{"panel-tools-ready", show_tools},
		{"panel-menu-clear", begin_menu_line},
		{"panel-menu-item", add_menu_item},
		{"panel-menu-show", show_menu_line},
		{"panel-show", show_first},
	};
	ListerWindow *lw = g_object_get_data(G_OBJECT(window), "lister");
	const char *value = strchr(line, ' ');
	size_t key = value ? (size_t)(value - line) : strlen(line);

	value = value ? value + 1 : line + key;
	for (unsigned int i = 0; i < G_N_ELEMENTS(lines) && !lw->gone; ++i)
		if (strlen(lines[i].key) == key && !memcmp(line, lines[i].key, key))
		{
			lines[i].show(lw, value);
			state_changed(lw);
			return;
		}
}
