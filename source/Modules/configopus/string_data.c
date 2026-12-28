#define CATCOMP_BLOCK
#ifdef DOPUS_AXRT
	#define CATCOMP_NUMBERS
#endif
#include "string_data.h"

#include <dopus/common.h>
#include <proto/dopus5.h>
#include <proto/module.h>
#include "config_linux.h"

#ifdef DOPUS_AXRT
	#include <proto/exec.h>
	#include <string.h>

// On Linux: texts in place of the built-in ones with the same numbers, and
// the texts the catalog does not have. A catalog of another language keeps
// its own texts for the replaced numbers
static const struct
{
	LONG id;
	const char *text;
} linux_texts[] = {
	{MSG_ENVIRONMENT_SUB_LAUNCHING, "Terminal"},
	{MSG_ENVIRONMENT_OUTPUT_WINDOW, "Terminal for Linux commands..."},
	{MSG_ENVIRONMENT_OUTPUT_DEVICE, "_Command"},
	{MSG_ENVIRONMENT_CLL, "Max. line _length"},
	{MSG_LINUX_TERMINAL_HINT, "Empty: desktop terminal"},
	{MSG_LINUX_TERMINAL_KEEP, "_Keep open after a command"},
	{MSG_LINUX_DESKTOP_FONTS, "Fonts of the _Linux Desktop"},
	{MSG_LINUX_DESKTOP_FRAMES, "F_rames of the Linux Desktop"},
	{MSG_LINUX_NAME_ROWS, "_Name rows"},
	{MSG_LINUX_SIZE_UNITS, "Sizes in _units"},
	{MSG_LINUX_FOLDER_ICONS, "Fold_er, file and drive icons"},
	{MSG_LINUX_ICON_SPACING, "Icon to name spacin_g (px)"},
	{MSG_LINUX_DOPUS_FRAMES, "(DOpus frames only)"},
	{MSG_LINUX_SHOW_HIDDEN, "Sho_w hidden files and directories"},
	{MSG_LINUX_HIDDEN_OPACITY, "Op_acity (%)"},
	{MSG_LINUX_HIDDEN_SORT, "P_lace of hidden entries"},
	{MSG_LINUX_HIDDEN_SORT_MIXED, "Mixed with the others"},
	{MSG_LINUX_HIDDEN_SORT_FIRST, "Above the others"},
	{MSG_LINUX_HIDDEN_SORT_LAST, "Below the others"},
	{MSG_LINUX_DESKTOP_VIEW, "_Open folders and disks as"},
	{MSG_LINUX_DESKTOP_VIEW_NAME, "Name"},
	{MSG_LINUX_DESKTOP_VIEW_ICON, "Icon"},
	{MSG_LINUX_DESKTOP_VIEW_ACTION, "Icon Action"},
	{MSG_LINUX_LOOK, "Loo_k of listers"},
	{MSG_LINUX_LOOK_AMIGA, "Amiga (Intuition)"},
	{MSG_LINUX_LOOK_MIXED, "Mixed (frames of the Linux Desktop)"},
	{MSG_LINUX_LOOK_GTK, "GTK (widgets of the Linux Desktop)"},
	{MSG_LINUX_PREVIEW, "Pre_view selected files"},
	{MSG_LINUX_FONTS_FRAMES, "Fonts and Frames"},
	{MSG_LINUX_GROUP_LISTER, "Lister"},
	{MSG_LINUX_GROUP_APPEARANCE, "Appearance"},
	{MSG_LINUX_GROUP_ICONS, "Icons"},
	{MSG_LINUX_GROUP_DEVICES, "Devices and Places"},
	{MSG_LINUX_GROUP_FILES, "Files"},
	{MSG_LINUX_GROUP_PROGRAMS, "Programs"},
	{MSG_LINUX_GROUP_SESSION, "Session"},
	{MSG_LINUX_MAIN_BUSY, "Main priority when busy"},
	{MSG_LINUX_DESKTOP_LAYOUT, "Desktop picture layout"},
	{MSG_LINUX_DESKTOP_BORDER, "Desktop picture border"},
	{MSG_LINUX_DESKTOP_REMAP, "Desktop colour precision"},
	{MSG_LINUX_LISTER_LAYOUT, "Lister picture layout"},
	{MSG_LINUX_LISTER_BORDER, "Lister picture border"},
	{MSG_LINUX_LISTER_REMAP, "Lister colour precision"},
	{MSG_LINUX_REQUESTER_LAYOUT, "Requester picture layout"},
	{MSG_LINUX_REQUESTER_BORDER, "Requester picture border"},
	{MSG_LINUX_REQUESTER_REMAP, "Requester colour precision"},
	{MSG_LINUX_USER_COLOUR, "User colour"},
	{MSG_LINUX_CUSTOM_COLOUR, "custom"},
	{MSG_LINUX_COLOUR_PEN, "pen"},
	{MSG_LINUX_ICON_DESKTOP, "Desktop icons"},
	{MSG_LINUX_ICON_WINDOW, "Window icons"},
	{MSG_LINUX_FONT_NAME, "Font"},
	{MSG_LINUX_DRIVE_HIDE, "Hide"},
	{MSG_LINUX_SOUND_VOLUME, "Volume"},
	{MSG_LINUX_STARTUP, "Startup"},
	{MSG_LINUX_AUTOSTART, "Start at _login"},
	{MSG_LINUX_UPDATE_CHECK, "Check GitHub for _new versions"},
	{MSG_LINUX_DELETE_TRASH, "Move deleted files to the _Trash"},
	{MSG_LINUX_TRASH_EXPIRE, "_Remove files from the Trash after"},
	{MSG_LINUX_TRASH_DAYS, "Da_ys"},
	{MSG_LINUX_DESKTOP_DIRECTORY, "Desktop _Directory:"},
	{MSG_LINUX_AUTOSTART_FAILED, "Start at login could not be changed:\n%s"},
	{MSG_LINUX_FOLDERS, "Open _directories of other programs"},
	{MSG_LINUX_FOLDERS_FAILED, "Opening directories of other programs could not be changed:\n%s"},
	{MSG_LINUX_DEVICE_LIST, "Device List"},
	{MSG_LINUX_PLACES,
	 "The device _list shows these assigns after the disks, in this order. Until you change it, the list follows "
	 "the home and XDG directories of the system; Defaults brings them back."},
	{MSG_LINUX_SHOW_MEDIA, "Show mounted _media after them"},
	{MSG_LINUX_ICON_LABEL_ROWS, "Maximum icon _label lines"},
	{MSG_ENVIRONMENT_SCREENMODE_WB_USE, "Linux desktop"},
	{MSG_ENVIRONMENT_OPTIONS_ENABLE_SHORTCUTS, "'Create Shortcut' in desktop _icon menus"},
	{MSG_ENVIRONMENT_OPTIONS_ICONPOS, "Store icon positions in .info files"},
	{MSG_ENVIRONMENT_OPTIONS_REMOVE_OPUS, "Remove DOpus positions from .info files"},
	{MSG_SETTINGS_TRAP_MORE, "Open files of the More tool in DOpus"},
	{MSG_ENVIRONMENT_HIDDEN_DRIVES, "Hidden disks and media"},
};
	#define LINUX_TEXTS (sizeof(linux_texts) / sizeof(linux_texts[0]))

static UBYTE *linux_block;

// An entry of a text block: number, length of the text with its 0 and an
// even pad, the text
static ULONG put_entry(UBYTE *out, LONG id, const char *text)
{
	ULONG len = strlen(text) + 1;

	len += len & 1;
	if (out)
	{
		out[0] = id >> 24;
		out[1] = id >> 16;
		out[2] = id >> 8;
		out[3] = id;
		out[4] = len >> 8;
		out[5] = len;
		memset(out + 6, 0, len);
		strcpy((char *)out + 6, text);
	}
	return len + 6;
}

// The built-in text block with the texts of linux_texts
static UBYTE *linux_strings(void)
{
	ULONG size = sizeof(CatCompBlock), pos, o = 0, len, a;
	BOOL seen[LINUX_TEXTS] = {0};
	UBYTE *out;
	LONG id;

	for (a = 0; a < LINUX_TEXTS; a++)
		size += put_entry(0, linux_texts[a].id, linux_texts[a].text);
	if (!(out = AllocVec(size, MEMF_CLEAR)))
		return 0;

	// The block is a string: its last 0 is no entry
	for (pos = 0; pos + 6 < sizeof(CatCompBlock); pos += 6 + len)
	{
		id = (LONG)((ULONG)CatCompBlock[pos] << 24 | (ULONG)CatCompBlock[pos + 1] << 16 |
					(ULONG)CatCompBlock[pos + 2] << 8 | CatCompBlock[pos + 3]);
		len = (ULONG)CatCompBlock[pos + 4] << 8 | CatCompBlock[pos + 5];
		for (a = 0; a < LINUX_TEXTS && linux_texts[a].id != id; a++)
			;
		if (a < LINUX_TEXTS)
		{
			seen[a] = TRUE;
			o += put_entry(out + o, id, linux_texts[a].text);
		}
		else
		{
			CopyMem((APTR)(CatCompBlock + pos), out + o, 6 + len);
			o += 6 + len;
		}
	}
	for (a = 0; a < LINUX_TEXTS; a++)
		if (!seen[a])
			o += put_entry(out + o, linux_texts[a].id, linux_texts[a].text);
	return out;
}
#endif

void init_locale_data(struct DOpusLocale *locale)
{
#ifdef DOPUS_AXRT
	if (!linux_block)
		linux_block = linux_strings();
	if (linux_block)
	{
		locale->li_BuiltIn = (char *)linux_block;
		return;
	}
#endif
	locale->li_BuiltIn = (char *)CatCompBlock;
}

void free_locale_data(struct DOpusLocale *locale)
{
	locale->li_BuiltIn = (char *)CatCompBlock;
#ifdef DOPUS_AXRT
	FreeVec(linux_block);
	linux_block = 0;
#endif
}
