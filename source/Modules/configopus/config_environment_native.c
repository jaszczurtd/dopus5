/* Directory Opus 5, AxRT (Linux) port. */
#include "config_lib.h"
#include "config_environment.h"
#include "config_linux.h"
#include "config_native.h"
#include <proto/module.h>
#include <dopus/lister_priority.h>
#include <dopus/lister_spacing.h>
#include "../../Library/linux_dialog.h"
#include "../../Library/linux_dialog_host.h"
#include <dopus/linux_frames.h>
#include <Program/linux_places.h>

#include <stddef.h>
#include <stdlib.h>

enum { ENV_SAVE, ENV_USE, ENV_CANCEL };
enum {
	VALUE_DIRECT,
	VALUE_ROW_SPACING,
	VALUE_ICON_SPACING,
	VALUE_NAME_ROWS,
	VALUE_HIDDEN_OPACITY,
	VALUE_HIDDEN_SORT,
	VALUE_INVERTED,
	VALUE_EDIT_BUTTONS,
	VALUE_TERMINAL,
	VALUE_PRIORITY,
	VALUE_PICTURE_LAYOUT,
	VALUE_LINUX_LOOK,
	VALUE_PICTURE_BORDER,
	VALUE_PICTURE_REMAP,
	VALUE_PALETTE_RGB,
	VALUE_POPKEY,
	VALUE_COLOUR_PEN,
	VALUE_COLOUR_CUSTOM,
	VALUE_COLOUR_RGB,
	VALUE_ICON_FONT_LABEL,
	VALUE_LISTER_WIDTH,
	VALUE_LISTER_HEIGHT,
	VALUE_ICON_PEN,
	VALUE_TRASH_DAYS,
};

char *strstri(char *string, char *substring);

struct EnvField
{
	ULONG page, label;
	size_t offset, size;
	int kind, min, max, encoding;
	ULONG bit;
	const UWORD *choices;
};

#define MEMBER(field) offsetof(CFG_ENVR, field), sizeof(((CFG_ENVR *)0)->field)
#define CHECK(page, label, field, bit)                                                \
	{                                                                                 \
		page, label, MEMBER(field), DIALOG_FIELD_CHECK, 0, 1, VALUE_DIRECT, bit, NULL \
	}
#define INVERTED(page, label, field, bit)                                               \
	{                                                                                   \
		page, label, MEMBER(field), DIALOG_FIELD_CHECK, 0, 1, VALUE_INVERTED, bit, NULL \
	}
#define NUMBER(page, label, field, min, max)                                             \
	{                                                                                    \
		page, label, MEMBER(field), DIALOG_FIELD_NUMBER, min, max, VALUE_DIRECT, 0, NULL \
	}
#define ENV_TEXT_FIELD(page, label, field, kind)                                                       \
	{                                                                                                  \
		page, label, MEMBER(field), kind, 0, sizeof(((CFG_ENVR *)0)->field) - 1, VALUE_DIRECT, 0, NULL \
	}
#define TEXT(page, label, field) ENV_TEXT_FIELD(page, label, field, DIALOG_FIELD_TEXT)
#define PRIORITY(label, field)                                                                                       \
	{                                                                                                                \
		MSG_SETTINGS_SUB_PRI, label, MEMBER(settings.field), DIALOG_FIELD_NUMBER, -128, 127, VALUE_PRIORITY, 0, NULL \
	}
#define PICTURE(label, index, last, encoding, modes)                                                          \
	{                                                                                                         \
		MSG_ENVIRONMENT_SUB_PICTURES, label, MEMBER(env_BackgroundFlags[index]), DIALOG_FIELD_COMBO, 0, last, \
			encoding, 0, modes                                                                                \
	}
#define USER_COLOUR(index)                                                                             \
	{                                                                                                  \
		MSG_ENVIRONMENT_SUB_PALETTE, MSG_LINUX_USER_COLOUR, index, 0, DIALOG_FIELD_COLOR, 0, 0xffffff, \
			VALUE_PALETTE_RGB, 0, NULL                                                                 \
	}
#define LAST_PEN 23
#define LISTER_COLOUR(label, field, index, channel)                                                  \
	{MSG_ENVIRONMENT_SUB_LISTER_COLOURS,                                                             \
	 label,                                                                                          \
	 MEMBER(field[channel]),                                                                         \
	 DIALOG_FIELD_NUMBER,                                                                            \
	 0,                                                                                              \
	 LAST_PEN,                                                                                       \
	 VALUE_COLOUR_PEN,                                                                               \
	 channel,                                                                                        \
	 NULL},                                                                                          \
		{MSG_ENVIRONMENT_SUB_LISTER_COLOURS,                                                         \
		 label,                                                                                      \
		 MEMBER(env_Colours[index][channel]),                                                        \
		 DIALOG_FIELD_COLOR,                                                                         \
		 0,                                                                                          \
		 0xffffff,                                                                                   \
		 VALUE_COLOUR_RGB,                                                                           \
		 channel,                                                                                    \
		 NULL},                                                                                      \
	{                                                                                                \
		MSG_ENVIRONMENT_SUB_LISTER_COLOURS, label, MEMBER(env_ColourFlag), DIALOG_FIELD_CHECK, 0, 1, \
			VALUE_COLOUR_CUSTOM, 1UL << (index + channel * CUST_PENS), NULL                          \
	}
#define LISTER_COLOURS(label, field, index) LISTER_COLOUR(label, field, index, 0), LISTER_COLOUR(label, field, index, 1)
#define ICON_COLOUR(label, idx, field, min, max, kind, labels)                                                     \
	{                                                                                                              \
		MSG_ENVIRONMENT_SUB_ICON_COLOURS, label, MEMBER(field), kind, min, max, VALUE_ICON_FONT_LABEL, idx, labels \
	}
#define ICON_PEN(label, idx, field)                                                                                    \
	{                                                                                                                  \
		MSG_ENVIRONMENT_SUB_ICON_COLOURS, label, MEMBER(field), DIALOG_FIELD_NUMBER, 0, LAST_PEN, VALUE_ICON_PEN, idx, \
			NULL                                                                                                       \
	}
// A font (of the listers, of the icons) is one font field: "<name>/<size>"
#define FONT_FIELD_TEXT CONFIG_NATIVE_FONT_TEXT(sizeof(((CFG_ENVR *)0)->font_name[0]))
#define ICON_COLOURS(idx, fg, bg, style)                                                                    \
	ICON_COLOUR(MSG_LINUX_FONT_NAME, idx, font_name[idx], 0, FONT_FIELD_TEXT - 1, DIALOG_FIELD_FONT, NULL), \
		ICON_PEN(MSG_PALETTE_FOREGROUND, idx, fg), ICON_PEN(MSG_PALETTE_BACKGROUND, idx, bg),               \
		ICON_COLOUR(MSG_FONT_DRAWMODE, idx, style, 0, 3, DIALOG_FIELD_COMBO, icon_font_styles)

extern const UWORD _environment_listeredit_labels[];
static const UWORD date_formats[] = {
	MSG_SETTINGS_DATEFORMAT_DDMMMYY,
	MSG_SETTINGS_DATEFORMAT_YYMMDD,
	MSG_SETTINGS_DATEFORMAT_MMDDYY,
	MSG_SETTINGS_DATEFORMAT_DDMMYY,
};
static const UWORD desktop_defaults[] = {
	MSG_ENVIRONMENT_DEFAULT_NONE,
	MSG_ENVIRONMENT_DEFAULT_LEFTOUT,
	MSG_ENVIRONMENT_DEFAULT_MOVE,
	MSG_ENVIRONMENT_DEFAULT_COPY,
};
static const UWORD hide_methods[] = {
	MSG_SETTINGS_SUB_HIDE_CLOCK,
	MSG_SETTINGS_SUB_HIDE_NONE,
	MSG_SETTINGS_SUB_HIDE_ICON,
	MSG_SETTINGS_SUB_HIDE_MENU,
};
static const UWORD hidden_places[] = {
	MSG_LINUX_HIDDEN_SORT_MIXED,
	MSG_LINUX_HIDDEN_SORT_FIRST,
	MSG_LINUX_HIDDEN_SORT_LAST,
};
static const UWORD desktop_views[] = {
	MSG_LINUX_DESKTOP_VIEW_NAME,
	MSG_LINUX_DESKTOP_VIEW_ICON,
	MSG_LINUX_DESKTOP_VIEW_ACTION,
};
static const UWORD icon_font_styles[] = {MSG_FONT_TEXT, MSG_FONT_FIELD_TEXT, MSG_FONT_SHADOW, MSG_FONT_OUTLINE};
static const UWORD picture_layouts[] = {
	MSG_ENVIRONMENT_PICTURE_TILED,
	MSG_ENVIRONMENT_PICTURE_CENTERED,
	MSG_ENVIRONMENT_PICTURE_STRETCHED,
};
static const UWORD picture_borders[] = {
	MSG_ENVIRONMENT_PICTURE_NORMAL,
	MSG_ENVIRONMENT_PICTURE_BLACK,
	MSG_ENVIRONMENT_PICTURE_WHITE,
};
static const UWORD picture_precision[] = {
	MSG_ENVIRONMENT_PICTURE_NONE,
	MSG_ENVIRONMENT_PICTURE_GUI,
	MSG_ENVIRONMENT_PICTURE_ICON,
	MSG_ENVIRONMENT_PICTURE_IMAGE,
	MSG_ENVIRONMENT_PICTURE_EXACT,
};
#define PICTURE_REMAP_BITS \
	(ENVBF_PRECISION_NONE | ENVBF_PRECISION_GUI | ENVBF_PRECISION_ICON | ENVBF_PRECISION_IMAGE | ENVBF_PRECISION_EXACT)

enum { LINUX_LOOK_AMIGA, LINUX_LOOK_MIXED, LINUX_LOOK_GTK };
static const UWORD linux_looks[] = {
	[LINUX_LOOK_AMIGA] = MSG_LINUX_LOOK_AMIGA,
	[LINUX_LOOK_MIXED] = MSG_LINUX_LOOK_MIXED,
	[LINUX_LOOK_GTK] = MSG_LINUX_LOOK_GTK,
};

static const struct EnvField env_fields[] = {
	CHECK(MSG_LINUX_FONTS_FRAMES, MSG_LINUX_DESKTOP_FONTS, env_flags, ENVF_LINUX_FONTS),
	{MSG_LINUX_FONTS_FRAMES,
	 MSG_LINUX_LOOK,
	 MEMBER(env_flags),
	 DIALOG_FIELD_COMBO,
	 0,
	 2,
	 VALUE_LINUX_LOOK,
	 0,
	 linux_looks},
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_ENVIRONMENT_SCREENMODE_FONT,
	 MEMBER(font_name[FONT_DIRS]),
	 DIALOG_FIELD_FONT,
	 0,
	 FONT_FIELD_TEXT - 1,
	 VALUE_DIRECT,
	 FONT_DIRS,
	 NULL},
	TEXT(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_ENVIRONMENT_LISTER_STATUS, status_text),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_ENVIRONMENT_FIELD_TITLES, lister_options, LISTEROPTF_TITLES),
	INVERTED(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_LINUX_FOLDER_ICONS, env_lister_flags, ENVLF_NO_FOLDER_ICONS),
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_LINUX_ICON_SPACING,
	 MEMBER(env_icon_spacing),
	 DIALOG_FIELD_NUMBER,
	 0,
	 LISTER_ICON_SPACING_MAX,
	 VALUE_ICON_SPACING,
	 0,
	 NULL},
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_ENVIRONMENT_HIDE_PADLOCK, lister_options, LISTEROPTF_NO_PADLOCK),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_ENVIRONMENT_DUAL_DEFAULT, lister_options, LISTEROPTF_DUAL_DEFAULT),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_ENVIRONMENT_STRIPED_ROWS, env_flags, ENVF_STRIPED_ROWS),
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_LINUX_NAME_ROWS,
	 MEMBER(env_name_rows),
	 DIALOG_FIELD_NUMBER,
	 1,
	 9,
	 VALUE_NAME_ROWS,
	 0,
	 NULL},
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_ENVIRONMENT_LISTER_SPACING,
	 MEMBER(env_lister_spacing),
	 DIALOG_FIELD_NUMBER,
	 0,
	 LISTER_SPACING_MAX,
	 VALUE_ROW_SPACING,
	 0,
	 NULL},
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_LINUX_SIZE_UNITS, env_lister_flags, ENVLF_SIZE_UNITS),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_LINUX_SHOW_HIDDEN, env_lister_flags, ENVLF_SHOW_HIDDEN),
	// On the row of the option, available while it is on
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_LINUX_HIDDEN_OPACITY,
	 MEMBER(env_hidden_opacity),
	 DIALOG_FIELD_NUMBER,
	 0,
	 100,
	 VALUE_HIDDEN_OPACITY,
	 0,
	 NULL},
	// Below it, available while the option is on
	{MSG_ENVIRONMENT_SUB_LISTER_DISPLAY,
	 MSG_LINUX_HIDDEN_SORT,
	 MEMBER(env_hidden_sort),
	 DIALOG_FIELD_COMBO,
	 LISTER_HIDDEN_MIXED,
	 LISTER_HIDDEN_LAST,
	 VALUE_HIDDEN_SORT,
	 0,
	 hidden_places},
	INVERTED(MSG_ENVIRONMENT_SUB_LISTER_DISPLAY, MSG_LINUX_PREVIEW, env_lister_flags, ENVLF_NO_PREVIEW),

	INVERTED(MSG_ENVIRONMENT_SUB_PICTURES,
			 MSG_ENVIRONMENT_OPTIONS_ENABLE_PATTERN,
			 display_options,
			 DISPOPTF_NO_BACKDROP),
	ENV_TEXT_FIELD(MSG_ENVIRONMENT_SUB_PICTURES,
				   MSG_ENVIRONMENT_PICTURE_DESKTOP,
				   env_BackgroundPic[0],
				   DIALOG_FIELD_FILE),
	PICTURE(MSG_LINUX_DESKTOP_LAYOUT, 0, 2, VALUE_PICTURE_LAYOUT, picture_layouts),
	PICTURE(MSG_LINUX_DESKTOP_BORDER, 0, 2, VALUE_PICTURE_BORDER, picture_borders),
	PICTURE(MSG_LINUX_DESKTOP_REMAP, 0, 4, VALUE_PICTURE_REMAP, picture_precision),
	ENV_TEXT_FIELD(MSG_ENVIRONMENT_SUB_PICTURES,
				   MSG_ENVIRONMENT_PICTURE_LISTER,
				   env_BackgroundPic[1],
				   DIALOG_FIELD_FILE),
	PICTURE(MSG_LINUX_LISTER_LAYOUT, 1, 1, VALUE_PICTURE_LAYOUT, picture_layouts),
	PICTURE(MSG_LINUX_LISTER_BORDER, 1, 2, VALUE_PICTURE_BORDER, picture_borders),
	PICTURE(MSG_LINUX_LISTER_REMAP, 1, 4, VALUE_PICTURE_REMAP, picture_precision),
	ENV_TEXT_FIELD(MSG_ENVIRONMENT_SUB_PICTURES,
				   MSG_ENVIRONMENT_PICTURE_REQUESTER,
				   env_BackgroundPic[2],
				   DIALOG_FIELD_FILE),
	PICTURE(MSG_LINUX_REQUESTER_LAYOUT, 2, 1, VALUE_PICTURE_LAYOUT, picture_layouts),
	PICTURE(MSG_LINUX_REQUESTER_BORDER, 2, 2, VALUE_PICTURE_BORDER, picture_borders),
	PICTURE(MSG_LINUX_REQUESTER_REMAP, 2, 4, VALUE_PICTURE_REMAP, picture_precision),
	ENV_TEXT_FIELD(MSG_ENVIRONMENT_SUB_PICTURES, MSG_ENVIRONMENT_THEMES_PATH, themes_location, DIALOG_FIELD_DIRECTORY),

	CHECK(MSG_ENVIRONMENT_SUB_DESKTOP,
		  MSG_ENVIRONMENT_OPTIONS_SHOW_DT_FIRST,
		  display_options,
		  DISPOPTF_SHOW_DATATYPES_FIRST),
	CHECK(MSG_ENVIRONMENT_SUB_DESKTOP, MSG_ENVIRONMENT_OPTIONS_ENABLE_SHORTCUTS, env_flags, ENVF_ENABLE_SHORTCUTS),
	ENV_TEXT_FIELD(MSG_ENVIRONMENT_SUB_DESKTOP, MSG_LINUX_DESKTOP_DIRECTORY, desktop_location, DIALOG_FIELD_DIRECTORY),
	{MSG_ENVIRONMENT_SUB_DESKTOP,
	 MSG_LINUX_DESKTOP_VIEW,
	 MEMBER(env_desktop_view),
	 DIALOG_FIELD_COMBO,
	 ENV_DESKTOP_VIEW_NAME,
	 ENV_DESKTOP_VIEW_ACTION,
	 VALUE_DIRECT,
	 0,
	 desktop_views},
	CHECK(MSG_ENVIRONMENT_SUB_DESKTOP, MSG_ENVIRONMENT_DESKTOP_ENABLE, env_flags, ENVF_DESKTOP_FOLDER),
	{MSG_ENVIRONMENT_SUB_DESKTOP,
	 MSG_ENVIRONMENT_DESKTOP_DEFAULT,
	 MEMBER(desktop_popup_default),
	 DIALOG_FIELD_COMBO,
	 0,
	 3,
	 VALUE_DIRECT,
	 0,
	 desktop_defaults},

	INVERTED(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_NEW_DEVICELIST, lister_options, LISTEROPTF_DEVICES),
	INVERTED(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_2XCLICK_EDITING, lister_options, LISTEROPTF_2XCLICK),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_SIMPLE_REFRESH, lister_options, LISTEROPTF_SIMPLE),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_USE_SNAPSHOT, lister_options, LISTEROPTF_SNAPSHOT),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_NAME_POPUP, lister_options, LISTEROPTF_POPUP),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_DROP_SUBDIR, lister_options, LISTEROPTF_SUBDROP),
	INVERTED(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS,
			 MSG_ENVIRONMENT_NO_ACTIVE_SELECT,
			 lister_options,
			 LISTEROPTF_NOACTIVESELECT),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_VOSTY_ZOOM, lister_options, LISTEROPTF_VOSTY_ZOOM),
	CHECK(MSG_ENVIRONMENT_SUB_LISTER_OPTIONS, MSG_ENVIRONMENT_FULL_PATH, lister_options, LISTEROPTF_FULL_PATH),
	{MSG_ENVIRONMENT_SUB_LISTER_OPTIONS,
	 MSG_ENVIRONMENT_LISTER_EDITING,
	 MEMBER(lister_options),
	 DIALOG_FIELD_COMBO,
	 0,
	 3,
	 VALUE_EDIT_BUTTONS,
	 LISTEROPTF_EDIT_BOTH,
	 _environment_listeredit_labels},

	{MSG_ENVIRONMENT_SUB_LISTER_DEFAULT,
	 MSG_ENVIRONMENT_SCREENMODE_WIDTH,
	 MEMBER(lister_width),
	 DIALOG_FIELD_NUMBER,
	 64,
	 32767,
	 VALUE_LISTER_WIDTH,
	 0,
	 NULL},
	{MSG_ENVIRONMENT_SUB_LISTER_DEFAULT,
	 MSG_ENVIRONMENT_SCREENMODE_HEIGHT,
	 MEMBER(lister_height),
	 DIALOG_FIELD_NUMBER,
	 32,
	 32767,
	 VALUE_LISTER_HEIGHT,
	 0,
	 NULL},
	// The list format of new listers: Set... opens its editor
	// (listerformat.module, edit_default_format())
	{MSG_ENVIRONMENT_SUB_LISTER_DEFAULT,
	 MSG_ENVIRONMENT_DEFAULT_FORMAT,
	 MEMBER(list_format),
	 DIALOG_FIELD_BUTTON,
	 0,
	 0,
	 VALUE_DIRECT,
	 0,
	 NULL},

	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_UPDATE_FREE_SPACE, settings.copy_flags, COPY_UPDATE),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_SET_ARCHIVE_BIT, settings.copy_flags, COPY_ARC),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_COPY_DATESTAMP, settings.copy_flags, COPY_DATE),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_COPY_PROTECTION, settings.copy_flags, COPY_PROT),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_COPY_COMMENT, settings.copy_flags, COPY_NOTE),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_VERBOSE_REPLACE, settings.replace_flags, REPLACEF_VERBOSE_REPLACE),
	CHECK(MSG_SETTINGS_SUB_COPY, MSG_SETTINGS_CHECK_VERSION, settings.replace_flags, REPLACEF_CHECK_VERSION),

	CHECK(MSG_SETTINGS_SUB_DELETE, MSG_SETTINGS_COMMENCING_DELETE, settings.delete_flags, DELETE_ASK),
	CHECK(MSG_SETTINGS_SUB_DELETE, MSG_SETTINGS_DELETING_FILES, settings.delete_flags, DELETE_FILES),
	CHECK(MSG_SETTINGS_SUB_DELETE, MSG_SETTINGS_DELETING_DIRS, settings.delete_flags, DELETE_DIRS),
	INVERTED(MSG_SETTINGS_SUB_DELETE, MSG_LINUX_DELETE_TRASH, settings.delete_flags, DELETE_PERMANENT),
	// The age at which files leave the Trash of the desktop, also those of
	// other programs (Program/linux_trash.c); 0 is ENV_TRASH_DAYS
	INVERTED(MSG_SETTINGS_SUB_DELETE, MSG_LINUX_TRASH_EXPIRE, env_flags, ENVF_LINUX_TRASH_KEEP),
	{MSG_SETTINGS_SUB_DELETE,
	 MSG_LINUX_TRASH_DAYS,
	 MEMBER(env_trash_days),
	 DIALOG_FIELD_NUMBER,
	 1,
	 3650,
	 VALUE_TRASH_DAYS,
	 0,
	 NULL},

	NUMBER(MSG_SETTINGS_SUB_DIRECTORIES, MSG_SETTINGS_CACHING_MAX_BUFFERS, settings.max_buffer_count, 0, 9999),
	CHECK(MSG_SETTINGS_SUB_DIRECTORIES, MSG_SETTINGS_DISABLE_CACHING, settings.dir_flags, DIRFLAGS_DISABLE_CACHING),
	CHECK(MSG_SETTINGS_SUB_DIRECTORIES,
		  MSG_SETTINGS_REREAD_CHANGED_BUFFERS,
		  settings.dir_flags,
		  DIRFLAGS_REREAD_CHANGED),
	CHECK(MSG_SETTINGS_SUB_DIRECTORIES, MSG_SETTINGS_ENABLE_MUFS, settings.general_flags, GENERALF_ENABLE_MUFS),
	// No Maximum Filename Length: every load makes it MAX_FILENAME_LEN
	// (environment_linux_fixed() in Program/environment.c)

	NUMBER(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_ICON_SPACE_X, env_icon_space_x, 1, 9999),
	NUMBER(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_ICON_SPACE_Y, env_icon_space_y, 1, 9999),
	NUMBER(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_ICON_GRID_X, env_icon_grid_x, 1, 9999),
	NUMBER(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_ICON_GRID_Y, env_icon_grid_y, 1, 9999),
	NUMBER(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_LINUX_ICON_LABEL_ROWS, env_icon_label_rows, 1, 9),
	CHECK(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_BENIFY, env_flags, ENVF_BENIFY),
	CHECK(MSG_ENVIRONMENT_SUB_ICON_LAYOUT, MSG_ENVIRONMENT_AUTO_SNAPSHOT, env_flags, ENVF_AUTO_SNAPSHOT),

	// No Cache icon images: icon.library 44 of AxRT draws the icons, and the
	// cache of DOpus stays unused (Library/icon_cache.c)
	INVERTED(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_REMAP_ICONS, desktop_flags, DESKTOPF_NO_REMAP),
	INVERTED(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_BORDERS_ON, desktop_flags, DESKTOPF_NO_BORDERS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_FULL_TRANSPARENCY, desktop_flags, DESKTOPF_TRANSPARENCY),
	INVERTED(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_ARROW_ON, desktop_flags, DESKTOPF_NO_ARROW),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_SPLIT_LABELS, desktop_flags, DESKTOPF_SPLIT_LABELS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_OPTIONS_ICONPOS, display_options, DISPOPTF_ICON_POS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_OPTIONS_REMOVE_OPUS, display_options, DISPOPTF_REMOPUSPOS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS,
		  MSG_ENVIRONMENT_OPTIONS_REALTIME_SCROLL,
		  display_options,
		  DISPOPTF_REALTIME_SCROLL),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_SETTINGS_PERFORM_ALL_ACTIONS, settings.icon_flags, ICONFLAG_DOUNTOICONS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_SETTINGS_SELECT_ICONS_AUTOMATICALLY, settings.icon_flags, ICONFLAG_AUTOSELECT),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_SETTINGS_TRAP_MORE, settings.icon_flags, ICONFLAG_TRAP_MORE),
	INVERTED(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_DISABLE_NOLABELS, desktop_flags, DESKTOPF_NO_NOLABELS),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_SMART_ICON_COPY, desktop_flags, DESKTOPF_SMART_ICONCOPY),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_FORCE_LABELSPLIT, desktop_flags, DESKTOPF_FORCE_SPLIT),
	CHECK(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_QUICK_ICON_DRAG, desktop_flags, DESKTOPF_QUICK_DRAG),
	INVERTED(MSG_ENVIRONMENT_SUB_ICONS, MSG_ENVIRONMENT_CUSTOM_DRAG, desktop_flags, DESKTOPF_NO_CUSTOMDRAG),
	ICON_COLOURS(FONT_ICONS, icon_fpen, icon_bpen, icon_style),
	ICON_COLOURS(FONT_WINDOW_ICONS, iconw_fpen, iconw_bpen, iconw_style),

	{MSG_ENVIRONMENT_SUB_LAUNCHING,
	 MSG_ENVIRONMENT_OUTPUT_DEVICE,
	 MEMBER(output_device),
	 DIALOG_FIELD_TEXT,
	 0,
	 sizeof(((CFG_ENVR *)0)->output_device) - 1,
	 VALUE_TERMINAL,
	 0,
	 NULL},
	INVERTED(MSG_ENVIRONMENT_SUB_LAUNCHING, MSG_LINUX_TERMINAL_KEEP, env_flags, ENVF_TERMINAL_CLOSE),
	NUMBER(MSG_ENVIRONMENT_SUB_LAUNCHING, MSG_ENVIRONMENT_CLL, settings.command_line_length, 256, 9999),

	{MSG_SETTINGS_SUB_DATE_FORMAT,
	 MSG_SETTINGS_SUB_DATE_FORMAT,
	 MEMBER(settings.date_format),
	 DIALOG_FIELD_COMBO,
	 0,
	 3,
	 VALUE_DIRECT,
	 0,
	 date_formats},
	CHECK(MSG_SETTINGS_SUB_DATE_FORMAT, MSG_SETTINGS_NAME_SUBSTITUTION, settings.date_flags, DATE_SUBST),
	CHECK(MSG_SETTINGS_SUB_DATE_FORMAT, MSG_SETTINGS_12_HOUR_CLOCK, settings.date_flags, DATE_12HOUR),
	CHECK(MSG_SETTINGS_SUB_DATE_FORMAT, MSG_SETTINGS_THOUSANDS_SEPS, settings.date_flags, DATE_1000SEP),
	TEXT(MSG_SETTINGS_SUB_DATE_FORMAT, MSG_ENVIRONMENT_CLOCK_FORMAT, clock_format),
	{MSG_SETTINGS_SUB_HIDE,
	 MSG_SETTINGS_SUB_HIDE_TITLE,
	 MEMBER(settings.hide_method),
	 DIALOG_FIELD_COMBO,
	 0,
	 3,
	 VALUE_DIRECT,
	 0,
	 hide_methods},
	{MSG_SETTINGS_SUB_HIDE, MSG_SETTINGS_POPKEY, 0, 0, DIALOG_FIELD_TEXT, 0, 127, VALUE_POPKEY, 0, NULL},

	CHECK(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_MOUSE_HOOK, settings.general_flags, GENERALF_MOUSE_HOOK),
	CHECK(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_QUICK_QUIT, settings.general_flags, GENERALF_QUICK_QUIT),
	CHECK(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_EXTENDED_KEY, settings.general_flags, GENERALF_EXTENDED_KEY),
	CHECK(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_FILETYPE_SNIFFER, settings.general_flags, GENERALF_FILETYPE_SNIFFER),
	CHECK(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_THIN_BORDERS, display_options, DISPOPTF_THIN_BORDERS),
	TEXT(MSG_SETTINGS_SUB_MISC, MSG_ENVIRONMENT_SCREEN_TITLE, scr_title_text),
	NUMBER(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_POPUP_DELAY, settings.popup_delay, 1, 50),
	NUMBER(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_MAX_OPENWITH, settings.max_openwith, 0, 100),
	NUMBER(MSG_SETTINGS_SUB_MISC, MSG_SETTINGS_WHEEL_SCROLL_LINES, env_wheel_scroll_lines, 1, 9999),

	// The main process stays below the listers, and they have
	// LISTER_PRI_LINUX, busy or not (dopus/lister_priority.h)
	{MSG_SETTINGS_SUB_PRI,
	 MSG_SETTINGS_PRI_MAIN,
	 MEMBER(settings.pri_main[0]),
	 DIALOG_FIELD_NUMBER,
	 -128,
	 LISTER_PRI_LINUX - 1,
	 VALUE_PRIORITY,
	 0,
	 NULL},
	PRIORITY(MSG_LINUX_MAIN_BUSY, pri_main[1]),

	NUMBER(MSG_ENVIRONMENT_SUB_PALETTE, MSG_ENVIRONMENT_PALETTE_COUNT, palette_count, 0, 16),
	USER_COLOUR(0),
	USER_COLOUR(1),
	USER_COLOUR(2),
	USER_COLOUR(3),
	USER_COLOUR(4),
	USER_COLOUR(5),
	USER_COLOUR(6),
	USER_COLOUR(7),
	USER_COLOUR(8),
	USER_COLOUR(9),
	USER_COLOUR(10),
	USER_COLOUR(11),
	USER_COLOUR(12),
	USER_COLOUR(13),
	USER_COLOUR(14),
	USER_COLOUR(15),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_FILES, list_format.files_unsel, ENVCOL_FILES_UNSEL),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_DIRS, list_format.dirs_unsel, ENVCOL_DIRS_UNSEL),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_SEL_FILES, list_format.files_sel, ENVCOL_FILES_SEL),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_SEL_DIRS, list_format.dirs_sel, ENVCOL_DIRS_SEL),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_SOURCE, source_col, ENVCOL_SOURCE),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_DEST, dest_col, ENVCOL_DEST),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_DEVICES, devices_col, ENVCOL_DEVICES),
	LISTER_COLOURS(MSG_ENVIRONMENT_LISTER_VOLUMES, volumes_col, ENVCOL_VOLUMES),
	LISTER_COLOURS(MSG_ENVIRONMENT_GAUGE_COLOUR, gauge_col, ENVCOL_GAUGE),
	LISTER_COLOURS(MSG_ENVIRONMENT_TOOLTIP_COLOUR, tooltip_col, ENVCOL_TOOLTIP),
	LISTER_COLOURS(MSG_ENVIRONMENT_STRIPE_COLOUR, stripe_col, ENVCOL_STRIPE),

	{MSG_LINUX_DEVICE_LIST,
	 MSG_LINUX_PLACES,
	 0,
	 0,
	 DIALOG_FIELD_PLACE_LIST,
	 0,
	 PLACES_PATH_LEN - 1,
	 VALUE_DIRECT,
	 0,
	 NULL},
	INVERTED(MSG_LINUX_DEVICE_LIST, MSG_LINUX_SHOW_MEDIA, env_flags, ENVF_LINUX_NO_MEDIA),
	CHECK(MSG_SETTINGS_SUB_PATHLIST, MSG_SETTINGS_USE_PATHLIST, env_flags, ENVF_USE_PATHLIST),
	{MSG_SETTINGS_SUB_PATHLIST, 0, 0, 0, DIALOG_FIELD_PATH_LIST, 0, DOPUS_PATH_SIZE - 1, VALUE_DIRECT, 0, NULL},
	CHECK(MSG_SETTINGS_SUB_SOUNDLIST,
		  MSG_SETTINGS_EXCLUSIVE_SOUND,
		  settings.general_flags,
		  GENERALF_EXCLUSIVE_STARTUP_SND),
};

#define FIELD_COUNT (sizeof(env_fields) / sizeof(env_fields[0]))

#define ENV_CODES_MAX 64

struct EnvForm
{
	struct DialogField fields[DIALOG_FORM_FIELDS_MAX];
	const char *choices[FIELD_COUNT][5];
	const char *codes[2][ENV_CODES_MAX]; /* of Status Text and Clock Format */
	char test[32];						 /* the caption of the Test buttons of the sounds */
	char labels[DIALOG_FORM_FIELDS_MAX][128];
	char popkey[128];
	struct DialogPen pens[LAST_PEN + 1];
	int palette_fields[ENV_MAX_USER_PENS]; /* 1-based fields of the user pens' colours */
	char reserved[DIALOG_PLACE_RESERVED_MAX][PLACES_NAME_LEN + 1];
	const char *reserved_names[DIALOG_PLACE_RESERVED_MAX];
	char fonts[4][FONT_FIELD_TEXT];		  /* font fields, by the kind of font */
	char font_directory[DOPUS_PATH_SIZE]; /* FONTS: on the host */
	char work[DOPUS_PATH_SIZE];
};

enum EnvEditKind {
	ENV_DRIVE_HIDDEN,
	ENV_SOUND_FILE,
	ENV_SOUND_VOLUME,
	ENV_SOUND_TEST, /* a button beside the volume that plays the file (test_sound()) */
	ENV_AUTOSTART,
	ENV_UPDATE_CHECK,
	ENV_FOLDERS
};

struct EnvEdit
{
	const char *page, *label;
	int kind;
	union
	{
		Att_Node *drive;
		Cfg_SoundEntry *sound;
		int *state;	 // start at login, the program for folders
		ULONG *env_flags;
	} target;
	BOOL changed;
	int number;
	char file[sizeof(((Cfg_SoundEntry *)0)->dse_Sound)];
};

#define PATH_FIELD (FIELD_COUNT - 2)
#define PLACE_FIELD (FIELD_COUNT - 5)  // On the Device List page
#define EXTRA_FIELDS_START FIELD_COUNT
#define EXTRA_FIELDS_MAX (DIALOG_FORM_FIELDS_MAX - EXTRA_FIELDS_START)

static unsigned int prepare_extras(config_env_data *data, struct EnvEdit *edits)
{
	unsigned int count = 0;
	// The Startup page comes last, on a page of its own (the dialog keeps
	// the fields of a page together): its fields keep their place
	const BOOL autostart = data->autostart_initial >= 0, folders = data->folders_initial >= 0;
	const unsigned int limit = EXTRA_FIELDS_MAX - autostart - folders - 1;
	const char *sounds = GetString(locale, MSG_SETTINGS_SUB_SOUNDLIST);
	for (Cfg_SoundEntry *sound = (Cfg_SoundEntry *)data->sound_list.mlh_Head;
		 sound->dse_Node.ln_Succ && count + 3 <= limit;
		 sound = (Cfg_SoundEntry *)sound->dse_Node.ln_Succ)
		for (int kind = ENV_SOUND_FILE; kind <= ENV_SOUND_TEST; ++kind)
			edits[count++] =
				(struct EnvEdit){.kind = kind, .page = sounds, .label = sound->dse_Name, .target.sound = sound};
	const char *drives = GetString(locale, MSG_ENVIRONMENT_HIDDEN_DRIVES);
	// Only the drives hidden on the desktop: it shows no DOS devices on AxRT
	// (places_shown() in Program/linux_places.c), so the drives hidden while
	// no disk is in them change nothing. Without desktop_drives[1] that list
	// stays in the environment as it is (_config_env_update_drives_list())
	_config_env_build_drive_list(data, 0);
	if (data->desktop_drives[0])
	{
		_config_env_fix_drive_list(data, DESKTOP_HIDE);
		for (Att_Node *drive = (Att_Node *)data->desktop_drives[0]->list.lh_Head; drive->node.ln_Succ && count < limit;
			 drive = (Att_Node *)drive->node.ln_Succ)
			edits[count++] = (struct EnvEdit){.kind = ENV_DRIVE_HIDDEN,
											  .page = drives,
											  .label = GetString(locale, MSG_LINUX_DRIVE_HIDE),
											  .target.drive = drive};
	}
	if (autostart)
		edits[count++] = (struct EnvEdit){.kind = ENV_AUTOSTART,
										  .page = GetString(locale, MSG_LINUX_STARTUP),
										  .label = GetString(locale, MSG_LINUX_AUTOSTART),
										  .target.state = &data->autostart_state};
	if (folders)
		edits[count++] = (struct EnvEdit){.kind = ENV_FOLDERS,
										  .page = GetString(locale, MSG_LINUX_STARTUP),
										  .label = GetString(locale, MSG_LINUX_FOLDERS),
										  .target.state = &data->folders_state};
	// The check for a new version (Program/linux_tray.c), on until turned off
	edits[count++] = (struct EnvEdit){.kind = ENV_UPDATE_CHECK,
									  .page = GetString(locale, MSG_LINUX_STARTUP),
									  .label = GetString(locale, MSG_LINUX_UPDATE_CHECK),
									  .target.env_flags = &data->config->env_flags};
	return count;
}

static void add_extra_field(struct EnvForm *form, unsigned int i, const struct EnvEdit *edit)
{
	char *label = form->labels[i];
	struct DialogField *field = &form->fields[i];
	*field = (struct DialogField){.page = edit->page, .label = label};
	if (edit->kind == ENV_AUTOSTART || edit->kind == ENV_FOLDERS || edit->kind == ENV_UPDATE_CHECK)
	{
		stccpy(label, edit->label, sizeof(form->labels[i]));
		field->kind = DIALOG_FIELD_CHECK;
		field->maximum = 1;
		field->number = edit->kind == ENV_UPDATE_CHECK ? !(*edit->target.env_flags & ENVF_LINUX_NO_UPDATE_CHECK)
													   : *edit->target.state != 0;
	}
	else if (edit->kind == ENV_DRIVE_HIDDEN)
	{
		const char *name = edit->target.drive->node.ln_Name;
		snprintf(label, sizeof(form->labels[i]), "%s %.*s", edit->label, (int)strcspn(name, "\a"), name);
		field->kind = DIALOG_FIELD_CHECK;
		field->maximum = 1;
		field->number = (edit->target.drive->node.lve_Flags & LVEF_SELECTED) != 0;
	}
	else if (edit->kind == ENV_SOUND_FILE)
	{
		stccpy(label, edit->label, sizeof(form->labels[i]));
		field->kind = DIALOG_FIELD_FILE;
		field->maximum = sizeof(edit->target.sound->dse_Sound) - 1;
		field->text = edit->target.sound->dse_Sound;
	}
	else if (edit->kind == ENV_SOUND_TEST)
	{
		// On the row of the volume, with the file and the volume of the form:
		// the two fields before it (prepare_extras()), whose 1-based indices
		// are i - 1 and i
		snprintf(label, sizeof(form->labels[i]), "%s - %s", edit->label, form->test);
		field->kind = DIALOG_FIELD_BUTTON;
		field->text = form->test;
		field->text_options = DIALOG_TEXT_BESIDE;
		field->action_fields[0] = i - 1;
		field->action_fields[1] = i;
	}
	else
	{
		snprintf(label, sizeof(form->labels[i]), "%s - %s", edit->label, GetString(locale, MSG_LINUX_SOUND_VOLUME));
		field->kind = DIALOG_FIELD_NUMBER;
		field->maximum = 64;
		field->number = edit->target.sound->dse_Sound[0] ? edit->target.sound->dse_Volume : 64;
	}
}

static BOOL read_extra(struct EnvEdit *edit, const char *value)
{
	// The Test button of a sound changes nothing
	if (edit->kind == ENV_SOUND_TEST)
		return TRUE;
	if (edit->kind == ENV_SOUND_FILE)
	{
		if (strlen(value) >= sizeof(edit->file))
			return FALSE;
		strcpy(edit->file, value);
	}
	else
	{
		char *end;
		long number = strtol(value, &end, 10);
		if (!*value || *end || number < 0 || number > (edit->kind == ENV_SOUND_VOLUME ? 64 : 1))
			return FALSE;
		edit->number = number;
	}
	edit->changed = TRUE;
	return TRUE;
}

static void apply_extras(const struct EnvEdit *edits, unsigned int count)
{
	for (unsigned int i = 0; i < count; ++i)
	{
		const struct EnvEdit *edit = &edits[i];
		if (!edit->changed)
			continue;
		if (edit->kind == ENV_AUTOSTART || edit->kind == ENV_FOLDERS)
		{
			*edit->target.state = edit->number;
			continue;
		}
		if (edit->kind == ENV_UPDATE_CHECK)
		{
			if (edit->number)
				*edit->target.env_flags &= ~ENVF_LINUX_NO_UPDATE_CHECK;
			else
				*edit->target.env_flags |= ENVF_LINUX_NO_UPDATE_CHECK;
			continue;
		}
		if (edit->kind == ENV_DRIVE_HIDDEN)
		{
			if (edit->number)
				edit->target.drive->node.lve_Flags |= LVEF_SELECTED;
			else
				edit->target.drive->node.lve_Flags &= ~LVEF_SELECTED;
			continue;
		}
		Cfg_SoundEntry *sound = edit->target.sound;
		if (edit->kind == ENV_SOUND_FILE)
		{
			strcpy(sound->dse_Sound, edit->file);
			if (*edit->file)
			{
				if (!(sound->dse_Node.lve_Flags & LVEF_USE_PEN))
					sound->dse_Volume = 64;
				sound->dse_Node.lve_Flags |= LVEF_USE_PEN;
			}
			else
				sound->dse_Node.lve_Flags &= ~LVEF_USE_PEN;
		}
		else
			sound->dse_Volume = edit->number;
		sound->dse_Node.lve_Flags |= LVEF_TEMP;
	}
}

static ULONG get_number(const CFG_ENVR *config, const struct EnvField *field)
{
	const char *source = (const char *)config + field->offset;
	ULONG value = 0;

	/* AxRT's Linux target is little-endian. The IFF structure is packed. */
	memcpy(&value, source, field->size);
	return value;
}

static unsigned int picture_index(const struct EnvField *field)
{
	return (field->offset - offsetof(CFG_ENVR, env_BackgroundFlags)) / sizeof(UWORD);
}

// A font field of a kind of font: its name and size
static BOOL read_font(CFG_ENVR *config, int which, char *value)
{
	unsigned int size;

	if (!config_native_font_read(value, config->font_name[which], sizeof(config->font_name[which]), &size))
		return FALSE;
	config->font_size[which] = (UBYTE)size;
	return TRUE;
}

// The numbers the environment stores as their value + 1, zero for the default
/* An encoding whose choices are groups of bits of its field */
struct ChoiceBits
{
	int encoding;
	ULONG mask, bits[3];
};

static const struct ChoiceBits *value_choice_bits(int encoding)
{
	static const struct ChoiceBits choices[] = {
		{VALUE_PICTURE_LAYOUT, ENVBF_CENTER_PIC | ENVBF_STRETCH_PIC, {0, ENVBF_CENTER_PIC, ENVBF_STRETCH_PIC}},
		{VALUE_LINUX_LOOK,
		 ENVF_LINUX_FRAMES | ENVF_LINUX_GTK,
		 {0, ENVF_LINUX_FRAMES, ENVF_LINUX_FRAMES | ENVF_LINUX_GTK}},
	};

	for (unsigned int i = 0; i < sizeof(choices) / sizeof(choices[0]); ++i)
		if (choices[i].encoding == encoding)
			return &choices[i];
	return NULL;
}

/* The choice (up to max) the bits of the field stand for, the first without one */
static ULONG value_choice_number(const struct ChoiceBits *choice, ULONG stored, int max)
{
	for (int number = 1; number <= max; ++number)
		if ((stored & choice->mask) == choice->bits[number])
			return number;
	return 0;
}

static BOOL value_plus_one(int encoding)
{
	return encoding == VALUE_ROW_SPACING || encoding == VALUE_ICON_SPACING || encoding == VALUE_HIDDEN_OPACITY ||
		   encoding == VALUE_HIDDEN_SORT;
}

// The value of such a stored number
static ULONG value_of_stored(int encoding, ULONG stored)
{
	switch (encoding)
	{
	case VALUE_ROW_SPACING:
		return lister_spacing_pixels(stored);
	case VALUE_ICON_SPACING:
		return lister_icon_spacing_pixels(stored);
	case VALUE_HIDDEN_OPACITY:
		return lister_hidden_opacity(stored);
	}
	return lister_hidden_sort(stored);
}

static BOOL read_field(CFG_ENVR *config, const struct EnvField *field, char *value)
{
	char *dest = (char *)config + field->offset;
	char *end;
	long number;
	ULONG encoded;
	const struct ChoiceBits *choice;

	if (field->encoding == VALUE_POPKEY)
	{
		config_env_parse_popkey(config, value);
		return TRUE;
	}
	// A button (Set... of Default Format) answers only its number: the
	// format it edits is not that number
	if (field->kind == DIALOG_FIELD_BUTTON)
		return TRUE;
	if (field->kind == DIALOG_FIELD_FONT)
		return read_font(config, field->bit, value);
	if (dialog_field_is_text(field->kind))
	{
		if (strlen(value) >= field->size)
			return FALSE;
		strcpy(dest, value);
		return TRUE;
	}

	number = strtol(value, &end, 10);
	if (!*value || *end || number < field->min || number > field->max)
		return FALSE;
	if (field->encoding == VALUE_PALETTE_RGB || field->encoding == VALUE_COLOUR_RGB)
	{
		ULONG rgb[3];
		for (int channel = 0; channel < 3; ++channel)
			rgb[channel] = ((ULONG)(number >> (16 - 8 * channel)) & 255) << 24;
		memcpy(field->encoding == VALUE_PALETTE_RGB ? (void *)CFG_USER_PEN_RGB(config, field->offset) : dest,
			   rgb,
			   sizeof(rgb));
		return TRUE;
	}
	encoded = number;
	if (field->kind == DIALOG_FIELD_CHECK)
	{
		encoded = get_number(config, field) & ~field->bit;
		if ((number != 0) != (field->encoding == VALUE_INVERTED))
			encoded |= field->bit;
	}
	else if (value_plus_one(field->encoding))
		++encoded;
	else if ((field->encoding == VALUE_COLOUR_PEN || field->encoding == VALUE_ICON_PEN) && number >= 4)
		encoded = number < 8 ? number + 248 : number - 4;
	else if (field->encoding == VALUE_EDIT_BUTTONS)
		encoded = (get_number(config, field) & ~field->bit) | (number * LISTEROPTF_EDIT_LEFT);
	else if ((choice = value_choice_bits(field->encoding)))
		encoded = (get_number(config, field) & ~choice->mask) | choice->bits[number];
	else if (field->encoding == VALUE_PICTURE_BORDER)
	{
		encoded = get_number(config, field) & ~ENVBF_USE_COLOUR;
		if (number)
		{
			encoded |= ENVBF_USE_COLOUR;
			config->env_BackgroundBorderColour[picture_index(field)] = number == 1 ? 0 : ENVBF_COL_MASK;
		}
	}
	else if (field->encoding == VALUE_PICTURE_REMAP)
		encoded = (get_number(config, field) & ~PICTURE_REMAP_BITS) | (ENVBF_PRECISION_NONE << number);
	memcpy(dest, &encoded, field->size);
	return TRUE;
}

/* The colours the lister draws the pens of the Lister Colours page in:
   0-3 and 4-7 are the first and the last four pens of the screen, 8 on the
   user pens through the pen table. Read from the screen, else from the
   palette of the environment, which keeps the top four in reverse order.
   A user pen in use follows its colour field on the Palette page. */
static void env_pens(struct EnvForm *form_data, const CFG_ENVR *config, struct Screen *screen, const UWORD *pen_table)
{
	struct ColorMap *map = screen ? screen->ViewPort.ColorMap : NULL;

	for (int pen = 0; pen <= LAST_PEN; ++pen)
	{
		ULONG rgb[3];
		int screen_pen = pen < 4 ? pen : pen < 8 ? 248 + pen : pen_table ? pen_table[pen - 8] : -1;
		int user = pen - 8;

		if (map && screen_pen >= 0 && screen_pen < map->Count)
			GetRGB32(map, screen_pen, 1, rgb);
		else
			memcpy(rgb, CFG_PEN_RGB(config, pen >= 4 && pen < 8 ? 11 - pen : pen), sizeof(rgb));
		form_data->pens[pen].rgb = ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
		form_data->pens[pen].field = user >= 0 && user < config->palette_count ? form_data->palette_fields[user] : 0;
	}
}

// The names of the nodes of a list, at most DIALOG_PLACE_ROWS_MAX; NULL when
// there are none or no memory
static const char **place_rows(const Att_List *list, int *count)
{
	const Att_Node *node;
	const char **rows;
	int position = 0;

	*count = 0;
	if (!list)
		return NULL;
	for (node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ && *count < DIALOG_PLACE_ROWS_MAX;
		 node = (Att_Node *)node->node.ln_Succ)
		++*count;
	if (!*count || !(rows = AllocVec(*count * sizeof(*rows), MEMF_ANY)))
	{
		*count = 0;
		return NULL;
	}
	for (node = (Att_Node *)list->list.lh_Head; position < *count; node = (Att_Node *)node->node.ln_Succ)
		rows[position++] = node->node.ln_Name;
	return rows;
}

// A row of the place list from the dialog, "NAME:path": a name and a path
// that the device list takes (Program/linux_places.c)
static BOOL place_row_valid(const char *row)
{
	const char *colon = strchr(row, ':');
	return colon && places_name_valid(row, colon - row) && colon[1] && strlen(colon + 1) < PLACES_PATH_LEN;
}

// The names of the DOS list a place takes only with its own path ("HOME:"
// for HOME): devices, volumes and assigns, but not the non-binding assigns
// the device list makes of the places and the media (Program/linux_places.c)
static int place_reserved(struct EnvForm *form_data)
{
	struct DosList *dos;
	int count = 0;

	if (!(dos = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ)))
		return 0;
	while (count < DIALOG_PLACE_RESERVED_MAX && (dos = NextDosEntry(dos, LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS)))
	{
		char *name = form_data->reserved[count];

		if (dos->dol_Type == DLT_NONBINDING || !dos->dol_Name)
			continue;
		// A longer name is no name of a place
		BtoCStr(dos->dol_Name, name, PLACES_NAME_LEN + 1);
		if (*name && strlen(name) < PLACES_NAME_LEN)
		{
			form_data->reserved_names[count] = name;
			++count;
		}
	}
	UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
	return count;
}

// The look GTK takes the colours and spaces of a lister from the theme
// (Program/linux_lister_look.c), so what Environment says about them is
// unavailable with it
static void give_to_theme(struct DialogField *fields, int look)
{
	for (unsigned int i = 0; i < FIELD_COUNT; ++i)
	{
		const struct EnvField *field = env_fields + i;

		if (field->page != MSG_ENVIRONMENT_SUB_LISTER_COLOURS && field->encoding != VALUE_ROW_SPACING &&
			field->encoding != VALUE_ICON_SPACING)
			continue;
		fields[i].unless_field = look;
		fields[i].unless_choice = LINUX_LOOK_GTK;
	}
}

static DialogHost *open_form(const char *program,
							 const CFG_ENVR *config,
							 struct Screen *screen,
							 const UWORD *pen_table,
							 const Att_List *path_list,
							 const Att_List *places,
							 const Att_List *places_system,
							 const struct EnvEdit *edits,
							 unsigned int extra_count)
{
	const char *buttons[] = {GetString(locale, MSG_SAVE), GetString(locale, MSG_USE), GetString(locale, MSG_CANCEL)};
	struct EnvForm *form_data = AllocVec(sizeof(*form_data), MEMF_CLEAR);
	int linux_fonts = 0, backgrounds = 0, desktop_popup = 0, frames = 0, show_hidden = 0, trash_expire = 0;
	int path_count = 0, place_count, default_count;
	const Att_Node *node;
	const char **paths = NULL;
	if (!form_data)
		return NULL;
	const char **place_list = place_rows(places, &place_count);
	const char **defaults = place_rows(places_system, &default_count);
	struct DialogField *fields = form_data->fields;
	// The codes of the status text of the listers and of the clock
	Att_List *codes[2] = {config_env_codes(MSG_STATUSBAR_CODE_FIRST, MSG_STATUSBAR_CODE_LAST),
						  config_env_codes(MSG_CLOCKFORMAT_CODE_FIRST, MSG_CLOCKFORMAT_CODE_LAST)};
	int code_count[2] = {0, 0};
	for (int which = 0; which < 2; ++which)
		for (node = codes[which] ? (Att_Node *)codes[which]->list.lh_Head : NULL;
			 node && node->node.ln_Succ && code_count[which] < ENV_CODES_MAX;
			 node = (Att_Node *)node->node.ln_Succ)
			form_data->codes[which][code_count[which]++] = node->node.ln_Name;
	// The caption of the Test buttons of the sounds, without its key: the
	// page has one for each sound
	stccpy(form_data->test, GetString(locale, MSG_SETTINGS_TEST), sizeof(form_data->test));
	for (char *mark; (mark = strchr(form_data->test, '_'));)
		memmove(mark, mark + 1, strlen(mark));

	for (node = (Att_Node *)path_list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
		++path_count;
	if (path_count)
	{
		if (!(paths = AllocVec(path_count * sizeof(*paths), MEMF_ANY)))
		{
			FreeVec(form_data);
			return NULL;
		}
		int position = 0;
		for (node = (Att_Node *)path_list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
			paths[position++] = node->node.ln_Name;
	}

	for (unsigned int i = 0; i < FIELD_COUNT; ++i)
	{
		const struct EnvField *field = env_fields + i;
		struct DialogField *out = fields + i;
		*out = (struct DialogField){.page = GetString(locale, field->page),
									.label = field->label ? (const char *)GetString(locale, field->label) : "",
									.kind = field->kind,
									.minimum = field->min,
									.maximum = field->max};
		if (field->kind == DIALOG_FIELD_PATH_LIST)
		{
			out->choices = paths;
			out->choice_count = path_count;
			continue;
		}
		if (field->kind == DIALOG_FIELD_PLACE_LIST)
		{
			out->choices = place_list;
			out->choice_count = place_count;
			out->defaults = defaults;
			out->default_count = default_count;
			out->reserved = form_data->reserved_names;
			out->reserved_count = place_reserved(form_data);
			out->number = PLACES_NAME_LEN - 1;
			continue;
		}
		if (field->kind == DIALOG_FIELD_BUTTON)
		{
			out->text = GetString(locale, MSG_ENVIRONMENT_FORMAT_SET);
			continue;
		}
		if (field->label == MSG_ENVIRONMENT_LISTER_STATUS || field->label == MSG_ENVIRONMENT_CLOCK_FORMAT)
		{
			int which = field->label == MSG_ENVIRONMENT_CLOCK_FORMAT;
			out->text_options = DIALOG_TEXT_CODES;
			out->choices = form_data->codes[which];
			out->choice_count = code_count[which];
		}
		if (field->label == MSG_LINUX_DESKTOP_FONTS)
			linux_fonts = i + 1;
		else if (field->label == MSG_LINUX_LOOK)
			frames = i + 1;
		else if (field->label == MSG_ENVIRONMENT_SCREENMODE_FONT)
			out->require_toggle = -linux_fonts;
		else if (field->label == MSG_ENVIRONMENT_OPTIONS_ENABLE_PATTERN)
			backgrounds = i + 1;
		else if (field->page == MSG_ENVIRONMENT_SUB_PICTURES && field->label != MSG_ENVIRONMENT_THEMES_PATH)
			out->require_toggle = backgrounds;
		else if (field->label == MSG_ENVIRONMENT_DESKTOP_ENABLE)
			desktop_popup = i + 1;
		else if (field->label == MSG_ENVIRONMENT_DESKTOP_DEFAULT)
			out->require_toggle = desktop_popup;
		else if (field->label == MSG_LINUX_SHOW_HIDDEN)
			show_hidden = i + 1;
		else if (field->label == MSG_LINUX_HIDDEN_OPACITY)
		{
			out->require_toggle = show_hidden;
			out->text_options = DIALOG_TEXT_BESIDE;
		}
		else if (field->label == MSG_LINUX_HIDDEN_SORT)
			out->require_toggle = show_hidden;
		else if (field->label == MSG_LINUX_TRASH_EXPIRE)
			trash_expire = i + 1;
		else if (field->label == MSG_LINUX_TRASH_DAYS)
		{
			out->require_toggle = trash_expire;
			out->text_options = DIALOG_TEXT_BESIDE;
		}
		else if (field->label == MSG_ENVIRONMENT_HIDE_PADLOCK || field->label == MSG_ENVIRONMENT_VOSTY_ZOOM)
		{
			// Only the frames DOpus draws have the padlock and zoom to the
			// title bar (lister_host_frame() in Program/lister_window.c and
			// Program/lister.c): off with the frames of the desktop
			out->require_toggle = -frames;
			snprintf(form_data->labels[i],
					 sizeof(form_data->labels[i]),
					 "%s %s",
					 out->label,
					 GetString(locale, MSG_LINUX_DOPUS_FRAMES));
			out->label = form_data->labels[i];
		}
		if (field->encoding >= VALUE_COLOUR_PEN && field->encoding <= VALUE_COLOUR_RGB)
		{
			int channel = field->encoding == VALUE_COLOUR_CUSTOM ? field->bit >= (1UL << CUST_PENS) : field->bit;
			const char *component = GetString(locale, channel ? MSG_PALETTE_BACKGROUND : MSG_PALETTE_FOREGROUND);
			if (*component == '_')
				++component;
			const char *suffix =
				field->encoding == VALUE_COLOUR_CUSTOM ? (const char *)GetString(locale, MSG_LINUX_CUSTOM_COLOUR)
				: field->encoding == VALUE_COLOUR_PEN  ? (const char *)GetString(locale, MSG_LINUX_COLOUR_PEN)
													   : "";
			snprintf(form_data->labels[i],
					 sizeof(form_data->labels[i]),
					 "%s %s%s%s",
					 out->label,
					 component,
					 *suffix ? " " : "",
					 suffix);
			out->label = form_data->labels[i];
			if (field->encoding == VALUE_COLOUR_PEN)
				out->require_toggle = -((int)i + 3);
			else if (field->encoding == VALUE_COLOUR_RGB)
			{
				out->require_toggle = i + 2;
				out->pen_field = i;
			}
		}
		if (field->encoding == VALUE_ICON_FONT_LABEL || field->encoding == VALUE_ICON_PEN)
		{
			const char *group =
				GetString(locale, field->bit == FONT_ICONS ? MSG_LINUX_ICON_DESKTOP : MSG_LINUX_ICON_WINDOW);
			snprintf(form_data->labels[i], sizeof(form_data->labels[i]), "%s: %s", group, out->label);
			out->label = form_data->labels[i];
		}
		if (field->encoding == VALUE_POPKEY)
		{
			const CFG_SETS *settings = &config->settings;
			if (settings->general_flags & GENERALF_VALID_POPKEY &&
				(settings->pop_code ||
				 settings->pop_qual != (IEQUALIFIER_LALT | IEQUALIFIER_LSHIFT | IEQUALIFIER_CONTROL)))
				BuildKeyString(settings->pop_code,
							   settings->pop_qual,
							   settings->pop_qual_mask,
							   settings->pop_qual_same,
							   form_data->popkey);
			out->text = form_data->popkey;
		}
		else if (field->kind == DIALOG_FIELD_FONT)
		{
			config_native_font_text(form_data->fonts[field->bit],
									sizeof(form_data->fonts[field->bit]),
									config->font_name[field->bit],
									config->font_size[field->bit]);
			out->text = form_data->fonts[field->bit];
		}
		else if (dialog_field_is_text(field->kind))
		{
			out->text = (const char *)config + field->offset;
			if (field->encoding == VALUE_TERMINAL && !stricmp(out->text, "CON:"))
				out->text = "";
		}
		else if (field->encoding == VALUE_PALETTE_RGB || field->encoding == VALUE_COLOUR_RGB)
		{
			ULONG rgb[3];
			if (field->encoding == VALUE_PALETTE_RGB)
			{
				form_data->palette_fields[field->offset] = i + 1;
				memcpy(rgb, CFG_USER_PEN_RGB(config, field->offset), sizeof(rgb));
				snprintf(form_data->labels[i],
						 sizeof(form_data->labels[i]),
						 "%s %u",
						 out->label,
						 (unsigned int)field->offset + 1);
				out->label = form_data->labels[i];
			}
			else
				memcpy(rgb, (const char *)config + field->offset, sizeof(rgb));
			out->number = ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
		}
		else
		{
			ULONG number = get_number(config, field);
			const struct ChoiceBits *choice;
			if (field->kind == DIALOG_FIELD_CHECK)
				number = ((number & field->bit) != 0) != (field->encoding == VALUE_INVERTED);
			else if (field->encoding == VALUE_EDIT_BUTTONS)
				number = (number & field->bit) / LISTEROPTF_EDIT_LEFT;
			else if (value_plus_one(field->encoding))
				number = value_of_stored(field->encoding, number);
			else if ((field->encoding == VALUE_COLOUR_PEN || field->encoding == VALUE_ICON_PEN) && number >= 4)
				number = number >= 252 ? number - 248 : number <= LAST_PEN - 4 ? number + 4 : 0;
			else if (field->encoding == VALUE_NAME_ROWS && !number)
				number = 3;
			else if (field->encoding == VALUE_TRASH_DAYS && !number)
				number = ENV_TRASH_DAYS;
			else if (field->encoding == VALUE_LISTER_WIDTH && number < 64)
				number = 320;
			else if (field->encoding == VALUE_LISTER_HEIGHT && number < 32)
				number = 200;
			else if ((choice = value_choice_bits(field->encoding)))
				number = value_choice_number(choice, number, field->max);
			else if (field->encoding == VALUE_PICTURE_BORDER)
				number = !(number & ENVBF_USE_COLOUR)								? 0
						 : config->env_BackgroundBorderColour[picture_index(field)] ? 2
																					: 1;
			else if (field->encoding == VALUE_PICTURE_REMAP)
			{
				ULONG precision = number & PICTURE_REMAP_BITS;
				number = precision ? __builtin_ctz(precision) - 1 : 0;
			}
			out->number = field->encoding == VALUE_PRIORITY ? (signed char)number : (int)number;
		}
		if (field->choices)
		{
			char const **names = form_data->choices[i];
			for (int v = field->min; v <= field->max; ++v)
				names[v - field->min] = GetString(locale, field->choices[v - field->min]);
			out->choices = names;
		}
	}
	give_to_theme(fields, frames);
	for (unsigned int i = 0; i < extra_count; ++i)
		add_extra_field(form_data, EXTRA_FIELDS_START + i, &edits[i]);
	env_pens(form_data, config, screen, pen_table);
	// The list of pages: groups of pages with the names of the pages on tabs
	const char *lister[] = {GetString(locale, MSG_ENVIRONMENT_SUB_LISTER_DISPLAY),
							GetString(locale, MSG_ENVIRONMENT_SUB_LISTER_OPTIONS),
							GetString(locale, MSG_ENVIRONMENT_SUB_LISTER_DEFAULT),
							GetString(locale, MSG_ENVIRONMENT_SUB_LISTER_COLOURS),
							GetString(locale, MSG_SETTINGS_SUB_DIRECTORIES),
							NULL};
	const char *appearance[] = {
		GetString(locale, MSG_LINUX_FONTS_FRAMES), GetString(locale, MSG_ENVIRONMENT_SUB_PALETTE), NULL};
	const char *icons[] = {GetString(locale, MSG_ENVIRONMENT_SUB_ICONS),
						   GetString(locale, MSG_ENVIRONMENT_SUB_ICON_LAYOUT),
						   GetString(locale, MSG_ENVIRONMENT_SUB_ICON_COLOURS),
						   NULL};
	const char *desktop[] = {
		GetString(locale, MSG_ENVIRONMENT_SUB_DESKTOP), GetString(locale, MSG_ENVIRONMENT_SUB_PICTURES), NULL};
	const char *devices[] = {
		GetString(locale, MSG_LINUX_DEVICE_LIST), GetString(locale, MSG_ENVIRONMENT_HIDDEN_DRIVES), NULL};
	const char *files[] = {GetString(locale, MSG_SETTINGS_SUB_COPY), GetString(locale, MSG_SETTINGS_SUB_DELETE), NULL};
	const char *programs[] = {
		GetString(locale, MSG_ENVIRONMENT_SUB_LAUNCHING), GetString(locale, MSG_SETTINGS_SUB_PATHLIST), NULL};
	const char *session[] = {GetString(locale, MSG_LINUX_STARTUP),
							 GetString(locale, MSG_SETTINGS_SUB_HIDE),
							 GetString(locale, MSG_SETTINGS_SUB_SOUNDLIST),
							 GetString(locale, MSG_SETTINGS_SUB_PRI),
							 NULL};
	const struct DialogPageGroup groups[] = {{GetString(locale, MSG_LINUX_GROUP_LISTER), lister},
											 {GetString(locale, MSG_LINUX_GROUP_APPEARANCE), appearance},
											 {GetString(locale, MSG_LINUX_GROUP_ICONS), icons},
											 {GetString(locale, MSG_ENVIRONMENT_SUB_DESKTOP), desktop},
											 {GetString(locale, MSG_LINUX_GROUP_DEVICES), devices},
											 {GetString(locale, MSG_LINUX_GROUP_FILES), files},
											 {GetString(locale, MSG_LINUX_GROUP_PROGRAMS), programs},
											 {GetString(locale, MSG_LINUX_GROUP_SESSION), session},
											 {NULL, NULL}};
	const struct DialogForm form = {
		.title = GetString(locale, MSG_ENVIRONMENT_TITLE),
		.buttons = buttons,
		.fields = fields,
		.button_count = 3,
		.field_count = EXTRA_FIELDS_START + extra_count,
		.default_button = -1,
		.cancel_button = ENV_CANCEL,
		.changes_only = TRUE,
		.pens = form_data->pens,
		.pen_count = LAST_PEN + 1,
		.groups = groups,
		.preferences_window = TRUE,
		// The fonts the font fields make
		.font_directory = config_native_font_directory(
			form_data->font_directory, sizeof(form_data->font_directory), form_data->work, sizeof(form_data->work)),
	};
	DialogHost *dialog = dialoghost_form(program, &form);
	Att_RemList(codes[0], 0);
	Att_RemList(codes[1], 0);
	FreeVec(paths);
	FreeVec(place_list);
	FreeVec(defaults);
	FreeVec(form_data);
	return dialog;
}

// Set... of Default Format: the editor of listerformat.module, over the form,
// changes the list format the form saves or uses. Without the IPC of this
// process, whose messages its loop takes, the editor ends on IPCSIG_QUIT
static void edit_default_format(config_env_data *data, ListFormat *format)
{
	struct Library *ModuleBase = OpenLibrary("DOpus5:Modules/listerformat.module", LIB_VERSION);

	if (ModuleBase)
	{
		Module_Entry((struct List *)format, NULL, NULL, data->main_ipc, 0, 0);
		CloseLibrary(ModuleBase);
	}
}

// Test of a sound: values are its file and its volume in the form, each
// with a new line after it; play.module plays them without a window
static void test_sound(config_env_data *data, char *values)
{
	enum { PLAY_QUIET = 1 }; /* PLAYF_QUIET of Modules/play/play.h */
	char *end = strchr(values, '\n');
	struct Library *ModuleBase;

	if (!end || end == values)
		return;
	*end = 0;
	long volume = strtol(end + 1, NULL, 10);
	if (volume < 0 || volume > 64)
		volume = 64;
	if ((ModuleBase = OpenLibrary("DOpus5:Modules/play.module", LIB_VERSION)))
	{
		struct Node node = {.ln_Name = values};
		struct List list;

		NewList(&list);
		AddTail(&list, &node);
		Module_Entry(&list, NULL, NULL, data->main_ipc, 0, PLAY_QUIET | (volume << 8));
		CloseLibrary(ModuleBase);
	}
}

static void normalize_font_name(char *name, const char *old, size_t capacity)
{
	if (strcmp(name, old) && *name && strlen(name) < capacity - 5 && !strstri(name, ".font"))
		strcat(name, ".font");
}

BOOL config_env_native(config_env_data *data,
					   struct Screen *screen,
					   const UWORD *pen_table,
					   unsigned long *result,
					   IPCMessage **quit_msg)
{
	char program[DOPUS_PATH_SIZE];
	char *field_value;
	CFG_ENVR *pending;
	struct EnvEdit *edits;
	DialogHost *dialog;
	IPCMessage *message;
	unsigned int next_field = 0;
	long items_to_receive = 0;	// rows of the list the dialog answers now
	Att_List *paths = NULL, *places = NULL, *receiving = NULL;
	int idle = 0;
	BOOL handled = FALSE, shown = FALSE, done = FALSE;

	if (!data->path_list || env_fields[PATH_FIELD].kind != DIALOG_FIELD_PATH_LIST ||
		env_fields[PLACE_FIELD].kind != DIALOG_FIELD_PLACE_LIST || !linux_dialog_program(program, sizeof(program)))
		return FALSE;

	pending = AllocVec(sizeof(*pending), MEMF_ANY);
	field_value = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY);
	edits = AllocVec(EXTRA_FIELDS_MAX * sizeof(*edits), MEMF_ANY);
	if (!pending || !field_value || !edits)
	{
		FreeVec(pending);
		FreeVec(field_value);
		FreeVec(edits);
		return FALSE;
	}
	unsigned int extra_count = prepare_extras(data, edits);
	*pending = *data->config;
	dialog = open_form(program,
					   pending,
					   screen,
					   pen_table,
					   data->path_list,
					   data->places,
					   data->places_system,
					   edits,
					   extra_count);
	if (!dialog)
		done = TRUE;

	while (!done)
	{
		while ((message = (IPCMessage *)GetMsg(data->ipc->command_port)))
		{
			if (message->command == IPC_QUIT)
			{
				*quit_msg = message;
				*result = CONFIG_NO_CHANGE;
				handled = TRUE;
				done = TRUE;
				break;
			}
			if (message->command == IPC_HIDE)
			{
				dialoghost_stop(dialog);
				dialog = NULL;
				screen = NULL;
				next_field = 0;
				items_to_receive = 0;
				receiving = NULL;
				Att_RemList(paths, 0);
				Att_RemList(places, 0);
				paths = places = NULL;
				*pending = *data->config;
				for (unsigned int i = 0; i < extra_count; ++i)
					edits[i].changed = FALSE;
			}
			else if (message->command == IPC_SHOW && !dialog)
			{
				screen = (struct Screen *)message->data;
				dialog = open_form(program,
								   pending,
								   screen,
								   pen_table,
								   data->path_list,
								   data->places,
								   data->places_system,
								   edits,
								   extra_count);
				idle = 0;
				shown = FALSE;
				done = !dialog;
			}
			else if (message->command == IPC_ACTIVATE)
				dialoghost_activate(dialog);
			IPC_Reply(message);
		}

		if (done)
			break;
		if (!dialog)
		{
			Wait(1UL << data->ipc->command_port->mp_SigBit);
			continue;
		}

		int value;
		int event = dialoghost_read(dialog, 50, &value, field_value, DOPUS_PATH_SIZE);
		switch (event)
		{
		case DIALOGHOST_SHOWN:
			shown = TRUE;
			break;
		case DIALOGHOST_FIELD:
			if (value < 0 || (unsigned int)value < next_field || value == PATH_FIELD || value == PLACE_FIELD ||
				items_to_receive || (unsigned int)value >= EXTRA_FIELDS_START + extra_count)
				done = TRUE;
			else if ((unsigned int)value >= EXTRA_FIELDS_START)
				done = !read_extra(&edits[value - EXTRA_FIELDS_START], field_value);
			else
				done = !read_field(pending, env_fields + value, field_value);
			if (!done)
				next_field = (unsigned int)value + 1;
			break;
		case DIALOGHOST_ITEMS: {
			char *end;
			Att_List **list = value == PATH_FIELD ? &paths : value == PLACE_FIELD ? &places : NULL;
			items_to_receive = strtol(field_value, &end, 10);
			if (!list || (unsigned int)value < next_field || *list || !*field_value || *end || items_to_receive < 0 ||
				items_to_receive > (list == &paths ? 32767 : DIALOG_PLACE_ROWS_MAX) || !(*list = Att_NewList(0)))
				done = TRUE;
			else
			{
				receiving = *list;
				next_field = (unsigned int)value + 1;
			}
			break;
		}
		case DIALOGHOST_ITEM:
			if (!receiving || !items_to_receive || value != (receiving == paths ? PATH_FIELD : PLACE_FIELD) ||
				(receiving == places && !place_row_valid(field_value)) || !Att_NewNode(receiving, field_value, 0, 0))
				done = TRUE;
			else
				--items_to_receive;
			break;
		case DIALOGHOST_BUTTON:
			done = TRUE;
			if (value == ENV_CANCEL)
			{
				*result = CONFIG_NO_CHANGE;
				handled = TRUE;
			}
			else if (!items_to_receive && (value == ENV_SAVE || value == ENV_USE))
			{
				const int fonts_to_normalize[] = {FONT_DIRS, FONT_ICONS, FONT_WINDOW_ICONS};
				for (unsigned int i = 0; i < sizeof(fonts_to_normalize) / sizeof(fonts_to_normalize[0]); ++i)
				{
					int font = fonts_to_normalize[i];
					normalize_font_name(
						pending->font_name[font], data->config->font_name[font], sizeof(pending->font_name[font]));
				}
				*data->config = *pending;
				apply_extras(edits, extra_count);
				if (paths)
				{
					Att_RemList(data->path_list, 0);
					data->path_list = paths;
					data->path_list->list.l_pad = 1;
					paths = NULL;
				}
				// Rows of the place list come only when they changed:
				// L_Config_Environment() makes them the list of the user
				if (places)
				{
					Att_RemList(data->places, 0);
					data->places = places;
					data->places->list.l_pad = 1;
					places = NULL;
				}
				handled = TRUE;
				*result = value == ENV_SAVE ? CONFIG_OK | CONFIG_SAVE : CONFIG_OK;
			}
			break;
		case DIALOGHOST_ACTION:
			// A button in a page: the form stays up
			if (value >= 0 && (unsigned int)value < FIELD_COUNT && env_fields[value].kind == DIALOG_FIELD_BUTTON)
				edit_default_format(data, &pending->list_format);
			else if ((unsigned int)value >= EXTRA_FIELDS_START &&
					 (unsigned int)value < EXTRA_FIELDS_START + extra_count &&
					 edits[value - EXTRA_FIELDS_START].kind == ENV_SOUND_TEST)
				test_sound(data, field_value);
			break;
		case DIALOGHOST_CODE:
			*result = CONFIG_NO_CHANGE;
			handled = TRUE;
			done = TRUE;
			break;
		case DIALOGHOST_GONE:
			done = TRUE;
			break;
		case DIALOGHOST_NONE:
			if (!shown && ++idle == 100)
				done = TRUE;
			break;
		}
	}

	dialoghost_stop(dialog);
	Att_RemList(paths, 0);
	Att_RemList(places, 0);
	FreeVec(field_value);
	FreeVec(pending);
	FreeVec(edits);
	return handled;
}
