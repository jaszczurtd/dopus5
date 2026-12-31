/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_DIALOG_HOST_H
#define LINUX_DIALOG_HOST_H

/* Host side of linux_dialog.c: starts the dialog helper (dopus-dialog, a
   Linux program with GTK 3) with the request on its standard input and
   reads its answer from its standard output. */

typedef struct DialogHost DialogHost;

#define DIALOG_FORM_FIELDS_MAX 512
#define DIALOG_FORM_PENS_MAX 256
#define DIALOG_PLACE_ROWS_MAX 128	  /* rows of a place list, and of its defaults */
#define DIALOG_PLACE_RESERVED_MAX 128 /* reserved names of a place list */

/* What dialoghost_poll() saw */
#define DIALOGHOST_NONE 0	 /* nothing within the time */
#define DIALOGHOST_SHOWN 1	 /* the dialog is on the screen */
#define DIALOGHOST_BUTTON 2	 /* a button: *value is its position (0 = left) */
#define DIALOGHOST_CODE 3	 /* a key or the close button: *value is the code */
#define DIALOGHOST_PATH 5	 /* one selected path */
#define DIALOGHOST_MATCH 6	 /* match one file name */
#define DIALOGHOST_PATTERN 7 /* change the editable pattern */
#define DIALOGHOST_FIELD 8	 /* one form field: *value is its index */
#define DIALOGHOST_ITEMS 9	 /* one list field and the number of its items */
#define DIALOGHOST_ITEM 10	 /* one item of a list field */
#define DIALOGHOST_LOOKUP 11 /* a key description for Key Finder */
#define DIALOGHOST_RAWKEY 12 /* captured raw code (high word) and qualifiers (low word) */
#define DIALOGHOST_POSITION 13 /* window coordinates in *value (left and top) */
#define DIALOGHOST_GEOMETRY 14 /* left, top, width, height in path */
#define DIALOGHOST_LINE 15	   /* a line entered in a console, in path */
#define DIALOGHOST_REMOTE 16   /* a line of another program (RemoteKind in *value), its text in path */
#define DIALOGHOST_PAUSE 17	   /* the Pause button of a progress window: *value 1 paused, 0 going on */
#define DIALOGHOST_ACTION 18   /* a button in a form (DIALOG_FIELD_BUTTON): *value its field, path the values */
#define DIALOGHOST_GONE 4	 /* the helper ended without an answer */

/* Is program (a host path) a file DOpus may run? */
int dialoghost_usable(const char *program);

/* Saves the image in the X11 clipboard as a new PNG file in directory (a
   host path). 0 when the clipboard has no image or saving failed. */
int dialoghost_save_clipboard_image(const char *program, const char *directory);

/* Starts program for one dialog. title, message and labels (count buttons,
   left to right) are UTF-8, like every text of the requests; the helper
   shows a byte outside a sequence as U+FFFD. okay: position of the button
   Return chooses, or -1. parent: address of the Intuition window the dialog
   belongs to (0: none); the helper finds its X window by the _AXRT_WINDOW
   property AxRT puts on it. modal: the parent is blocked (an Intuition
   requester in it), the window manager is told so. Returns 0 when the
   helper could not start. */
DialogHost *dialoghost_start(const char *program,
							 const char *title,
							 const char *message,
							 const char *const labels[],
							 int count,
							 int okay,
							 unsigned long parent,
							 int modal);

enum DialogChooserMode { DIALOG_CHOOSER_OPEN = 1, DIALOG_CHOOSER_SAVE, DIALOG_CHOOSER_FOLDER };

struct DialogChooser
{
	const char *title, *okay, *cancel, *folder, *initial, *pattern;
	unsigned long parent;
	unsigned int path_capacity;
	int mode, multiple, reject_icons, editable, filter;
};

DialogHost *dialoghost_choose(const char *program, const struct DialogChooser *choice);
enum DialogViewerMode {
	DIALOG_VIEW_TEXT = 1,
	DIALOG_VIEW_ANSI,
	DIALOG_VIEW_HEX,
	DIALOG_VIEW_AUTO,
	DIALOG_VIEW_IMAGE,
};

/* Viewer replies. An unavailable decoder leaves the file to the classic viewer. */
enum { LINUX_VIEWER_UNAVAILABLE = -1, LINUX_VIEWER_CLOSE, LINUX_VIEWER_NEXT, LINUX_VIEWER_SELECT, LINUX_VIEWER_DELETE };

struct DialogViewer
{
	const char *title, *path, *search;
	int mode, next;
	int left, top, width, height;
};

DialogHost *dialoghost_viewer(const char *program, const struct DialogViewer *viewer);

enum DialogPanelKind { DIALOG_PANEL_BANK = 1, DIALOG_PANEL_GROUP, DIALOG_PANEL_LISTER };
enum DialogPanelAction {
	DIALOG_PANEL_CLOSE = 1,
	DIALOG_PANEL_EDIT,
	DIALOG_PANEL_SAVE,
	DIALOG_PANEL_SAVE_AS,
	DIALOG_PANEL_OPEN,
	DIALOG_PANEL_ICONIFY,
	DIALOG_PANEL_SNAPSHOT,
	DIALOG_PANEL_REMOVE,
	DIALOG_PANEL_SELECT_ALL,
	DIALOG_PANEL_RESET_SELECTION,
	DIALOG_PANEL_REFRESH,
	DIALOG_PANEL_DROP,
};
enum DialogPanelButton { DIALOG_PANEL_PRIMARY, DIALOG_PANEL_SECONDARY, DIALOG_PANEL_MIDDLE, DIALOG_PANEL_SELECT };
enum { DIALOG_PANEL_NO_FRAME = 1, DIALOG_PANEL_FLAT_BUTTONS = 2 };
enum { DIALOG_DROP_DIR = 1, DIALOG_DROP_LINK = 2, DIALOG_DROP_STRIDE = 4, DIALOG_PANEL_PATH_BYTES = 256 };
#define DIALOG_PANEL_ITEM_BITS 18
#define DIALOG_PANEL_ITEM_LIMIT (1U << DIALOG_PANEL_ITEM_BITS)
#define DIALOG_PANEL_REVISION_LIMIT (1U << (31 - DIALOG_PANEL_ITEM_BITS - 2))

struct DialogPanel
{
	const char *title;
	int kind, columns, left, top, width, height, flags, font_pixels;
};

struct DialogPanelItem
{
	const char *label, *icon, *file;
	unsigned int foreground, background;  // 0xRRGGBB
	int button_colours;
};

DialogHost *dialoghost_panel(const char *program, const struct DialogPanel *panel);
int dialoghost_panel_items(DialogHost *dialog, const struct DialogPanelItem *items, int count, unsigned int revision);
int dialoghost_panel_title(DialogHost *dialog, const char *title);
int dialoghost_read(DialogHost *d, int timeout_ms, int *value, char *path, unsigned long capacity);

/* A lister of GTK widgets (linux_dialog_lister.c), a panel of the kind
   DIALOG_PANEL_LISTER, for the Intuition window parent, which stays
   unmapped: the helper keeps that window where its own window is and takes
   its place for the dialogs of that parent. What the lister shows comes in
   "panel-" lines of dialoghost_lines(); what the user does
   comes as DIALOGHOST_LINE, a toolbar button as DIALOGHOST_BUTTON (its
   position * 4 + DialogPanelButton), a key as DIALOGHOST_RAWKEY, a path
   entered as DIALOGHOST_PATH, a dropped file as DIALOGHOST_FIELD (the row
   it went on + 1, 0 for none, * DIALOG_DROP_STRIDE + DIALOG_DROP_*) and
   the rest as DIALOGHOST_CODE with a DialogListerCode. */
struct DialogLister
{
	const char *title;
	unsigned long parent;
	int left, top, width, height;
};

enum DialogListerCode {
	DIALOG_LISTER_CLOSE = 1,
	DIALOG_LISTER_ACTIVE,
	DIALOG_LISTER_INACTIVE,
	DIALOG_LISTER_DROP,
	DIALOG_LISTER_MENU_NONE, /* a menu went away without a choice */
};

/* DIALOGHOST_ACTION in a lister: a non-negative row for a rename, or
   the Linux path to put on the clipboard, captured when the menu opened. */
enum { DIALOG_LISTER_COPY_PATH = -1 };

/* The flags of a row of a lister */
enum {
	DIALOG_ROW_DIR = 1,
	DIALOG_ROW_SELECTED = 2,
	DIALOG_ROW_DIM = 4,
	DIALOG_ROW_PLAIN = 8,	/* no icon: a heading among the rows */
	DIALOG_ROW_DEVICE = 16, /* a disk of the device list */
	DIALOG_ROW_ASSIGN = 32, /* an assign of the device list */
	DIALOG_ROW_CUT = 64,	/* the file is on the clipboard for a move */
};

/* The flags of the rows of a lister as a whole */
enum {
	DIALOG_LIST_STRIPED = 1,	  /* every second row has another background */
	DIALOG_LIST_SINGLE_CLICK = 2, /* one click opens a row (the device list) */
	DIALOG_LIST_PREVIEW = 4,	  /* the selected files show in a preview beside the list */
	DIALOG_LIST_EDIT_HOLD = 8,	  /* the left button held on a name edits it */
	DIALOG_LIST_EDIT_MIDDLE = 16, /* the middle button on a name edits it */
};

/* The words of the preview of a lister, in the order DOpus sends them */
enum DialogPreviewWord {
	DIALOG_PREVIEW_TITLE,
	DIALOG_PREVIEW_NONE,
	DIALOG_PREVIEW_TYPE,
	DIALOG_PREVIEW_SIZE,
	DIALOG_PREVIEW_DURATION,
	DIALOG_PREVIEW_RESOLUTION,
	DIALOG_PREVIEW_CODEC,
	DIALOG_PREVIEW_BITRATE,
	DIALOG_PREVIEW_TOTAL_RATE,
	DIALOG_PREVIEW_ACCESS,
	DIALOG_PREVIEW_PATH,
	DIALOG_PREVIEW_FILES,
	DIALOG_PREVIEW_FOLDERS,
	DIALOG_PREVIEW_PARTIAL,
	DIALOG_PREVIEW_WORDS
};

/* The buttons of the status bar of a lister */
enum {
	DIALOG_STATUS_LOCK = 1,		/* the padlock of the format is closed */
	DIALOG_STATUS_COMMANDS = 2, /* the Lister menu has commands */
};

/* What the status of a lister stands for */
enum DialogListerState { DIALOG_LISTER_OFF, DIALOG_LISTER_SOURCE, DIALOG_LISTER_DEST, DIALOG_LISTER_BUSY };

/* The flags of an entry of a menu of a lister */
enum {
	DIALOG_MENU_BAR = 1,
	DIALOG_MENU_CHECK = 2,
	DIALOG_MENU_CHECKED = 4,
	DIALOG_MENU_DISABLED = 8,
	DIALOG_MENU_SUB = 16,
};

DialogHost *dialoghost_lister(const char *program, const struct DialogLister *lister);
/* Lines for a lister while it is up. The bytes the helper took, which are
   fewer than length when it takes no more within wait_ms (0: at once); the
   caller sends the rest later. -1 when the helper is gone. */
long dialoghost_lines(DialogHost *dialog, const char *text, unsigned long length, int wait_ms);
void dialoghost_filter_reply(DialogHost *d, int success);

enum DialogFieldKind {
	DIALOG_FIELD_CHECK = 1,
	DIALOG_FIELD_NUMBER,
	DIALOG_FIELD_TEXT,
	DIALOG_FIELD_COMBO,
	DIALOG_FIELD_FILE,
	DIALOG_FIELD_DIRECTORY,
	DIALOG_FIELD_LIST,
	DIALOG_FIELD_COLOR,
	DIALOG_FIELD_PATH_LIST,
	DIALOG_FIELD_METER,
	DIALOG_FIELD_PLACE_LIST,
	/* An outline font of AxRT, chosen from the fonts of Linux: the text is
	   "<name>.font/<YSize>"; DialogForm.font_directory has the fonts it
	   makes. LINUX_DESKTOP_FONT is the font of the desktop. */
	DIALOG_FIELD_FONT,
	/* The space of a disk as a pie with a key (Library/linux_dialog_pie.c):
	   number is the used part in tenths of a percent (0 to 1000), minimum 0
	   and maximum 1, and choices name the used and the free part, each as
	   "<name>\t<amount>". It answers nothing. */
	DIALOG_FIELD_PIE,
	/* A picture (an icon): image_width by image_height pixels in image,
	   four bytes each in the order A, R, G, B (as icon.library gives
	   them), at most DIALOG_IMAGE_MAX on a side. It answers its number. */
	DIALOG_FIELD_IMAGE,
	/* A button in the page: text is its caption (with a mnemonic), label
	   its name for the search and for screen readers. A click gives
	   DIALOGHOST_ACTION with its index and, in path, the values of the
	   fields of action_fields as the form would answer them, each ending
	   in a new line; the form stays up. With DIALOG_TEXT_BESIDE it goes on
	   the row of the field before it, after that field. It answers its
	   number. */
	DIALOG_FIELD_BUTTON,
	/* The editable strings of an Amiga icon. This field ends the icon
	   form below. Its rows go through the list protocol without any
	   translation of paths. */
	DIALOG_FIELD_TOOLTYPES,
};

enum DialogIconField {
	ICONFORM_BLOCKS,
	ICONFORM_BYTES,
	ICONFORM_STACK,
	ICONFORM_FILESYSTEM,
	ICONFORM_STATUS,
	ICONFORM_IMAGE,
	ICONFORM_SELECTED,
	ICONFORM_BORDER,
	ICONFORM_LABEL,
	ICONFORM_SCRIPT,
	ICONFORM_ARCHIVED,
	ICONFORM_READ,
	ICONFORM_WRITE,
	ICONFORM_EXECUTE,
	ICONFORM_DELETE,
	ICONFORM_DATE,
	ICONFORM_LOCATION,
	ICONFORM_COMMENT,
	ICONFORM_DEFAULT,
	ICONFORM_TOOLS,
	ICONFORM_COUNT
};

static inline int dialog_field_has_rows(int kind)
{
	return kind == DIALOG_FIELD_PATH_LIST || kind == DIALOG_FIELD_PLACE_LIST || kind == DIALOG_FIELD_TOOLTYPES;
}

#define DIALOG_IMAGE_MAX 256

/* The font of the Linux desktop that linuxfonts.py makes at each start */
#define LINUX_DESKTOP_FONT "Linux Desktop.font"

static inline int dialog_field_is_text(int kind)
{
	return kind == DIALOG_FIELD_TEXT || kind == DIALOG_FIELD_FILE || kind == DIALOG_FIELD_DIRECTORY ||
		   kind == DIALOG_FIELD_FONT;
}

struct DialogField
{
	const char *page, *label, *text;
	int kind, minimum, maximum, number;
	const char *const *choices;
	int require_toggle;	 // 1-based checkbox index, negative when it must be off
	/* 1-based index of a list of choices and its choice (from its minimum)
	   that has no use for the field, which is unavailable then (0: none) */
	int unless_field, unless_choice;
	int choice_count;	 // for editable lists, whose maximum is a path length
	unsigned int text_options;
	/* Colour field: 1-based index of the number field that picks a pen of
	   DialogForm.pens. While the colour field is unavailable it shows that
	   pen's colour; its own colour is the one it answers. */
	int pen_field;
	/* Place list (DIALOG_FIELD_PLACE_LIST): the rows are choices, each
	   "NAME:path" (an assign name without its colon, then its AmigaDOS
	   path), and defaults the rows its Defaults button puts back. number is
	   the longest name, maximum the longest path. reserved: names of the
	   DOS list (without the colon) that a name added or edited in the list
	   takes only for that entry itself, with the path "NAME:" (HOME with
	   HOME:); the device list shows no other place of such a name. */
	const char *const *defaults;
	int default_count;
	const char *const *reserved;
	int reserved_count;
	/* A text field with DIALOG_TEXT_DISK_LABEL: the device file of the
	   mounted file system whose name (label) it shows, as /proc/self/mounts
	   gives it */
	const char *device;
	/* DIALOG_FIELD_IMAGE: its pixels */
	const unsigned char *image;
	int image_width, image_height;
	/* DIALOG_FIELD_BUTTON: 1-based indices of the fields whose values go
	   with a click (0: none) */
	int action_fields[2];
};

/* A pen the colour fields of a form can show: rgb (0xRRGGBB), or the colour
   now in the colour field with the 1-based index field once it has changed */
struct DialogPen
{
	unsigned int rgb;
	int field;
};

enum DialogTextOption {
	DIALOG_TEXT_PASSWORD = 1,
	DIALOG_TEXT_BASENAME = 2,
	DIALOG_TEXT_CENTER = 4,
	DIALOG_TEXT_RIGHT = 8,
	DIALOG_TEXT_READ_ONLY = 16,
	DIALOG_TEXT_HISTORY = 32,
	DIALOG_TEXT_SAVE_FILE = 64,			 /* Browse for an output path in a file field */
	DIALOG_TEXT_CONFIRM_IN_CALLER = 128, /* Confirm the final path when the form is accepted. */
	DIALOG_TEXT_INTEGER = 256,
	DIALOG_TEXT_DROP_PATH = 512,
	DIALOG_TEXT_ACCEPT_PATH = 1024,
	/* Any field after a check box it needs (require_toggle): on the row of
	   the check box, beside it */
	DIALOG_TEXT_BESIDE = 2048,
	/* A text field with a device (DialogField.device): when UDisks2 can give
	   that mounted file system a new name, the field shows its name to
	   edit, and a form accepted with a new name sets it through UDisks2
	   first and tells that it shows once the medium is mounted again;
	   otherwise the field shows its text to read only */
	DIALOG_TEXT_DISK_LABEL = 4096,
	/* A text field with a menu of codes to put in at the cursor: choices
	   (choice_count of them), each "<code>\t<what it shows>" */
	DIALOG_TEXT_CODES = 8192,
};

/* An entry of the list of pages of a form: its pages are the tabs of a
   notebook there; a group of one page shows the page without tabs */
struct DialogPageGroup
{
	const char *name;
	const char *const *pages; /* in tab order, terminated by NULL */
};

struct DialogForm
{
	const char *title, *message;
	const char *const *buttons;
	const struct DialogField *fields;
	unsigned long parent;
	int button_count, field_count, default_button, cancel_button;
	int modal, changes_only;
	int focus_field;
	int action_choice, inactive_value; /* 1-based combo field controlling inactive_buttons */
	unsigned int inactive_buttons;	   /* button indices as a bit mask; always inactive with action_choice 0 */
	const struct DialogPen *pens;
	int pen_count;
	/* Optional groups of pages in the order of the list, terminated by a
	   group without a name. A page in no group comes after them, where its
	   first field is; a page without fields leaves its group */
	const struct DialogPageGroup *groups;
	int preferences_window; /* Start larger and show scrollbars wherever settings overflow. */
	const char *font_directory; /* Host directory of the fonts the font fields make */
};

DialogHost *dialoghost_form(const char *program, const struct DialogForm *form);
/* The rows of a form with one list field, while it is up: first starts
   them again (and selects that row); list_select selects row (from 0) */
int dialoghost_list_append(DialogHost *dialog, const char *row, int first);
int dialoghost_list_select(DialogHost *dialog, int row);
int dialoghost_form_accept(DialogHost *dialog);

/* A Key Finder stays open across searches. SHOWN carries its X window ID. */
DialogHost *dialoghost_keyfinder(const char *program, const char *title, const char *key, const char *found);
enum KeyFinderText { KEYFINDER_KEY, KEYFINDER_FOUND, KEYFINDER_LINE };
int dialoghost_keyfinder_text(DialogHost *dialog, enum KeyFinderText part, const char *text);

/* A progress window. bytes_done and bytes_total count the bytes of the
   whole operation (0 for none, bytes_total 0 when it is not known): the
   window shows them with the speed and the time left. With cancel it has
   an Abort button, with pause also a Pause button, which gives
   DIALOGHOST_PAUSE. */
struct DialogProgress
{
	const char *title, *filename, *info, *info2, *info3;
	int file_percent, total_percent;
	unsigned long long bytes_done, bytes_total;
};

DialogHost *dialoghost_progress(const char *program,
								const char *title,
								unsigned long parent,
								int cancel,
								int pause,
								int center_screen);
int dialoghost_progress_update(DialogHost *dialog, const struct DialogProgress *progress);

DialogHost *dialoghost_clock(const char *program, int left, int top);
void dialoghost_clock_update(DialogHost *dialog, const char *text);

/* The icon of DOpus in the tray of the desktop (a StatusNotifierItem, shown
   when the desktop has a tray, also one that comes later). labels are the
   entries of its menu, an empty one a line between entries; a click on an
   entry gives DIALOGHOST_BUTTON with its position, a click on the icon
   itself DIALOGHOST_CODE with 1. The helper ends when the session has no
   bus. The helper also checks for a new version of Linux Opus
   (linux_dialog_update.c): version is that of DOpus, state the host path of
   the file of the check (without either it does not check), check turns it
   on; dialoghost_tray_check() turns it on or off later. */
struct DialogTray
{
	const char *title;
	const char *const *labels;
	int count; /* 1 to 16 */
	const char *version, *state;
	int check;
};

DialogHost *dialoghost_tray(const char *program, const struct DialogTray *tray);
int dialoghost_tray_check(DialogHost *dialog, int on);

/* The helper that takes the folders and commands of other programs for
   DOpus (linux_dialog_remote.c, linux_remote_host.c): each comes as
   DIALOGHOST_REMOTE, its RemoteKind in *value and its text in path. */
DialogHost *dialoghost_remote(const char *program);

struct DialogAbout
{
	const char *title, *info, *credits;
	const unsigned char *logo;
	unsigned int width, height, frames;
};

DialogHost *dialoghost_about(const char *program, const struct DialogAbout *about);

/* The console of the DOpus CLI, where Eliza talks: shows text and gives
   each line entered as DIALOGHOST_LINE (UTF-8, at most 255 bytes); closing
   it gives DIALOGHOST_CODE. dialoghost_console_text() adds the answer. */
DialogHost *dialoghost_console(const char *program, const char *title, const char *text);
int dialoghost_console_text(DialogHost *dialog, const char *text);

/* Waits up to timeout_ms for news from the helper; returns DIALOGHOST_* */
int dialoghost_poll(DialogHost *d, int timeout_ms, int *value);
/* The descriptor its lines come in on, -1 without one */
int dialoghost_fd(const DialogHost *d);

/* Brings the dialog to the front and activates it */
void dialoghost_activate(DialogHost *d);
void dialoghost_hide(DialogHost *d);

/* Ends the connection with the helper, from any task: a read waiting for it
   returns DIALOGHOST_GONE and the helper ends; dialoghost_stop() still frees
   d (0 is allowed) */
void dialoghost_disconnect(DialogHost *d);

/* Closes the dialog and ends the helper; frees d (0 is allowed) */
void dialoghost_stop(DialogHost *d);

#endif
