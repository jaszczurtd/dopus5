/* Directory Opus 5, AxRT (Linux) port. */
#include "dopus.h"
#include <dos/hostnames.h>
#include <dopus/linux_names.h>
#include "linux_launch.h"
#include "linux_panels.h"
#include "linux_file_colours.h"
#include "linux_trash_view.h"
#include "linux_lister_view.h"
#include "linux_wake.h"
#include "linux_wake_host.h"
#include "linux_xdnd.h"
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"
#include "../Library/linux_filechooser_protocol.h"

enum { VIEW_EVENTS_MAX = 256, VIEW_MENU_WAIT_MS = 250, VIEW_OWN_COLUMNS = 4 };

// The lister looks at once when its view sent something or it had other work
// to do, and once more VIEW_SOON_MS later. What other tasks change without a
// word to the lister shows at the next tick, which comes later while nothing
// changes for VIEW_IDLE_MS.
enum { VIEW_SOON_MS = 10, VIEW_TICK_MS = 40, VIEW_IDLE_TICK_MS = 100, VIEW_IDLE_MS = 2000 };

// A helper that takes nothing for this long is taken for gone; the lines of
// a menu wait that long at once, as the user waits for it
enum { VIEW_STALL_MS = 5000 };

// After all rows of a directory went out anew, they go so again only this
// many milliseconds later: a list that changes all the time stays usable
#define VIEW_ROWS_REST_MS(rows) ((rows) / 500 * 40)

// While a directory is read, the rows before it stay that long at most: a
// list that is there sooner takes their place without a blink
enum { VIEW_BLANK_MS = 100 };

struct ViewDrop
{
	struct ViewDrop *next;
	int flags;
	char path[DIALOG_PANEL_PATH_BYTES];
};

typedef struct ListerView
{
	struct DialogHost *host;
	struct TimerHandle *timer;
	struct LinuxWake wake;
	char *text;	 // Lines for the helper, not yet sent
	ULONG used, size;
	ULONG queued;			 // Of them, the bytes ready to go as they are
	unsigned long moved_ms;	 // When the helper took bytes at last,
	unsigned long news_ms;	 // it got something new
	unsigned long rows_ms;	 // and it got all rows
	unsigned long full_ms;	 // When the lister had rows at last
	BOOL looked;			 // The lister looked at once: again at the next tick only
	BOOL failed;			 // The helper is gone, or memory ran out
	BOOL shown;				 // The helper has its first state
	BOOL busy;				 // The state of the lister it knows
	ULONG revision;			 // Of the rows it shows
	BOOL anew;				 // All rows go out again, also without a change
	ULONG *row_hashes;		 // What each row shows there
	ULONG row_count, row_space;
	ULONG shape_hash, place_hash, select_hash, columns_hash, status_hash, title_hash, path_hash, tools_hash,
		history_hash;
	struct ViewDrop *drop;	// Files being dropped, the last one first
	int drop_count, drop_row;
} ListerView;

/************************************ Lines ************************************/

static void view_add(ListerView *view, const char *text, ULONG length)
{
	if (view->failed)
		return;
	if (view->used + length + 1 > view->size)
	{
		ULONG size = (view->used + length + 1) * 2;
		char *data = realloc(view->text, size);

		if (!data)
		{
			view->failed = TRUE;
			return;
		}
		view->text = data;
		view->size = size;
	}
	memcpy(view->text + view->used, text, length);
	view->used += length;
}

static void view_text(ListerView *view, const char *text)
{
	view_add(view, text, strlen(text));
}

// A field of a line: a tab, a line end and a backslash go as \t, \n and "\\"
static void view_field(ListerView *view, const char *text)
{
	const char *from = text;

	for (; *text; ++text)
	{
		const char *escape = *text == '\t' ? "\\t" : *text == '\n' ? "\\n" : *text == '\\' ? "\\\\" : NULL;

		if (!escape)
			continue;
		view_add(view, from, text - from);
		view_add(view, escape, 2);
		from = text + 1;
	}
	view_add(view, from, text - from);
}

static void view_number(ListerView *view, long number, const char *end)
{
	char text[24];

	snprintf(text, sizeof(text), "%ld%s", number, end);
	view_text(view, text);
}

// Sends the lines that are ready, as far as the helper takes them within
// wait_ms; the rest stays until it takes more. Are they all out?
static BOOL view_drain(ListerView *view, int wait_ms)
{
	long sent = 0;

	if (!view->failed && view->queued)
		sent = dialoghost_lines(view->host, view->text, view->queued, wait_ms);
	if (sent > 0)
	{
		memmove(view->text, view->text + sent, view->used - sent);
		view->used -= sent;
		view->queued -= sent;
	}
	if (sent > 0 || !view->queued)
		view->moved_ms = wakehost_now_ms();
	if (sent < 0 || wakehost_now_ms() - view->moved_ms > VIEW_STALL_MS)
		view->failed = TRUE;
	if (view->failed)
		view->used = view->queued = 0;
	return view->queued == 0;
}

// The lines built so far are ready to go; the ':' of Linux names goes as it
// is there
static void view_flush(ListerView *view, int wait_ms)
{
	if (!view->failed && view->used > view->queued)
	{
		view->text[view->used] = 0;
		view->queued += HostNameFromAmiga(view->text + view->queued);
		view->used = view->queued;
	}
	view_drain(view, wait_ms);
}

static ULONG hash_bytes(ULONG hash, const void *data, ULONG length)
{
	const UBYTE *byte = data;

	while (length--)
		hash = (hash ^ *byte++) * 16777619UL;
	return hash;
}

static ULONG hash_text(ULONG hash, const char *text)
{
	return hash_bytes(hash, text ? text : "", text ? strlen(text) + 1 : 1);
}

#define HASH_START 2166136261UL
#define HASH_VALUE(hash, value) hash_bytes(hash, &(value), sizeof(value))

/************************************ State ************************************/

BOOL linux_lister_view_wanted(Lister *lister)
{
	return (environment->env->env_flags & ENVF_LINUX_GTK) && !lister_look_replaces_view() && !lister->view_failed &&
		   !(lister->flags & LISTERF_VIEW_ICONS) && !(lister->flags2 & LISTERF2_DUAL);
}

static void view_send_title(Lister *lister, ListerView *view)
{
	ULONG hash = hash_text(HASH_START, lister->title);

	if (hash == view->title_hash)
		return;
	view->title_hash = hash;
	view_text(view, "panel-title ");
	view_field(view, lister->title);
	view_text(view, "\n");
}

static void view_send_path(Lister *lister, ListerView *view)
{
	ULONG hash = hash_text(HASH_START, lister->path_buffer);

	if (hash == view->path_hash)
		return;
	view->path_hash = hash;
	view_text(view, "panel-path ");
	view_field(view, lister->path_buffer);
	view_text(view, "\n");
}

// The lines added from start on are news when they differ from those
// *known holds the hash of; lines the helper has already go away again
static BOOL view_news(ListerView *view, ULONG start, ULONG *known)
{
	ULONG hash = hash_bytes(HASH_START, view->text + start, view->failed ? 0 : view->used - start);
	BOOL news = hash != *known;

	if (!news)
		view->used = start;
	*known = hash;
	return news;
}

// Is there a Lister menu? The main process replaces its bank under this lock
static BOOL view_has_commands(void)
{
	BOOL has;

	GetSemaphore(&GUI->lister_menu_lock, SEMF_SHARED, 0);
	has = GUI->lister_menu != 0;
	FreeSemaphore(&GUI->lister_menu_lock);
	return has;
}

// The word of the status and what it stands for (DialogListerState), the
// padlock of the format with the button of the Lister menu when there is
// one (DIALOG_STATUS_*), and the text of the status bar
static void view_send_status(Lister *lister, ListerView *view)
{
	char word[LISTER_STATUS_WORD];
	long lock = ((lister->more_flags & LISTERF_LOCK_FORMAT) ? DIALOG_STATUS_LOCK : 0) |
				(view_has_commands() ? DIALOG_STATUS_COMMANDS : 0);
	long state = lister_busy_for_function(lister, LISTERF_BUSY) ? DIALOG_LISTER_BUSY
				 : (lister->flags & LISTERF_SOURCE)				? DIALOG_LISTER_SOURCE
				 : (lister->flags & LISTERF_DEST)				? DIALOG_LISTER_DEST
																: DIALOG_LISTER_OFF;
	ULONG hash;

	lister_status_word(lister, word);
	hash = hash_text(hash_text(HASH_START, word), lister->view_info);
	hash = HASH_VALUE(hash, lock);
	hash = HASH_VALUE(hash, state);
	if (hash == view->status_hash)
		return;
	view->status_hash = hash;
	view_text(view, "panel-status ");
	view_field(view, word);
	view_text(view, "\t");
	view_number(view, state, "\t");
	view_number(view, lock, "\t");
	view_field(view, lister->view_info);
	view_text(view, "\n");
}

// The directories the lister showed before, as its history keeps them for
// the path field (lister_add_history())
static void view_send_history(Lister *lister, ListerView *view)
{
	ULONG start = view->used;
	const char *gap = "";

	if (!lister->path_history)
		return;
	view_text(view, "panel-history ");
	LockAttList(lister->path_history, FALSE);
	for (struct Node *node = lister->path_history->list.lh_Head; node->ln_Succ; node = node->ln_Succ)
	{
		view_text(view, gap);
		view_field(view, node->ln_Name);
		gap = "\t";
	}
	UnlockAttList(lister->path_history);
	view_text(view, "\n");
	view_news(view, start, &view->history_hash);
}

static Cfg_ButtonFunction *tool_function(Cfg_Button *button)
{
	static const short types[] = {FTYPE_LEFT_BUTTON, FTYPE_RIGHT_BUTTON, FTYPE_MID_BUTTON};
	Cfg_ButtonFunction *function = NULL;

	for (int i = 0; i < 3 && !function; ++i)
		function = button_find_function(button, types[i], NULL);
	return function;
}

// What tells one state of the toolbar from another, without the paths of
// its images: finding those asks the file system for every button
static ULONG tools_identity(Cfg_ButtonBank *bank)
{
	ULONG hash = HASH_VALUE(HASH_START, bank);

	for (Cfg_Button *button = bank ? (Cfg_Button *)bank->buttons.lh_Head : NULL; button && button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
	{
		Cfg_ButtonFunction *function = tool_function(button);

		hash = HASH_VALUE(hash, button);
		hash = HASH_VALUE(hash, function);
		hash = HASH_VALUE(hash, button->button.flags);
		hash = hash_text(hash, function ? function->label : NULL);
		hash = hash_text(hash, function ? function->node.ln_Name : NULL);
	}
	return hash;
}

// The buttons of the toolbar, when it changed: the file of the image of
// each and its name
static void view_send_tools(Lister *lister, ListerView *view)
{
	Cfg_ButtonBank *bank = lister->toolbar ? lister->toolbar->buttons : NULL;
	ULONG identity;

	if (bank)
		GetSemaphore(&bank->lock, SEMF_SHARED, 0);
	identity = tools_identity(bank);
	if (identity != view->tools_hash)
		view_text(view, "panel-tools-clear\n");
	for (Cfg_Button *button = bank ? (Cfg_Button *)bank->buttons.lh_Head : NULL;
		 identity != view->tools_hash && button && button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
	{
		Cfg_ButtonFunction *function = tool_function(button);
		char host[CHOOSER_PATH_BYTES] = "";

		if (function && (button->button.flags & BUTNF_GRAPHIC) && function->label)
			linux_host_path(function->label, host, sizeof(host));
		view_text(view, "panel-tool ");
		view_field(view, host);
		view_text(view, "\t");
		view_field(view, function && function->node.ln_Name ? function->node.ln_Name : "");
		view_text(view, "\n");
	}
	if (identity != view->tools_hash)
		view_text(view, "panel-tools-ready\n");
	if (bank)
		FreeSemaphore(&bank->lock);
	view->tools_hash = identity;
}

// A list of devices or of buffers: its entries are lines of their own make
// (DE_DisplayString), parted into columns at given places
static BOOL view_own_lines(DirBuffer *buffer)
{
	return (buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST)) != 0;
}

// The columns of the format in their order, with the one the list is
// sorted by: "<field>:<right justified>:<title>" for each
static BOOL view_send_columns(DirBuffer *buffer, ListerView *view)
{
	ListFormat *format = &buffer->buf_ListFormat;
	ULONG start = view->used;

	view_text(view, "panel-columns ");
	if (view_own_lines(buffer))
	{
		// The name and the details of each line, without titles to sort by
		view_text(view, "-1\t0\t0:0:");
		view_field(view, lister_title_string(buffer, 0));
		for (short column = 1; column < VIEW_OWN_COLUMNS; ++column)
			view_text(view, "\t-1:0:");
		view_text(view, "\n");
		return view_news(view, start, &view->columns_hash);
	}
	view_number(view, format->sort.sort, "\t");
	view_number(view, (format->sort.sort_flags & SORT_REVERSE) != 0, "");
	for (short item = 0; item < DISPLAY_LAST; ++item)
	{
		short num = format->display_pos[item];

		if (num < 0 || num >= DISPLAY_LAST)
			break;
		view_text(view, "\t");
		view_number(view, num, ":");
		view_number(view,
					num == DISPLAY_SIZE || num == DISPLAY_PROTECT || num == DISPLAY_VERSION || num == DISPLAY_NETPROT,
					":");
		view_field(view, lister_title_string(buffer, item));
	}
	view_text(view, "\n");
	return view_news(view, start, &view->columns_hash);
}

// Is an entry a hidden file or folder, shown at the opacity of the environment?
static BOOL entry_dim(const DirEntry *entry)
{
	return ENTRYTYPE(entry->de_Node.dn_Type) != ENTRY_DEVICE && (entry->de_Protection & FIBF_HIDDEN);
}

// A row of the device list: a drive, an assign, or a line without an icon
// (a path of an assign of several, a buffer, a heading of the Trash view)
static ULONG view_device_flags(DirBuffer *buffer, DirEntry *entry)
{
	if (TRASH_VIEW_SECTION(buffer, entry) || entry->de_SubType == SUBENTRY_BUFFER)
		return DIALOG_ROW_PLAIN;
	if (entry->de_Size == DLT_DEVICE)
		return DIALOG_ROW_DEVICE;
	return entry->de_Size == DLT_DIRECTORY ? DIALOG_ROW_ASSIGN : DIALOG_ROW_PLAIN;
}

static ULONG entry_flags(DirBuffer *buffer, DirEntry *entry)
{
	ULONG flags = 0;

	if (entry->de_Node.dn_Type >= ENTRY_DIRECTORY)
		flags |= DIALOG_ROW_DIR;
	else if (entry->de_Node.dn_Type == ENTRY_DEVICE)
		flags |= view_device_flags(buffer, entry);
	if (entry->de_Flags & ENTF_SELECTED)
		flags |= DIALOG_ROW_SELECTED;
	if (entry_dim(entry))
		flags |= DIALOG_ROW_DIM;
	if (linux_entry_cut(buffer, entry))
		flags |= DIALOG_ROW_CUT;
	return flags;
}

// What a row shows of its entry, but for its selection. Texts kept in tags
// count by their address: a new comment or file type is a new tag. Hash
// the flags we send, even if another lister changes the clipboard meanwhile.
static ULONG view_row_hash(DirEntry *entry, ULONG flags)
{
	flags &= ~DIALOG_ROW_SELECTED;
	ULONG hash = HASH_VALUE(HASH_START, flags);

	hash = HASH_VALUE(hash, entry->de_Size);
	hash = HASH_VALUE(hash, entry->de_Date);
	hash = HASH_VALUE(hash, entry->de_Tags);
	hash = hash_text(hash, entry->de_Node.dn_Name);
	return hash_text(hash, ENTRY_ACCESS(entry));
}

// The directory of the list
static ULONG view_place_hash(DirBuffer *buffer)
{
	return hash_text(HASH_VALUE(HASH_START, buffer), buffer->buf_Path);
}

// What holds for the list as a whole
static ULONG view_list_hash(DirBuffer *buffer)
{
	ULONG hash = HASH_VALUE(view_place_hash(buffer), environment->env->env_hidden_opacity);

	hash = HASH_VALUE(hash, environment->env->env_flags);
	hash = HASH_VALUE(hash, environment->env->env_lister_flags);
	hash = HASH_VALUE(hash, environment->env->env_name_rows);
	return HASH_VALUE(hash, environment->env->lister_options);
}

// The list as the view would have to show it now
struct ViewScan
{
	ULONG shape;	// The names of the rows in their order: another shape needs all rows anew
	ULONG select;	// Which rows are selected
	ULONG count;	// The number of rows
	ULONG changed;	// Rows that show something else than the view has
};

static void view_scan(DirBuffer *buffer, const ListerView *view, struct ViewScan *scan)
{
	ULONG shape = view_list_hash(buffer), chosen = HASH_START, index = 0, changed = 0;

	for (DirEntry *entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, ++index)
	{
		shape = hash_text(shape, entry->de_Node.dn_Name);
		if (entry->de_Flags & ENTF_SELECTED)
			chosen = HASH_VALUE(chosen, index);
		if (index < view->row_count && view->row_hashes[index] != view_row_hash(entry, entry_flags(buffer, entry)))
			++changed;
	}
	scan->shape = shape;
	scan->select = chosen;
	scan->count = index;
	scan->changed = changed;
}

// The line of an entry its own way (DE_DisplayString). A tab parts its
// columns, followed by the place of the next one between two backspaces
// ("\t\b120\b"): each part goes as a field, the parts past the last column
// of the view after a gap
static void view_own_row(ListerView *view, const char *text)
{
	short column = 0;

	for (const char *part = text; *part;)
	{
		size_t length = strcspn(part, "\t");
		char piece[MAXDISPLAYLENGTH];

		stccpy(piece, part, length < sizeof(piece) ? length + 1 : sizeof(piece));
		view_field(view, piece);
		part += length;
		if (!*part)
			break;
		// Past the tab and the place of the column
		if (*++part == '\b')
			part += strcspn(part + 1, "\b") + 1;
		part += *part == '\b';
		view_text(view, ++column < VIEW_OWN_COLUMNS ? "\t" : "   ");
	}
}

// The colour set for the file or folder; "-" for the others, which take the
// colours of the desktop
static void view_entry_colour(DirBuffer *buffer, DirEntry *entry, ListerView *view)
{
	long colour = file_colours_entry(buffer, entry);
	char text[12] = "-\t";

	if (colour >= 0)
		snprintf(text, sizeof(text), "%06lx\t", (unsigned long)colour & 0xffffff);
	view_text(view, text);
}

// A row: one more of the rows that go out anew (index < 0), or the row of
// that number, which shows something else now
static void view_send_row(Lister *lister, DirBuffer *buffer, DirEntry *entry, ListerView *view, long index, ULONG flags)
{
	char size_buf[20], version_buf[40], *custom = (char *)GetTagData(DE_DisplayString, 0, entry->de_Tags);

	if (index < 0)
		view_text(view, "panel-row ");
	else
	{
		view_text(view, "panel-row-set ");
		view_number(view, view->revision, "\t");
		view_number(view, index, "\t");
	}
	view_number(view, flags, "\t");
	view_entry_colour(buffer, entry, view);
	if (custom)
	{
		view_own_row(view, custom);
		view_text(view, "\n");
		return;
	}
	view_field(view, entry->de_Node.dn_Name);
	lister_entry_size(entry, size_buf, sizeof(size_buf));
	for (short item = 0; item < DISPLAY_LAST; ++item)
	{
		short num = buffer->buf_ListFormat.display_pos[item];
		BOOL right;
		char *field;

		if (num < 0 || num >= DISPLAY_LAST)
			break;
		if (num == DISPLAY_NAME)
			continue;
		field = lister_entry_field(entry, num, entry->de_DateBuf, size_buf, version_buf, &right);
		view_text(view, "\t");
		view_field(view, field ? field : "");
	}
	view_text(view, "\n");
}

// Most rows a long name breaks into (Environment, Lister Display; 3 in an
// older environment)
static long view_name_rows(void)
{
	long rows = environment->env->env_name_rows;

	return (rows >= 1 && rows <= LISTER_NAME_ROWS_MAX) ? rows : 3;
}

// The buttons above the list: those of the Trash view, none for any other list
static void view_send_bar(DirBuffer *buffer, ListerView *view)
{
	view_text(view, "panel-bar ");
	for (short num = 0; (buffer->more_flags & DWF_TRASH) && num < LINUX_TRASH_BAR_BUTTONS; ++num)
	{
		view_text(view, num ? "\t" : "");
		view_field(view, linux_trash_view_bar_label(num));
	}
	view_text(view, "\n");
}

// What holds for all rows (DIALOG_LIST_*); files: the list is a directory
// of Linux
static ULONG view_list_flags(DirBuffer *buffer, BOOL files)
{
	ULONG options = environment->env->lister_options, flags = 0;

	if (environment->env->env_flags & ENVF_STRIPED_ROWS)
		flags |= DIALOG_LIST_STRIPED;
	if (view_own_lines(buffer))
		flags |= DIALOG_LIST_SINGLE_CLICK;
	if (files && !(environment->env->env_lister_flags & ENVLF_NO_PREVIEW))
		flags |= DIALOG_LIST_PREVIEW;
	if (options & LISTEROPTF_EDIT_LEFT)
		flags |= DIALOG_LIST_EDIT_HOLD;
	if (options & LISTEROPTF_EDIT_MID)
		flags |= DIALOG_LIST_EDIT_MIDDLE;
	return flags;
}

// Room for what each of count rows shows
static BOOL view_row_space(ListerView *view, ULONG count)
{
	ULONG *hashes;

	if (count <= view->row_space)
		return TRUE;
	if (!(hashes = realloc(view->row_hashes, (count + 64) * sizeof(*hashes))))
		return FALSE;
	view->row_hashes = hashes;
	view->row_space = count + 64;
	return TRUE;
}

// The rows that show something else now, each on its own: the list stays
// as it is around them
static void view_send_changes(Lister *lister, DirBuffer *buffer, ListerView *view)
{
	ULONG index = 0;

	for (DirEntry *entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ && index < view->row_count;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, ++index)
	{
		ULONG flags = entry_flags(buffer, entry);
		ULONG hash = view_row_hash(entry, flags);

		if (hash == view->row_hashes[index])
			continue;
		view->row_hashes[index] = hash;
		view_send_row(lister, buffer, entry, view, index, flags);
	}
}

// Did all rows of this directory go out just now?
static BOOL view_rows_rest(DirBuffer *buffer, ListerView *view)
{
	return view->place_hash == view_place_hash(buffer) &&
		   wakehost_now_ms() - view->rows_ms < VIEW_ROWS_REST_MS(view->row_count);
}

// Every row anew, with its selection
static void view_send_rows(Lister *lister, DirBuffer *buffer, ListerView *view)
{
	char host[CHOOSER_PATH_BYTES] = "";
	ULONG index = 0;

	if ((buffer->flags & DWF_VALID) && !buffer->buf_CustomHandler[0] && !(buffer->more_flags & DWF_TRASH))
		linux_host_path(buffer->buf_Path, host, sizeof(host));
	++view->revision;
	view_text(view, "panel-rows ");
	view_number(view, view->revision, "\t");
	view_number(view, environment_hidden_opacity(), "\t");
	view_number(view, view_list_flags(buffer, host[0] != 0), "\t");
	view_number(view, view_name_rows(), "\t");
	view_field(view, host);
	view_text(view, "\n");
	view_send_bar(buffer, view);
	for (DirEntry *entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, ++index)
	{
		ULONG flags = entry_flags(buffer, entry);

		view->row_hashes[index] = view_row_hash(entry, flags);
		view_send_row(lister, buffer, entry, view, -1, flags);
	}
	view->row_count = index;
	view->rows_ms = wakehost_now_ms();
	view->place_hash = view_place_hash(buffer);
	view_text(view, "panel-rows-end\n");
}

// The selected rows, in runs
static void view_send_selection(DirBuffer *buffer, ListerView *view)
{
	long index = 0, from = -1;
	const char *gap = "";

	view_text(view, "panel-select ");
	view_number(view, view->revision, "\t");
	for (DirEntry *entry = (DirEntry *)buffer->entry_list.mlh_Head;;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, ++index)
	{
		BOOL selected = entry->de_Node.dn_Succ && (entry->de_Flags & ENTF_SELECTED);

		if (selected && from < 0)
			from = index;
		else if (!selected && from >= 0)
		{
			view_text(view, gap);
			view_number(view, from, "-");
			view_number(view, index - 1, "");
			gap = ",";
			from = -1;
		}
		if (!entry->de_Node.dn_Succ)
			break;
	}
	view_text(view, "\n");
}

// Is the list empty only because a directory is just being read?
static BOOL view_blank(Lister *lister, ListerView *view, ULONG count)
{
	if (count || !(lister->flags & LISTERF_BUSY))
		view->full_ms = wakehost_now_ms();
	return wakehost_now_ms() - view->full_ms < VIEW_BLANK_MS && !count && (lister->flags & LISTERF_BUSY);
}

// The list: its columns; all its rows when their names or their order
// changed, otherwise the rows that show something else; its selection when
// only that changed. A buffer a function is changing waits
static void view_send_list(Lister *lister, ListerView *view)
{
	DirBuffer *buffer = lister->cur_buffer;
	struct ViewScan scan;
	ULONG start = view->used;

	if (!GetSemaphore(&buffer->semaphore, SEMF_SHARED | SEMF_ATTEMPT, 0))
		return;
	view_scan(buffer, view, &scan);
	if (view_blank(lister, view, scan.count))
	{
		buffer_unlock(buffer);
		return;
	}
	if (view_send_columns(buffer, view) || view->anew || scan.shape != view->shape_hash ||
		scan.count != view->row_count)
	{
		// Not yet, after rows that just went out: the columns go with them then
		if (view_rows_rest(buffer, view) || !view_row_space(view, scan.count))
		{
			view->used = start;
			view->columns_hash = 0;
			buffer_unlock(buffer);
			return;
		}
		view_send_rows(lister, buffer, view);
		view->anew = FALSE;
	}
	else
	{
		if (scan.changed)
			view_send_changes(lister, buffer, view);
		if (scan.select != view->select_hash)
			view_send_selection(buffer, view);
	}
	view->shape_hash = scan.shape;
	view->select_hash = scan.select;
	buffer_unlock(buffer);
}

// The command both path menus share and the words of the preview, in
// the language of DOpus
static void view_send_words(ListerView *view)
{
	static const UWORD words[DIALOG_PREVIEW_WORDS] = {
		MSG_LINUX_PREVIEW,
		MSG_LINUX_NO_PREVIEW,
		MSG_LISTER_TITLE_FILETYPE,
		MSG_LISTER_TITLE_SIZE,
		MSG_LINUX_DURATION,
		MSG_LINUX_RESOLUTION,
		MSG_LINUX_CODEC,
		MSG_LINUX_BITRATE,
		MSG_LINUX_TOTAL_RATE,
		MSG_LISTER_TITLE_PROTECT,
		MSG_PATH,
		MSG_LINUX_PREVIEW_FILES,
		MSG_LINUX_PREVIEW_FOLDERS,
		MSG_LINUX_PREVIEW_PARTIAL,
	};

	view_text(view, "panel-copy-path ");
	view_number(view, MENU_LISTER_COPY_PATH, "\t");
	view_field(view, GetString(&locale, MSG_LISTER_COPY_PATH));
	view_text(view, "\npanel-words ");
	for (short word = 0; word < DIALOG_PREVIEW_WORDS; ++word)
	{
		view_text(view, word ? "\t" : "");
		view_field(view, GetString(&locale, words[word]));
	}
	view_text(view, "\n");
}

static void view_send_state(Lister *lister)
{
	ListerView *view = lister->view;
	BOOL busy = (lister->flags & LISTERF_BUSY) != 0;

	if (!view->shown)
		view_send_words(view);
	view_send_list(lister, view);
	view_send_title(lister, view);
	view_send_path(lister, view);
	view_send_status(lister, view);
	view_send_history(lister, view);
	view_send_tools(lister, view);
	if (busy != view->busy || !view->shown)
	{
		view->busy = busy;
		view_text(view, busy ? "panel-busy 1\n" : "panel-busy 0\n");
	}
	if (!view->shown)
		view_text(view, "panel-show\n");
	view->shown = TRUE;
	if (view->used > view->queued)
		view->news_ms = wakehost_now_ms();
	view_flush(view, 0);
}

/************************************ Opening ************************************/

ULONG linux_lister_view_tag(Lister *lister)
{
	lister->view_hidden = linux_lister_view_wanted(lister);
	return lister->view_hidden ? WA_Hidden : TAG_IGNORE;
}

void linux_lister_view_open(Lister *lister)
{
	char program[512];
	struct DialogLister request = {
		.title = lister->title,
		.parent = (unsigned long)(IPTR)lister->window,
		.left = lister->window->LeftEdge,
		.top = lister->window->TopEdge,
		.width = lister->window->Width,
		.height = lister->window->Height,
	};
	ListerView *view;

	if (!lister->view_hidden)
		return;
	view = calloc(1, sizeof(*view));
	if (view && linux_dialog_program(program, sizeof(program)))
		view->host = dialoghost_lister(program, &request);
	if (view && view->host)
		view->timer = AllocTimer(UNIT_MICROHZ, lister->timer_port);
	lister->view = view;
	if (!view || !view->timer)
	{
		lister->view_failed = TRUE;
		linux_lister_view_close(lister);
		return;
	}
	linux_wake_add(&view->wake, dialoghost_fd(view->host), lister->timer_port);
	view->moved_ms = view->news_ms = wakehost_now_ms();
	StartTimer(view->timer, 0, VIEW_TICK_MS * 1000);
}

static void view_free_drop(ListerView *view)
{
	while (view->drop)
	{
		struct ViewDrop *drop = view->drop;

		view->drop = drop->next;
		free(drop);
	}
	view->drop_count = 0;
}

void linux_lister_view_close(Lister *lister)
{
	ListerView *view = lister->view;

	if (!view)
		return;
	lister->view = NULL;
	linux_wake_remove(&view->wake);
	dialoghost_stop(view->host);
	FreeTimer(view->timer);
	view_free_drop(view);
	free(view->row_hashes);
	free(view->text);
	free(view);
}

void linux_lister_view_activate(Lister *lister)
{
	// A view that is not up yet comes up active
	if (lister->view && lister->view->shown)
		dialoghost_activate(lister->view->host);
	else if (!lister->view && lister->window)
		ActivateWindow(lister->window);
}

/************************************ Menus ************************************/

static void view_menu_items(ListerView *view, PopUpMenu *menu, struct MinList *list, int depth)
{
	for (PopUpItem *item = (PopUpItem *)list->mlh_Head; item->node.mln_Succ; item = (PopUpItem *)item->node.mln_Succ)
	{
		BOOL bar = item->item_name == POPUP_BARLABEL;
		BOOL sub = (item->flags & POPUPF_SUB) && item->data;
		const char *name = bar ? ""
						   : (item->flags & POPUPF_LOCALE)
							   ? (const char *)GetString(menu->locale, (LONG)item->item_name)
							   : (const char *)item->item_name;
		long flags = (bar ? DIALOG_MENU_BAR : 0) | (item->flags & POPUPF_CHECKIT ? DIALOG_MENU_CHECK : 0) |
					 (item->flags & POPUPF_CHECKED ? DIALOG_MENU_CHECKED : 0) |
					 (item->flags & POPUPF_DISABLED ? DIALOG_MENU_DISABLED : 0) | (sub ? DIALOG_MENU_SUB : 0);

		view_text(view, "panel-menu-item ");
		view_number(view, depth, "\t");
		view_number(view, item->id, "\t");
		view_number(view, flags, "\t");
		view_field(view, name ? name : "");
		view_text(view, "\n");
		if (sub)
			view_menu_items(view, menu, (struct MinList *)item->data, depth + 1);
	}
}

// Both the path field and a row can send Copy Path. In a row menu it
// arrives before the helper dismisses the menu with MENU_NONE.
static BOOL view_copy_path(int event, int value, char *path)
{
	if (event != DIALOGHOST_ACTION || value != DIALOG_LISTER_COPY_PATH)
		return FALSE;
	if (path[0] == '/')
		lister_clip_text(path, -1);
	return TRUE;
}

// The choice of the menu the helper shows: its ID, (UWORD)-1 for none
static UWORD view_menu_answer(ListerView *view, PopUpMenu *menu, PopUpItem **sel_item)
{
	char line[CHOOSER_PATH_BYTES];

	for (;;)
	{
		int value = 0;
		int event = dialoghost_read(view->host, VIEW_MENU_WAIT_MS, &value, line, sizeof(line));

		if (view_copy_path(event, value, line))
			continue;
		if (event == DIALOGHOST_GONE)
			view->failed = TRUE;
		if (event == DIALOGHOST_GONE || (event == DIALOGHOST_CODE && value == DIALOG_LISTER_MENU_NONE))
			return (UWORD)-1;
		if (event == DIALOGHOST_LINE && line[0] == 'p')
		{
			UWORD id = (UWORD)atoi(line + 1);
			PopUpItem *item = GetPopUpItem(menu, id);

			if (item && (item->flags & POPUPF_CHECKIT))
				item->flags ^= POPUPF_CHECKED;
			if (sel_item)
				*sel_item = item;
			return item ? id : (UWORD)-1;
		}
	}
}

UWORD linux_lister_view_popup(Lister *lister, struct Window *window, PopUpMenu *menu, PopUpItem **sel_item, UWORD code)
{
	ListerView *view = lister ? lister->view : NULL;

	if (!view || view->failed || window != lister->window)
		return DoPopUpMenu(window, menu, sel_item, code);
	if (sel_item)
		*sel_item = NULL;
	view_text(view, "panel-menu-clear\n");
	view_menu_items(view, menu, &menu->item_list, 0);
	view_text(view, "panel-menu-show\n");
	// The menu comes after the lines that still wait, and now
	view_flush(view, VIEW_STALL_MS);
	if (view->queued)
		view->failed = TRUE;
	return view->failed ? (UWORD)-1 : view_menu_answer(view, menu, sel_item);
}

/************************************ Events ************************************/

// The message Intuition would send for what the user did in the view
static void view_message(Lister *lister, ULONG class, UWORD code, UWORD qualifier, APTR address)
{
	struct IntuiMessage msg = {0};

	msg.Class = class;
	msg.Code = code;
	msg.Qualifier = qualifier;
	msg.IAddress = address;
	msg.IDCMPWindow = lister->window;
	CurrentTime(&msg.Seconds, &msg.Micros);
	lister->seconds = msg.Seconds;
	lister->micros = msg.Micros;
	lister_process_msg(lister, &msg);
}

// What the list of the lister is now; a function may be changing it
static void view_scan_now(Lister *lister, struct ViewScan *scan)
{
	DirBuffer *buffer = lister->cur_buffer;

	buffer_lock(buffer, FALSE);
	view_scan(buffer, lister->view, scan);
	buffer_unlock(buffer);
}

// Does the lister still have the rows its view shows, in their order?
static BOOL view_rows_current(Lister *lister)
{
	struct ViewScan scan;

	view_scan_now(lister, &scan);
	return scan.shape == lister->view->shape_hash && scan.count == lister->view->row_count;
}

static DirEntry *view_entry(Lister *lister, long row)
{
	DirEntry *entry = (DirEntry *)lister->cur_buffer->entry_list.mlh_Head;

	for (; row > 0 && entry->de_Node.dn_Succ; --row)
		entry = (DirEntry *)entry->de_Node.dn_Succ;
	return row == 0 && entry->de_Node.dn_Succ ? entry : NULL;
}

// "<state> <from> <to>": rows the user selected or deselected
static void view_select(Lister *lister, const char *text)
{
	DirBuffer *buffer = lister->cur_buffer;
	long state = 0, from = 0, to = -1;

	if (sscanf(text, "%ld %ld %ld", &state, &from, &to) != 3 || from < 0)
		return;
	for (DirEntry *entry = view_entry(lister, from); entry && entry->de_Node.dn_Succ && from <= to;
		 entry = (DirEntry *)entry->de_Node.dn_Succ, ++from)
	{
		// A click on a line of a device list opens it and selects nothing
		if (entry->de_Node.dn_Type == ENTRY_DEVICE || !(entry->de_Flags & ENTF_SELECTED) == !state)
			continue;
		entry->de_Flags ^= ENTF_SELECTED;
		select_update_info(entry, buffer);
	}
}

// The selection of the view is in: the status bar follows, and the view
// already shows what the lister has now
static void view_selected(Lister *lister)
{
	struct ViewScan scan;

	lister_refresh_display(lister, 0);
	select_show_info(lister, 1);
	view_scan_now(lister, &scan);
	lister->view->select_hash = scan.select;
}

// May the entry of a row get a new name here? Not while the lister works,
// in a list that is no directory, and not a line of a device list
static BOOL view_rename_allowed(Lister *lister, DirBuffer *buffer, DirEntry *entry)
{
	if (!entry || (lister->flags & (LISTERF_LOCK | LISTERF_BUSY)) || !(buffer->flags & DWF_VALID))
		return FALSE;
	return !buffer->buf_CustomHandler[0] && !(buffer->more_flags & DWF_TRASH) && entry->de_Node.dn_Type != ENTRY_DEVICE;
}

// A new name given to a row in the list: "<revision> <name>", the name as
// Linux has it. The file is renamed as an edit in a lister of DOpus renames
// it, and the directory is read again for the new order
static void view_rename(Lister *lister, long row, const char *text)
{
	DirBuffer *buffer = lister->cur_buffer;
	DirEntry *entry = view_entry(lister, row);
	char name[3 * 256], *host;
	BPTR dir;

	// The list shows the old name until the directory is read again
	lister->view->anew = TRUE;
	if (strtoul(text, &host, 10) != lister->view->revision || !view_rows_current(lister) || *host++ != ' ' || !*host ||
		HostNameToAmiga(name, sizeof(name), host) >= sizeof(name) || !view_rename_allowed(lister, buffer, entry) ||
		!strcmp(name, entry->de_Node.dn_Name) || !(dir = Lock(buffer->buf_Path, ACCESS_READ)))
		return;
	dir = CurrentDir(dir);
	if (Rename(entry->de_Node.dn_Name, name))
		file_colours_renamed(buffer->buf_HostDir, entry->de_Node.dn_Name, name);
	else
		DisplayBeep(GUI->screen_pointer);
	UnLock(CurrentDir(dir));
	read_directory(lister, buffer->buf_Path, GETDIRF_RESELECT);
}

// The menu of a row, or of the lister for a row without one. A choice may
// change what the rows show (the colour of a file): they go out again
static void view_menu(Lister *lister, long row)
{
	DirEntry *entry = row >= 0 ? view_entry(lister, row) : NULL;

	lister->view->anew = TRUE;
	if (!(environment->env->lister_options & LISTEROPTF_POPUP))
		return;
	if (!entry)
		backdrop_popup(lister->backdrop_info, 0, 0, 0, 0, 0, 0);
	else if (entry->de_Node.dn_Type != ENTRY_DEVICE && !(lister->cur_buffer->more_flags & DWF_TRASH))
		select_entry_popup(lister, entry, 0, 0, BPOPF_ICONS | BPOPF_STICKY);
}

static void view_lister_menu(Lister *lister)
{
	UWORD res = lister_listerpopup(lister, SELECTDOWN);

	if (res == (UWORD)-1)
		return;
	if (res & POPUP_HELPFLAG)
		help_menu_help(res & ~POPUP_HELPFLAG, 0);
	else
		lister_do_function(lister, res);
}

// A click on the title of a column sorts by its field; a list of lines of
// their own (devices, buffers) has no such fields
static void view_sort(Lister *lister, unsigned long field, UWORD qualifier)
{
	if (field < DISPLAY_LAST && !view_own_lines(lister->cur_buffer))
		lister_set_sort(lister, (short)field, qualifier);
}

// The padlock of the view: the format of the lister stays as it is
static void view_lock_format(Lister *lister, BOOL lock)
{
	if (lock)
		DOPUS_ATOMIC_OR(lister->more_flags, LISTERF_LOCK_FORMAT);
	else
		DOPUS_ATOMIC_AND(lister->more_flags, ~LISTERF_LOCK_FORMAT);
}

// A line of the view about its rows: "<kind><revision> <row> <qualifier>"
static void view_row_line(Lister *lister, char kind, const char *text)
{
	long row = 0, qualifier = 0;

	sscanf(text, "%ld %ld", &row, &qualifier);
	// As a click in its list does, work on the rows makes the lister the source
	if (!(lister->flags & (LISTERF_SOURCE | LISTERF_SOURCEDEST_LOCK)))
		lister_do_function(lister, MENU_LISTER_SOURCE);
	switch (kind)
	{
	case 's':
		view_select(lister, text);
		break;
	case 'S':
		view_selected(lister);
		break;
	case 'a':
		if (view_entry(lister, row))
			file_doubleclick(lister, view_entry(lister, row), (UWORD)qualifier);
		break;
	case 'm':
		view_menu(lister, row);
		break;
	}
}

// A line about another part of the view: "<kind><number> <number>"
static void view_part_line(Lister *lister, char kind, unsigned long first, const char *text)
{
	switch (kind)
	{
	case 'o':
		view_sort(lister, first, (UWORD)strtol(text, NULL, 10));
		break;
	case 'n':
		lister_name_click(lister, (UWORD)first);
		break;
	case 't':
		view_lister_menu(lister);
		break;
	case 'b':
		linux_trash_view_bar_run(lister, (short)first);
		break;
	case 'c':
		lister_command_popup(lister, SELECTDOWN, 0);
		break;
	case 'u':
		lister_parent_popup(lister, SELECTDOWN);
		break;
	case 'g':
		view_message(lister, IDCMP_GADGETUP, 0, (UWORD)first, &lister->parent_button);
		break;
	case 'k':
		view_lock_format(lister, first != 0);
		break;
	}
}

// A line of the view about the list. Lines about rows start with the
// revision of the rows they mean: older ones no longer fit the list, and
// neither do those that came before the view got the rows of now
static void view_line(Lister *lister, const char *line)
{
	ListerView *view = lister->view;
	char *text;
	// The first number of the line: the revision in a line about rows
	unsigned long first = strtoul(line + 1, &text, 10);
	BOOL rows = strchr("sSam", line[0]) != NULL;

	if (lister->flags & (LISTERF_LOCK | LISTERF_BUSY) ||
		(rows && (first != view->revision || !view_rows_current(lister))))
	{
		// The view shows the selection of the lister again
		view->select_hash = 0;
		return;
	}
	if (rows)
		view_row_line(lister, line[0], text);
	else
		view_part_line(lister, line[0], first, text);
}

static Cfg_Button *view_tool(Lister *lister, int at)
{
	Cfg_ButtonBank *bank = lister->toolbar ? lister->toolbar->buttons : NULL;

	for (Cfg_Button *button = bank ? (Cfg_Button *)bank->buttons.lh_Head : NULL; button && button->node.ln_Succ;
		 button = (Cfg_Button *)button->node.ln_Succ)
		if (at-- == 0)
			return button;
	return NULL;
}

// A button of the toolbar: value is its place * 4 + the mouse button
static void view_tool_run(Lister *lister, int value)
{
	static const short types[] = {FTYPE_LEFT_BUTTON, FTYPE_RIGHT_BUTTON, FTYPE_MID_BUTTON, FTYPE_LEFT_BUTTON};
	Cfg_Button *button = value >= 0 && !(lister->flags & LISTERF_LOCK) ? view_tool(lister, value / 4) : NULL;
	Cfg_Function *function = button ? button_valid(button, types[value % 4]) : NULL;

	if (function)
		function_launch_quick(FUNCTION_RUN_FUNCTION, function, lister);
}

static void view_drop_add(ListerView *view, int field, const char *host)
{
	struct ViewDrop *drop = calloc(1, sizeof(*drop));

	if (!drop || field < 0 || !linux_panel_dos_path(host, drop->path))
	{
		free(drop);
		return;
	}
	drop->flags = field % DIALOG_DROP_STRIDE;
	drop->next = view->drop;
	view->drop = drop;
	view->drop_row = field / DIALOG_DROP_STRIDE;
	++view->drop_count;
}

static void view_drop_arg(DOpusAppMessage *msg, short arg, struct ViewDrop *drop)
{
	char *name = FilePart(drop->path);
	char parent[DIALOG_PANEL_PATH_BYTES];
	BPTR lock;

	if (drop->flags & DIALOG_DROP_DIR)
	{
		// A directory goes by its own lock, without a name
		SetWBArg(msg, arg, 0, 0, global_memory_pool);
		msg->da_Msg.am_ArgList[arg].wa_Lock = Lock(drop->path, ACCESS_READ);
		return;
	}
	stccpy(parent, drop->path, name - drop->path + 1);
	if ((lock = Lock(parent, ACCESS_READ)))
	{
		SetWBArg(msg, arg, lock, name, global_memory_pool);
		UnLock(lock);
	}
}

// The files dropped on the view go to the lister as files dropped on its
// window, on the directory of the row they went on when there is one
static void view_drop_run(Lister *lister)
{
	ListerView *view = lister->view;
	DirEntry *over = view->drop_row > 0 ? view_entry(lister, view->drop_row - 1) : NULL;
	DOpusAppMessage *msg = NULL;
	short arg;

	// Not into another directory than the row had
	if (view->drop_count > 0 && !(lister->flags & LISTERF_LOCK) && (view->drop_row <= 0 || view_rows_current(lister)))
		msg = AllocAppMessage(global_memory_pool, GUI->appmsg_port, view->drop_count);
	// The list holds the last file first
	arg = msg ? msg->da_Msg.am_NumArgs : 0;
	for (struct ViewDrop *drop = view->drop; drop && arg > 0; drop = drop->next)
		view_drop_arg(msg, --arg, drop);
	view_free_drop(view);
	if (!msg)
		return;
	// As a drop on the AppWindow of the lister: the main task frees its reply
	msg->da_Msg.am_Type = MTYPE_APPWINDOW;
	msg->da_Msg.am_ID = WINDOW_LISTER;
	msg->da_Msg.am_UserData = (IPTR)lister;
	set_appmsg_data(msg, 0, 0, (IPTR)(over && over->de_Node.dn_Type >= ENTRY_DIRECTORY ? over : NULL));
	lister_receive_drop(lister, msg);
	ReplyAppMessage(msg);
}

static void view_code(Lister *lister, int code)
{
	switch (code)
	{
	case DIALOG_LISTER_CLOSE:
		view_message(lister, IDCMP_CLOSEWINDOW, 0, 0, NULL);
		break;
	case DIALOG_LISTER_ACTIVE:
		DOPUS_ATOMIC_STORE(last_view_lister, lister);
		view_message(lister, IDCMP_ACTIVEWINDOW, 0, 0, NULL);
		break;
	case DIALOG_LISTER_INACTIVE:
		view_message(lister, IDCMP_INACTIVEWINDOW, 0, 0, NULL);
		break;
	case DIALOG_LISTER_DROP:
		view_drop_run(lister);
		break;
	}
}

// A path entered in the view: as one entered in the path field
static void view_path(Lister *lister, const char *path)
{
	if (!lister->path_field)
		return;
	stccpy(lister->path_buffer, path, sizeof(lister->path_buffer));
	lister->view->path_hash = 0;
	view_message(lister, IDCMP_GADGETUP, 0, 0, lister->path_field);
}

// Was there any?
static BOOL view_events(Lister *lister)
{
	char line[CHOOSER_PATH_BYTES];
	int count;

	for (count = 0; count < VIEW_EVENTS_MAX && lister->view && lister->window; ++count)
	{
		int value = 0;
		int event = dialoghost_read(lister->view->host, 0, &value, line, sizeof(line));

		if (view_copy_path(event, value, line))
			continue;
		switch (event)
		{
		case DIALOGHOST_NONE:
			return count > 0;
		case DIALOGHOST_GONE:
			lister->view->failed = TRUE;
			return TRUE;
		case DIALOGHOST_CODE:
			view_code(lister, value);
			break;
		case DIALOGHOST_LINE:
			view_line(lister, line);
			break;
		case DIALOGHOST_BUTTON:
			view_tool_run(lister, value);
			break;
		case DIALOGHOST_RAWKEY:
			view_message(lister, IDCMP_RAWKEY, (UWORD)(value >> 16), (UWORD)value, NULL);
			break;
		case DIALOGHOST_PATH:
			view_path(lister, line);
			break;
		case DIALOGHOST_FIELD:
			view_drop_add(lister->view, value, line);
			break;
		case DIALOGHOST_ACTION:
			view_rename(lister, value, line);
			break;
		}
	}
	return count > 0;
}

// The state of the lister for its view, when it is time for it
static void view_refresh(Lister *lister, BOOL tick, BOOL acted)
{
	ListerView *view = lister->view;
	// New state only once the helper has the lines before it
	BOOL drained = view_drain(view, 0);
	BOOL idle;

	if (view->looked && !tick && !acted)
		return;
	if (drained)
		view_send_state(lister);
	view->looked = acted || !tick;
	idle = wakehost_now_ms() - view->news_ms > VIEW_IDLE_MS;
	StartTimer(view->timer, 0, 1000 * (view->looked ? VIEW_SOON_MS : idle ? VIEW_IDLE_TICK_MS : VIEW_TICK_MS));
}

// Does the window of the lister have to open again, in another look?
static BOOL view_reopen(Lister *lister)
{
	if (!lister->window || (lister->flags & LISTERF_BUSY))
		return FALSE;
	// Without its view the lister goes on in the frame of the desktop
	if (lister->view && lister->view->failed)
		lister->view_failed = TRUE;
	return !lister->view_hidden != !linux_lister_view_wanted(lister);
}

void linux_lister_view_poll(Lister *lister)
{
	if (!lister->window || (lister->more_flags & LISTERF_TITLEBARRED))
		return;
	if (lister->view)
	{
		BOOL tick = CheckTimer(lister->view->timer);
		BOOL acted = view_events(lister);

		if (lister->view && lister->window)
			view_refresh(lister, tick, acted);
	}
	if (view_reopen(lister))
	{
		lister_close(lister, 0);
		lister_open(lister, GUI->screen_pointer);
	}
}
