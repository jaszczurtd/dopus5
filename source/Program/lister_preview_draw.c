/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */

#include "dopus.h"
#include "lister_preview.h"
#include <graphics/rpattr.h>

#define PAPER lister_look_rgb(LOOK_BASE, 0xffffffff)
#define INK lister_look_rgb(LOOK_TEXT, 0xff16191e)
#define LABEL lister_look_rgb(LOOK_LABEL, 0xff485665)
#define RULE lister_look_rgb(LOOK_BORDER, 0xffb7bcc0)
#define HEADING lister_look_rgb(LOOK_HEADER, 0xffb7bcc0)
#define TRACK lister_look_rgb(LOOK_WINDOW, 0xffe6e8eb)
#define SAMPLE lister_look_rgb(LOOK_WINDOW, 0xfff1f3f5)
#define PLAYER 0xff22252a
#define PLAYER_INK 0xffffffff
#define PLAYER_TRACK 0xff485665
#define PROGRESS 0xff21a6da

typedef struct
{
	struct RastPort rp;
	ListerPreview *panel;
	int x, end, clip_top;
	BOOL measure;
} Canvas;

static void colour(Canvas *c, ULONG rgb)
{
	SetRPAttrs(&c->rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, rgb, TAG_END);
}

static void fill(Canvas *c, int x, int y, int x2, int y2, ULONG rgb)
{
	y = MAX(y, c->clip_top);
	y2 = MIN(y2, c->panel->bottom);
	if (y2 >= y && x2 >= x)
	{
		colour(c, rgb);
		RectFill(&c->rp, x, y, x2, y2);
	}
}

static int label(Canvas *c, int x, int y, int limit, const char *text, ULONG rgb)
{
	struct TextExtent extent;
	struct RastPort *rp = &c->rp;
	int n;
	if (!text || !*text || limit <= x)
		return 0;
	n = TextFit(rp, (STRPTR)text, strlen(text), &extent, NULL, 1, limit - x, rp->TxHeight);
	if (!c->measure && n > 0 && y >= c->clip_top && y + rp->TxHeight <= c->panel->bottom + 1)
	{
		colour(c, rgb);
		Move(rp, x, y + rp->TxBaseline);
		Text(rp, (STRPTR)text, n);
	}
	return n;
}

// TextFit stops at a character boundary even for a MIME type or path
// without spaces. Keep measuring below the window for the scrollbar.
static int wrapped(Canvas *c, int x, int y, int limit, const char *text, ULONG rgb)
{
	while (*text)
	{
		int n = label(c, x, y, limit, text, rgb);
		y += c->panel->line;
		if (!n)
			break;
		text += n;
	}
	return y;
}

static void header(Canvas *c)
{
	ListerPreview *p = c->panel;
	struct Rectangle box = {p->left, p->top, p->right, p->body - 1};
	char heading[128];
	fill(c, box.MinX, box.MinY, box.MaxX, box.MaxY, HEADING);
	do3dbox(&c->rp, &box, FALSE);
	if (!p->compact)
	{
		stccpy(heading, GetString(&locale, MSG_LINUX_PREVIEW), sizeof(heading) - 16);
		if (p->count)
			lsprintf(heading + strlen(heading), " (%lu)", (ULONG)p->count);
		label(c, c->x, p->top + 1 + lister_look_bar_space(), p->right - PREVIEW_TAB, heading, INK);
	}
	label(c, p->right - 14, p->top + 1 + lister_look_bar_space(), p->right, p->compact ? "<" : ">", INK);
}

static void timestamp(char *buf, long long ms)
{
	ULONG seconds = ms > 0 ? (ULONG)(ms / 1000) : 0;
	if (seconds >= 3600)
		lsprintf(buf, "%lu:%02lu:%02lu", seconds / 3600, seconds / 60 % 60, seconds % 60);
	else
		lsprintf(buf, "%02lu:%02lu", seconds / 60, seconds % 60);
}

static void playback_icon(Canvas *c, int x, int y, BOOL playing)
{
	if (playing)
	{
		fill(c, x, y - 5, x + 2, y + 5, PLAYER_INK);
		fill(c, x + 6, y - 5, x + 8, y + 5, PLAYER_INK);
	}
	else
		for (int i = 0; i < 6; i++)
			fill(c, x + 2 * i, y - 5 + i, x + 2 * i + 1, y + 5 - i, PLAYER_INK);
}

static void muted_icon(Canvas *c, int x, int y)
{
	fill(c, x, y - 2, x + 3, y + 2, PLAYER_INK);
	for (int i = 0; i <= 4; i++)
		fill(c, x + 4 + i, y - 2 - i, x + 4 + i, y + 2 + i, PLAYER_INK);
	for (int i = 0; i < 13; i++)
		fill(c, x - 1 + i, y + 6 - i, x + i, y + 6 - i, 0xffff695e);
}

static void controls(Canvas *c, PreviewSection *s)
{
	ListerPreview *p = c->panel;
	PreviewFrame *frame = &s->frame;
	int y = preview_controls_y(p, s), mid = y + (p->line + 6) / 2;
	int start = preview_seek_x(p), end = c->end - 26;
	char time[48];
	if (mid + 7 < p->body || mid - 7 > p->bottom)
		return;
	fill(c, c->x, y, c->end, y + p->line + 5, PLAYER);
	playback_icon(c, c->x + 7, mid, frame->playing);
	timestamp(time, frame->position_ms);
	strcat(time, " / ");
	timestamp(time + strlen(time), frame->duration_ms);
	label(c, c->x + 24, y + 4, start - 4, time, PLAYER_INK);
	fill(c, start, mid - 1, end, mid + 1, PLAYER_TRACK);
	if (frame->duration_ms > 0)
	{
		int played = (end - start) * (double)frame->position_ms / frame->duration_ms;
		fill(c, start, mid - 1, MIN(start + played, end), mid + 1, PROGRESS);
	}
	muted_icon(c, c->end - 17, mid);
}

static void show_image(Canvas *c, const PreviewSection *s)
{
	const PreviewFrame *f = &s->frame;
	ListerPreview *p = c->panel;
	int x = c->x + (p->image_width - f->width) / 2;
	int top = preview_picture_y(p, s) + (p->picture - f->height) / 2;
	int skip = MAX(0, p->body - top);
	int rows = MIN(f->height, p->bottom + 1 - top) - skip;
	if (rows <= 0 || f->width > p->image_width || f->height > p->picture)
		return;
	if (f->icon)
		WritePixelArrayAlpha((APTR)f->pixels, 0, skip, f->width * 4, &c->rp, x, top + skip, f->width, rows, 0xffffffff);
	else
		WritePixelArray((APTR)f->pixels, 0, skip, f->width * 4, &c->rp, x, top + skip, f->width, rows, RECTFMT_ARGB);
}

// The folder is available immediately, even while the worker waits on a mount.
static void folder_icon(Canvas *c, const PreviewSection *s)
{
	ListerPreview *p = c->panel;
	int unit = MIN(8, p->picture / 12);
	int x = c->x + (p->image_width - 14 * unit) / 2;
	int y = preview_picture_y(p, s) + (p->picture - 10 * unit) / 2;
	int right = x + 14 * unit - 1, bottom = y + 10 * unit - 1;
	fill(c, x + 2, y, x + 5 * unit, y + 2 * unit, 0xffc38324);
	for (int i = 0; i < unit; ++i)
		fill(c, x + 5 * unit, y + i, x + 5 * unit + i, y + i, 0xffc38324);
	fill(c, x, y + unit, right, bottom - 2, 0xffc38324);
	fill(c, x + unit, y + 2 * unit, right - unit, bottom - unit, RULE);
	fill(c, x + unit, y + 2 * unit + 2, right - unit, bottom - unit, PAPER);
	fill(c, x + 2, bottom, right - 2, bottom + 1, 0xffb37321);
	for (int i = 0; i < 6 * unit; i += 2)
	{
		int offset = (6 * unit - i) / 3;
		int top = y + 4 * unit + i;
		fill(c, x + offset, top, right + offset, top + 1, i ? 0xffffce62 : 0xffffe39b);
	}
}

// Keep line breaks and wrap a long line at the last whole character.
static void sample_lines(Canvas *c, const char *text, int y, int bottom)
{
	char line[sizeof(((PreviewFrame *)0)->text)];
	stccpy(line, text, sizeof(line));
	char *cursor = line;
	while (*cursor && y + c->panel->line < bottom)
	{
		char *end = strchr(cursor, '\n');
		if (end)
			*end = 0;
		for (char *ch = cursor; *ch; ++ch)
			if ((UBYTE)*ch < ' ')
				*ch = ' ';
		int n = label(c, c->x + 5, y, c->end - 5, cursor, INK);
		y += c->panel->line;
		if (n > 0 && cursor[n])
		{
			if (end)
				*end = '\n';
			cursor += n;
		}
		else if (end)
			cursor = end + 1;
		else
			break;
	}
}

static void preview_status(Canvas *c, int top, int bottom, BOOL complete)
{
	const char *text = complete ? (const char *)GetString(&locale, MSG_LINUX_NO_PREVIEW) : "...";
	int width = TextLength(&c->rp, (STRPTR)text, strlen(text));
	int x = c->x + MAX(0, (c->panel->image_width - width) / 2);
	label(c, x, (top + bottom - c->rp.TxHeight) / 2, c->end, text, LABEL);
}

static void show_sample(Canvas *c, const PreviewSection *s)
{
	int top = preview_picture_y(c->panel, s), bottom = top + c->panel->picture;
	const PreviewFrame *f = &s->frame;
	const char *text = f->text;
	fill(c, c->x, top, c->end, bottom - 1, SAMPLE);
	if (!*text)
	{
		preview_status(c, top, bottom, f->complete);
		return;
	}
	sample_lines(c, text, top + 5, bottom);
}

static int value_column(const Canvas *c)
{
	return c->x + c->panel->image_width / 3;
}

static int property(Canvas *c, int y, ULONG id, const char *value)
{
	int column = value_column(c);
	int left = wrapped(c, c->x, y, column - 3, GetString(&locale, id), LABEL);
	int right = wrapped(c, column, y, c->end + 1, value && *value ? value : "-", INK);
	return MAX(left, right);
}

static int video_details(Canvas *c, const PreviewFrame *f, int y)
{
	char buf[64] = {0};
	if (f->duration_ms > 0)
		timestamp(buf, f->duration_ms);
	y = property(c, y, MSG_LINUX_DURATION, buf);
	buf[0] = 0;
	if (f->source_width && f->source_height)
		lsprintf(buf, "%ld x %ld", (LONG)f->source_width, (LONG)f->source_height);
	y = property(c, y, MSG_LINUX_RESOLUTION, buf);
	y = property(c, y, MSG_LINUX_CODEC, f->codec);
	buf[0] = 0;
	if (f->bitrate > 0)
	{
		ULONG tenths = f->bitrate / 100000;
		if (tenths >= 10)
			lsprintf(buf, "%lu.%lu Mb/s", tenths / 10, tenths % 10);
		else
			lsprintf(buf, "%lu kb/s", (ULONG)(f->bitrate / 1000));
	}
	return property(c, y, f->total_bitrate ? MSG_LINUX_TOTAL_RATE : MSG_LINUX_BITRATE, buf);
}

// Compare the formatted text: different byte totals may round to the same size.
static void folder_value(Canvas *c, PreviewSection *s, int row, ULONG id, const char *value)
{
	ListerPreview *p = c->panel;
	int y = row ? s->folder_end[row - 1] : preview_controls_y(p, s) + 8;
	char *previous = s->folder_values[row];
	if (!value[0])
		value = "-";
	if (c->measure || p->dirty)
	{
		int end = property(c, y, id, value);
		if (c->measure && end != s->folder_end[row])
			p->dirty = TRUE;
		s->folder_end[row] = end;
		if (c->measure)
			return;
	}
	else
	{
		if (!strcmp(previous, value))
			return;
		int column = value_column(c);
		fill(c, column, y, c->end, s->folder_end[row] - 1, PAPER);
		wrapped(c, column, y, c->end + 1, value, INK);
	}
	stccpy(previous, value, sizeof(s->folder_values[row]));
}

static void folder_details(Canvas *c, PreviewSection *s)
{
	const PreviewFrame *f = &s->frame;
	char buf[sizeof(s->folder_values[0])];
	UQUAD files = f->files, folders = f->folders;
	const char *pending = f->complete ? "-" : "...";
	ItoaU64(&files, buf, sizeof(buf), 0);
	folder_value(c, s, 0, MSG_LINUX_PREVIEW_FILES, f->counted ? buf : pending);
	ItoaU64(&folders, buf, sizeof(buf), 0);
	folder_value(c, s, 1, MSG_LINUX_PREVIEW_FOLDERS, f->counted ? buf : pending);
	if (f->counted)
	{
		lister_size_units(f->bytes, buf, sizeof(buf));
		if (!f->complete)
			strcat(buf, " ...");
		else if (f->partial || f->blocked)
		{
			strcat(buf, " (");
			stccpy(buf + strlen(buf), GetString(&locale, MSG_LINUX_PREVIEW_PARTIAL), sizeof(buf) - strlen(buf) - 1);
			strcat(buf, ")");
		}
	}
	folder_value(c, s, 2, MSG_LISTER_TITLE_SIZE, f->counted ? buf : pending);
	folder_value(c, s, 3, MSG_LISTER_TITLE_PROTECT, f->access[0] ? f->access : s->access);
}

static int file_details(Canvas *c, const PreviewFrame *f, const PreviewEntry *e, int y)
{
	char buf[48] = {0};
	if (f->video)
		y += c->panel->line + 6;
	y = property(c, y, MSG_LISTER_TITLE_FILETYPE, f->mime);
	lister_size_units(e->size, buf, sizeof(buf));
	y = property(c, y, MSG_LISTER_TITLE_SIZE, buf);
	if (f->video)
		y = video_details(c, f, y);
	else if (f->source_width > 0)
	{
		lsprintf(buf, "%ld x %ld", (LONG)f->source_width, (LONG)f->source_height);
		y = property(c, y, MSG_LINUX_RESOLUTION, buf);
	}
	return y;
}

static void section_text(Canvas *c, PreviewSection *s)
{
	ListerPreview *p = c->panel;
	PreviewEntry *e = preview_selection_entry(p->selection, s->index);
	const PreviewFrame *f = &s->frame;
	int start = s->top + 5;
	SetSoftStyle(&c->rp, FSF_BOLD, FSF_BOLD);
	int end = wrapped(c, c->x, start, c->end + 1, e->name, INK);
	s->name_lines = (end - start) / p->line;
	SetSoftStyle(&c->rp, 0, FSF_BOLD);
	if (s->folder)
	{
		folder_details(c, s);
		s->path_y = s->folder_end[3];
	}
	else
	{
		int y = file_details(c, f, e, preview_controls_y(p, s) + 8);
		s->path_y = property(c, y, MSG_LISTER_TITLE_PROTECT, f->access[0] ? f->access : e->access);
	}
	s->path_end = property(c, s->path_y, MSG_PATH, e->path);
}

static void draw_section(Canvas *c, PreviewSection *s)
{
	ListerPreview *p = c->panel;
	int bottom = s->bottom - 1;
	if (p->dirty || s->details)
	{
		fill(c, c->x, s->top, c->end, bottom - 1, PAPER);
		fill(c, c->x, bottom, c->end, bottom, RULE);
		section_text(c, s);
		if (s->folder)
			folder_icon(c, s);
		else if (!s->frame.pixels)
			show_sample(c, s);
	}
	else if (s->folder)
		folder_details(c, s);
	if (s->frame.pixels)
		show_image(c, s);
	if (s->frame.video && !s->frame.blocked)
		controls(c, s);
	s->changed = s->details = FALSE;
}

static void init_canvas(Canvas *c, Lister *lister, ListerPreview *p, BOOL measure)
{
	c->rp = lister->title_area.rast;
	c->panel = p;
	c->measure = measure;
	c->x = preview_image_x(p);
	c->end = c->x + p->image_width - 1;
	c->clip_top = p->top;
	SetDrMd(&c->rp, JAM1);
}

int lister_preview_measure(Lister *lister, ListerPreview *p, PreviewSection *s)
{
	Canvas canvas;
	init_canvas(&canvas, lister, p, TRUE);
	section_text(&canvas, s);
	return s->path_end - s->top + 4;
}

void lister_preview_paint(Lister *lister, ListerPreview *p)
{
	Canvas canvas, *c = &canvas;
	init_canvas(c, lister, p, FALSE);
	if (p->dirty && p->bottom >= p->body)
	{
		header(c);
		if (lister->preview_width)
			fill(c, p->left, p->body, p->right, p->bottom, p->compact ? TRACK : PAPER);
		if (!p->compact && p->range)
		{
			fill(c, p->right - PREVIEW_SCROLL + 1, p->body, p->right, p->bottom, TRACK);
			fill(c, p->right - PREVIEW_SCROLL + 3, p->thumb, p->right - 2, p->thumb + p->thumb_height - 1, LABEL);
		}
		if (!p->compact)
		{
			// The look GTK shows a line; the panel is dragged by its whole edge
			fill(c, p->left, p->body, p->left + (lister_look_drawn() ? 1 : PREVIEW_SPLIT) - 1, p->bottom, RULE);
			if (!p->count)
				preview_status(c, p->body, p->bottom + 1, TRUE);
		}
	}
	c->clip_top = p->body;
	for (PreviewSection *s = p->visible; s; s = s->next)
		if (p->dirty || s->changed)
			draw_section(c, s);
	p->dirty = FALSE;
}
