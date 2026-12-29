/*

Directory Opus 5
AxRT (Linux) port: the colours of the GTK theme in a lister DOpus draws

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include "dopus.h"
#include <graphics/rpattr.h>
#include "linux_skin.h"
#include "../Library/linux_scrollbar_theme.h"

#define RGB_PART(rgb, shift) (((rgb) >> (shift)) & 0xff)

// The colours of a source and a destination, the same in every theme
#define SOURCE_RGB 0xff58b368
#define DEST_RGB 0xffd9605a

#define BUTTON_WIDTH 46
#define BUTTON_GAP 6
#define ARROW_HALF 5
#define MENU_ICON 16  // GTK_ICON_SIZE_MENU

typedef struct
{
	ULONG rgb[LOOK_COLOURS];
	short pen[LOOK_COLOURS];
	UWORD pens[NUMDRIPENS];
	struct DrawInfo info;
	char config[600];  // where they come from; "": no colours
} Look;

// The main process fills the other one for a new theme; the listers may still
// draw in the last one then
static Look looks[2];
static Look *newest;

static ULONG mix(ULONG over, ULONG under, ULONG percent)
{
	ULONG rgb = 0xff;
	short shift;

	for (shift = 16; shift >= 0; shift -= 8)
		rgb = (rgb << 8) | ((RGB_PART(over, shift) * percent + RGB_PART(under, shift) * (100 - percent) + 50) / 100);
	return rgb;
}

/************************************ Colours ************************************/

static BOOL parse_colours(Look *look, const char *text)
{
	short colour;

	for (colour = 0; colour < LOOK_THEME_COLOURS; colour++)
	{
		char *end;
		ULONG rgb = strtoul(text, &end, 16);

		if (end == text)
			return FALSE;
		look->rgb[colour] = 0xff000000 | rgb;
		text = end;
	}
	return TRUE;
}

static BOOL read_colours(Look *look, const char *config)
{
	char line[256];
	BOOL found = FALSE;
	BPTR file = Open(config, MODE_OLDFILE);

	if (!file)
		return FALSE;
	while (!found && FGets(file, line, sizeof(line)))
	{
		const char *value = strchr(line, '=');

		if (value && !strncmp(line, LISTER_THEME_COLOURS_KEY, sizeof(LISTER_THEME_COLOURS_KEY) - 1))
			found = parse_colours(look, value + 1);
	}
	Close(file);
	return found;
}

static void free_pens(const Look *look)
{
	short num;

	for (num = 0; num < LOOK_COLOURS && look->pen[num] >= 0; num++)
		ReleasePen(GUI->screen_pointer->ViewPort.ColorMap, look->pen[num]);
}

// The images of the toolbars soon use up the pens of the screen, so the look
// keeps its own, which a new theme gives other colours
static BOOL take_pens(Look *look)
{
	short num;

	for (num = 0; num < LOOK_COLOURS; num++)
		if ((look->pen[num] = ObtainPen(GUI->screen_pointer->ViewPort.ColorMap, -1, 0, 0, 0, PENF_EXCLUSIVE)) < 0)
		{
			free_pens(look);
			return FALSE;
		}
	return TRUE;
}

static void set_colours(Look *look)
{
	short num;

	look->rgb[LOOK_LABEL] = mix(look->rgb[LOOK_TEXT], look->rgb[LOOK_BASE], 70);
	look->rgb[LOOK_STRIPE] = mix(look->rgb[LOOK_TEXT], look->rgb[LOOK_BASE], 5);
	look->rgb[LOOK_SOURCE] = SOURCE_RGB;
	look->rgb[LOOK_DEST] = DEST_RGB;
	look->rgb[LOOK_BADGE_TEXT] = 0xffffffff;
	for (num = 0; num < LOOK_COLOURS; num++)
		SetRGB32(&GUI->screen_pointer->ViewPort,
				 look->pen[num],
				 RGB_PART(look->rgb[num], 16) * 0x01010101,
				 RGB_PART(look->rgb[num], 8) * 0x01010101,
				 RGB_PART(look->rgb[num], 0) * 0x01010101);
}

static void set_draw_info(Look *look)
{
	CopyMem(GUI->draw_info->dri_Pens, look->pens, sizeof(look->pens));
	look->pens[TEXTPEN] = look->pens[HIGHLIGHTTEXTPEN] = look->pen[LOOK_WINDOW_TEXT];
	look->pens[BACKGROUNDPEN] = look->pens[SHINEPEN] = look->pen[LOOK_HEADER];
	look->pens[SHADOWPEN] = look->pen[LOOK_BORDER];
	look->pens[FILLPEN] = look->pen[LOOK_SELECTED];
	look->pens[FILLTEXTPEN] = look->pen[LOOK_SELECTED_TEXT];
	look->info = *GUI->draw_info;
	look->info.dri_Pens = look->pens;
}

void lister_look_open(void)
{
	const Look *old = newest;
	Look *look = old == looks ? looks + 1 : looks;

	if (!(environment->env->env_flags & ENVF_LINUX_GTK))
	{
		lister_look_close();
		return;
	}
	if (!GUI->draw_info || !linux_skin_colours(look->config, sizeof(look->config)) ||
		(old && !strcmp(old->config, look->config)) || !read_colours(look, look->config))
		return;
	if (old)
		CopyMem((APTR)old->pen, look->pen, sizeof(look->pen));
	else if (!take_pens(look))
		return;
	set_colours(look);
	set_draw_info(look);
	DOPUS_ATOMIC_STORE(newest, look);
}

void lister_look_close(void)
{
	const Look *old = newest;

	DOPUS_ATOMIC_STORE(newest, NULL);
	if (old)
		free_pens(old);
}

// The colours when the listers have the look GTK, else NULL
static Look *drawn_look(void)
{
	return (environment->env->env_flags & ENVF_LINUX_GTK) ? DOPUS_ATOMIC_LOAD(newest) : NULL;
}

BOOL lister_look_drawn(void)
{
	return drawn_look() != NULL;
}

BOOL lister_look_replaces_view(void)
{
	const char *choice = getenv("DOPUS_GTK_LISTER");

	return choice && !strcmp(choice, "opus") && lister_look_drawn();
}

struct DrawInfo *lister_look_info(void)
{
	Look *look = drawn_look();

	return look ? &look->info : GUI->draw_info;
}

short lister_look_frame_pen(void)
{
	const Look *look = drawn_look();

	return look ? look->pen[LOOK_WINDOW] : GUI->draw_info->dri_Pens[FILLPEN];
}

ULONG lister_look_rgb(LookColour colour, ULONG standard)
{
	const Look *look = drawn_look();

	return look ? look->rgb[colour] : standard;
}

short lister_look_list_pen(short col, short num)
{
	static const UBYTE colours[CUST_PENS][2] = {
		[ENVCOL_FILES_UNSEL] = {LOOK_TEXT, LOOK_BASE},
		[ENVCOL_DIRS_UNSEL] = {LOOK_TEXT, LOOK_BASE},
		[ENVCOL_FILES_SEL] = {LOOK_SELECTED_TEXT, LOOK_SELECTED},
		[ENVCOL_DIRS_SEL] = {LOOK_SELECTED_TEXT, LOOK_SELECTED},
		[ENVCOL_SOURCE] = {LOOK_BADGE_TEXT, LOOK_SOURCE},
		[ENVCOL_DEST] = {LOOK_BADGE_TEXT, LOOK_DEST},
		[ENVCOL_DEVICES] = {LOOK_TEXT, LOOK_BASE},
		[ENVCOL_VOLUMES] = {LOOK_TEXT, LOOK_BASE},
		[ENVCOL_GAUGE] = {LOOK_SELECTED, LOOK_DEST},
		[ENVCOL_TOOLTIP] = {LOOK_TIP_TEXT, LOOK_TIP},
		[ENVCOL_STRIPE] = {LOOK_STRIPE, LOOK_STRIPE},
	};
	const Look *look = drawn_look();

	return look ? look->pen[colours[col][num]] : -1;
}

Tag lister_look_tag(Tag tag)
{
	return lister_look_drawn() ? tag : TAG_IGNORE;
}

ULONG lister_look_path_pens(void)
{
	const Look *look = drawn_look();

	return look ? (UWORD)look->pen[LOOK_TEXT] | ((ULONG)(UWORD)look->pen[LOOK_BASE] << 16) : 0;
}

BOOL lister_look_label(BackdropInfo *info, BOOL selected, UBYTE *fpen, UBYTE *bpen)
{
	const Look *look = info->lister ? drawn_look() : NULL;

	if (!look)
		return FALSE;
	*fpen = look->pen[selected ? LOOK_SELECTED : LOOK_TEXT];
	*bpen = look->pen[selected ? LOOK_SELECTED_TEXT : LOOK_BASE];
	return TRUE;
}

short lister_look_backfill(const BackdropInfo *info)
{
	const Look *look = info && info->lister ? drawn_look() : NULL;

	return look ? look->pen[LOOK_BASE] : 0;
}

/************************************ Spaces ************************************/

short lister_look_bar_space(void)
{
	return lister_look_drawn() ? 5 : 0;
}

short lister_look_tools_space(void)
{
	return lister_look_drawn() ? 4 : 0;
}

short lister_look_cell_space(void)
{
	return lister_look_drawn() ? 8 : 0;
}

short lister_look_row_space(short spacing)
{
	return lister_look_drawn() ? 9 : spacing;
}

short lister_look_icon_space(short spacing)
{
	return lister_look_drawn() ? 10 : spacing;
}

short lister_look_path_space(void)
{
	return lister_look_drawn() ? 2 : 0;
}

short lister_look_path_margin(void)
{
	return lister_look_drawn() ? 6 : 0;
}

short lister_look_icon_size(short row_height)
{
	return lister_look_drawn() && row_height > MENU_ICON ? MENU_ICON : row_height;
}

/************************************ Parts ************************************/

static void fill(const struct RastPort *rp, short left, short top, short right, short bottom, ULONG rgb)
{
	struct RastPort copy = *rp;

	if (left > right || top > bottom)
		return;
	SetDrMd(&copy, JAM1);
	SetRPAttrs(&copy, RPTAG_PenMode, FALSE, RPTAG_FgColor, rgb, TAG_END);
	RectFill(&copy, left, top, right, bottom);
}

// The pens are the same with other colours; everything is drawn again on the
// colour of the list, which shows in the rows between its parts
void lister_look_changed(Lister *lister)
{
	const Look *look = drawn_look();
	struct Window *window = lister->window;

	if (!lister_valid_window(lister))
		return;
	if (look)
		fill(window->RPort,
			 window->BorderLeft,
			 window->BorderTop,
			 window->Width - window->BorderRight - 1,
			 window->Height - window->BorderBottom - 1,
			 look->rgb[LOOK_BASE]);
	RefreshWindowFrame(window);
	lister_refresh(lister, LREFRESH_FULL | LREFRESH_FULL_ICON);
}

static void show_button(const GUI_Element *area, ULONG face, ULONG border)
{
	const struct Rectangle *rect = &area->rect;

	fill(&area->rast, rect->MinX + 1, rect->MinY, rect->MaxX - 1, rect->MaxY, border);
	fill(&area->rast, rect->MinX, rect->MinY + 1, rect->MaxX, rect->MaxY - 1, border);
	fill(&area->rast, rect->MinX + 1, rect->MinY + 1, rect->MaxX - 1, rect->MaxY - 1, face);
}

// A triangle ARROW_HALF lines high around x; down: it stands on its point
static void show_arrow(const struct RastPort *rp, short x, short top, BOOL down)
{
	ULONG rgb = lister_look_rgb(LOOK_WINDOW_TEXT, 0);
	short line;

	for (line = 0; line < ARROW_HALF; line++)
	{
		short half = down ? ARROW_HALF - 1 - line : line;

		fill(rp, x - half, top + line, x + half, top + line, rgb);
	}
}

static short place_button(GUI_Element *area, Lister *lister, short right, short width)
{
	area->box.Left = right - width + 1;
	area->box.Top = lister->window->BorderTop + 3;
	area->box.Width = width;
	area->box.Height = lister->name_area.box.Height + 2 * lister_look_bar_space() - 5;
	display_gui_complete(area, lister->window->RPort);
	return area->box.Left - BUTTON_GAP - 1;
}

void lister_look_place_status(Lister *lister)
{
	short right = lister->window->Width - lister->window->BorderRight - BUTTON_GAP;

	if (!lister_look_drawn())
		return;
	right = place_button(&lister->status_area, lister, right, lister->status_area.box.Width + 14);
	right = place_button(&lister->parent_area, lister, right, BUTTON_WIDTH);
	right = place_button(&lister->command_area, lister, right, BUTTON_WIDTH);
	lister->name_area.box.Left = lister->window->BorderLeft + BUTTON_GAP;
	lister->name_area.box.Width = right - lister->name_area.box.Left;
	display_gui_complete(&lister->name_area, lister->window->RPort);
}

BOOL lister_look_show_bars(Lister *lister)
{
	const Look *look = drawn_look();

	if (!look)
		return FALSE;
	fill(lister->window->RPort,
		 lister->window->BorderLeft,
		 lister->window->BorderTop,
		 lister->window->Width - lister->window->BorderRight - 1,
		 lister->name_area.rect.MaxY + lister_look_bar_space() + 1,
		 look->rgb[LOOK_WINDOW]);
	return TRUE;
}

BOOL lister_look_show_status(Lister *lister)
{
	const Look *look = drawn_look();
	GUI_Element *badge = &lister->status_area;
	struct RastPort *rp = &badge->rast;
	ULONG face, border;
	short text_pen, width;
	char text[LISTER_STATUS_WORD];

	if (!look)
		return FALSE;
	face = look->rgb[LOOK_BUTTON];
	border = look->rgb[LOOK_BORDER];
	text_pen = look->pen[LOOK_WINDOW_TEXT];
	show_button(&lister->command_area, face, border);
	show_button(&lister->parent_area, face, border);
	show_arrow(&lister->command_area.rast,
			   (lister->command_area.rect.MinX + lister->command_area.rect.MaxX) / 2,
			   lister->command_area.rect.MinY + (lister->command_area.box.Height - ARROW_HALF) / 2,
			   TRUE);
	show_arrow(&lister->parent_area.rast,
			   (lister->parent_area.rect.MinX + lister->parent_area.rect.MaxX) / 2,
			   lister->parent_area.rect.MinY + (lister->parent_area.box.Height - ARROW_HALF) / 2,
			   FALSE);

	if (!lister_busy_for_function(lister, LISTERF_BUSY) && lister->flags & (LISTERF_SOURCE | LISTERF_DEST))
	{
		face = look->rgb[(lister->flags & LISTERF_SOURCE) ? LOOK_SOURCE : LOOK_DEST];
		border = mix(0xff000000, face, 15);
		text_pen = look->pen[LOOK_BADGE_TEXT];
	}
	show_button(badge, face, border);
	lister_status_word(lister, text);
	SetAPen(rp, text_pen);
	SetDrMd(rp, JAM1);
	SetSoftStyle(rp, FSF_BOLD, FSF_BOLD);
	width = TextLength(rp, text, strlen(text));
	Move(rp,
		 badge->box.Left + (badge->box.Width - width) / 2,
		 badge->box.Top + (badge->box.Height - rp->TxHeight) / 2 + rp->TxBaseline);
	Text(rp, text, strlen(text));
	SetSoftStyle(rp, 0, FSF_BOLD);
	return TRUE;
}

BOOL lister_look_show_tools(struct RastPort *rp, short left, short right, short top, short height)
{
	const Look *look = drawn_look();
	short space = lister_look_tools_space(), rows = height + 2 * space - 1, row;
	ULONG light, dark;

	if (!look)
		return FALSE;
	light = look->rgb[LOOK_WINDOW];
	dark = mix(0xff000000, light, 22);
	for (row = 0; row < rows; row++)
		fill(rp, left, top - space + row, right, top - space + row, mix(light, dark, row * 85 / rows));
	fill(rp, left, top - space + rows, right, top - space + rows, look->rgb[LOOK_BORDER]);
	return TRUE;
}

void lister_look_begin_titles(struct RastPort *rp)
{
	const Look *look = drawn_look();

	if (!look)
		return;
	SetBPen(rp, look->pen[LOOK_HEADER]);
	SetSoftStyle(rp, FSF_BOLD, FSF_BOLD);
}

void lister_look_clear_title(struct RastPort *rp, short left, short top, short right, short bottom)
{
	const Look *look = drawn_look();

	if (look)
		fill(rp, left, top, right, bottom, look->rgb[LOOK_HEADER]);
}

BOOL lister_look_sort_arrow(struct RastPort *rp, const struct Rectangle *title, BOOL reverse)
{
	if (!lister_look_drawn())
		return FALSE;
	show_arrow(rp, title->MaxX - 12, (title->MinY + title->MaxY - ARROW_HALF) / 2 + 1, !reverse);
	return TRUE;
}

// The edges of the list; the caller clips its rows away
BOOL lister_look_clear_list(Lister *lister)
{
	const struct Rectangle *rect = &lister->list_area.rect;
	const Look *look = drawn_look();

	if (!look)
		return FALSE;
	fill(lister->window->RPort, rect->MinX, rect->MinY, rect->MaxX, rect->MaxY, look->rgb[LOOK_BASE]);
	return TRUE;
}

// The frame around the path field, which has no border of its own
void lister_look_show_path(Lister *lister, const struct Rectangle *room)
{
	static const LookColour colours[] = {LOOK_WINDOW, LOOK_BORDER, LOOK_BASE};
	const Look *look = drawn_look();
	const struct RastPort *rp = lister->window->RPort;
	short inset[] = {0, lister_look_path_margin() - 2, lister_look_path_margin() - 1}, ring;

	if (!look || !(lister->flags & LISTERF_PATH_FIELD))
		return;
	for (ring = 0; ring < 3; ring++)
		fill(rp,
			 room->MinX + inset[ring],
			 room->MinY + 1 + inset[ring],
			 room->MaxX - inset[ring],
			 room->MaxY - inset[ring],
			 look->rgb[colours[ring]]);
}
