/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */

#include "dopus.h"
#include "lister_preview.h"

enum { DRAG_NONE, DRAG_DIVIDER, DRAG_SCROLL, DRAG_SEEK };
enum { MODE_AUTO, MODE_OPEN, MODE_COLLAPSED };

// Name column icons have their own lifetime, even with the panel disabled.
typedef struct PreviewRowIcons
{
	PreviewIcons *cache;
	TimerHandle *timer;
	BOOL pending;
	char path[DOPUS_PATH_SIZE];
} PreviewRowIcons;

const UBYTE *lister_preview_icon(Lister *lister, const DirEntry *entry, short size)
{
	PreviewRowIcons *icons = lister->row_icons;
	PreviewEntry file;
	int pending;

	if (lister->view_hidden || !previewicons_candidate(entry->de_Node.dn_Name) ||
		(lister->edit_type == DISPLAY_NAME && entry == lister->edit_entry))
		return NULL;
	if (!icons && !(lister->row_icons = icons = AllocVec(sizeof(*icons), MEMF_CLEAR)))
		return NULL;
	if (!preview_row_file(lister->cur_buffer, entry, &file, icons->path, sizeof(icons->path)))
		return NULL;

	// The same path may have been replaced or grown since the last read.
	UQUAD revision = (file.revision * 1099511628211ULL) ^ file.size;
	const UBYTE *pixels = previewicons_get(&icons->cache, file.path, size, revision, &pending);
	icons->pending |= pending;
	return pixels;
}

static void close_row_icons(Lister *lister)
{
	PreviewRowIcons *icons = lister->row_icons;
	if (icons)
	{
		FreeTimer(icons->timer);
		previewicons_free(icons->cache);
		FreeVec(icons);
		lister->row_icons = NULL;
	}
}

static void poll_row_icons(Lister *lister)
{
	PreviewRowIcons *icons = lister->row_icons;
	if (!icons)
		return;
	if (!lister_valid_window(lister) || lister->view_hidden || (lister->flags & LISTERF_VIEW_ICONS))
	{
		close_row_icons(lister);
		return;
	}
	if (!icons->pending || (TimerActive(icons->timer) && !CheckTimer(icons->timer)))
		return;
	if (!icons->timer && !(icons->timer = AllocTimer(UNIT_MICROHZ, lister->timer_port)))
	{
		close_row_icons(lister);
		return;
	}
	if (!lister->host_resize_pending && lister->edit_type < 0 &&
		!(lister->flags & (LISTERF_BUSY | LISTERF_LOCK | LISTERF_NO_REFRESH)))
	{
		int result = previewicons_poll(icons->cache);
		icons->pending = result & PREVIEW_ICONS_PENDING;
		if ((result & PREVIEW_ICONS_CHANGED) && !lister_dual_refresh_all(lister, 0))
			lister_refresh_display(lister, 0);
	}
	if (icons->pending)
		StartTimer(icons->timer, 0, 80000);
}

static void drop_request(PreviewSection *s)
{
	if (s->request)
	{
		DOPUS_ATOMIC_STORE(s->request->cancelled, TRUE);
		linux_preview_release(s->request);
		s->request = NULL;
	}
}

static void free_section(PreviewSection *s)
{
	drop_request(s);
	previewhost_close(s->host);
	FreeVec(s);
}

static void clear_sections(ListerPreview *p)
{
	while (p->visible)
	{
		PreviewSection *s = p->visible;
		p->visible = s->next;
		free_section(s);
	}
}

static void close_panel(Lister *lister)
{
	ListerPreview *p = lister->preview;
	if (p)
	{
		if (p->drag && lister->window)
			DOPUS_ATOMIC_AND(lister->window->Flags, ~WFLG_REPORTMOUSE);
		clear_sections(p);
		FreeTimer(p->timer);
		preview_selection_free(p->selection);
		FreeVec(p);
		lister->preview = NULL;
	}
	lister->preview_width = 0;
	lister->preview_tab_left = 0;
}

void lister_preview_close(Lister *lister)
{
	close_panel(lister);
	close_row_icons(lister);
}

static ListerPreview *new_panel(Lister *lister)
{
	ListerPreview *p = AllocVec(sizeof(*p), MEMF_CLEAR);
	if (p)
	{
		p->preferred = -1;
		p->dirty = TRUE;
		p->timer = AllocTimer(UNIT_MICROHZ, lister->timer_port);
		if (!p->timer)
		{
			FreeVec(p);
			return NULL;
		}
	}
	return p;
}

// Reserve space only below the toolbar. A narrow lister keeps its columns
// and offers an expand button at the end of the header.
static int reserve_width(Lister *lister, ListerPreview *p)
{
	int w = lister->window->GZZWidth;
	BOOL dual = lister_dual_one_window(lister);
	int minimum = dual ? 700 : 320;
	int width = p->wanted ? p->wanted : w * 37 / 100;
	int min_panel = MAX(238, 25 * lister->window->WScreen->RastPort.TxWidth);
	int list_min = dual ? 280 : 65;
	p->compact = FALSE;
	if (w < 90)
		return 0;
	if (p->mode == MODE_COLLAPSED || w < list_min + 120 || (p->mode == MODE_AUTO && w < minimum + min_panel))
	{
		p->compact = TRUE;
		return (lister->more_flags & LISTERF_TITLE) ? 0 : PREVIEW_TAB;
	}
	int available = MAX(list_min, w - min_panel);
	minimum = MIN(minimum, available);
	width = MAX(min_panel, width);
	width = MIN(880, width);
	return MIN(w - minimum, width);
}

static void scroll_panel(ListerPreview *p, long long offset)
{
	int height = p->bottom - p->body + 1;
	long long total = (long long)p->stride * p->count + p->extra;
	int thumb = (long long)height * height / MAX(1, total);
	p->range = MAX(0, total - height);
	p->offset = MIN(p->range, MAX(0, offset));
	p->thumb_height = MIN(height, MAX(20, thumb));
	p->thumb = p->body;
	if (p->range)
		p->thumb += p->offset * (height - p->thumb_height) / p->range;
	p->dirty = TRUE;
}

static int preview_right(Lister *lister, BOOL tab)
{
	int right = lister->window->Width - lister->window->BorderRight - 1;
	// Leave the close button in place in a narrow Dual.
	if (tab && lister_dual_one_window(lister))
		right -= MAX(8, lister->window->BorderRight);
	return right;
}

// On resize keep the same entry at the top. Remeasure only visible text.
static void reset_heights(ListerPreview *p)
{
	if (!p->extra)
		return;
	for (unsigned int i = 0; i < p->count; ++i)
		preview_selection_entry(p->selection, i)->extra = 0;
	p->offset = (long long)p->first * p->stride + MIN(p->stride - 1, p->offset - p->first_y);
	p->extra = 0;
}

static void panel_geometry(Lister *lister, ListerPreview *p)
{
	int line = lister->title_area.rast.TxHeight + 3;
	int previous = p->stride, width = p->image_width;
	p->right = preview_right(lister, lister->preview_tab_left != 0);
	p->top = lister->toolbar_area.rect.MaxY + 1 + lister_look_tools_space();
	p->bottom = lister->path_border.MinY - 1;
	if (lister_dual_one_window(lister))
	{
		p->bottom = lister->path_border.MaxY;
		if (lister->preview_tab_left)
			p->top = lister->title_area.box.Top;
	}
	p->left = p->right - (p->compact ? PREVIEW_TAB : lister->preview_width) + 1;
	p->body = p->top + lister->title_area.box.Height;
	p->image_width = p->right - preview_image_x(p) - PREVIEW_MARGIN - PREVIEW_SCROLL + 1;
	if (width != p->image_width || line != p->line)
		reset_heights(p);
	p->line = line;
	p->picture = MAX(1, p->image_width * 9 / 16);
	p->stride = p->picture + line * 12 + 27;
	if (previous && p->stride != previous)
		p->offset = p->offset * p->stride / previous;
	scroll_panel(p, p->offset);
}

static BOOL same_file(const PreviewSection *s, const PreviewEntry *e)
{
	return e && s->folder == e->folder && s->revision == e->revision && s->size == e->size &&
		   !strcmp(s->access, e->access) && !strcmp(s->path, e->path);
}

static PreviewSection *take_section(PreviewSection **list, const PreviewEntry *e, int width)
{
	while (*list)
	{
		PreviewSection *s = *list;
		if ((s->folder || width == s->width) && same_file(s, e))
		{
			*list = s->next;
			return s;
		}
		list = &s->next;
	}
	return NULL;
}

// Runs in the handler task. Leave the lister free to cancel or change drawers.
static BOOL archive_allowed(const char *path, BOOL (*stop)(void *), void *arg)
{
	PreviewHost *check = previewhost_check(path);
	PreviewFrame frame;
	int result = 0;

	while (!stop(arg) && !(result = previewhost_poll(check, &frame)))
		Delay(1);
	previewhost_close(check);
	return result > 0 && !frame.blocked;
}

// Ask the handler of an archive for the entry
static LinuxPreviewRequest *new_request(const char *handler, const PreviewSection *s)
{
	LinuxPreviewRequest *request = calloc(1, sizeof(*request) + strlen(s->path) + 1);
	struct MsgPort *port;

	if (!request)
		return NULL;
	strcpy(request->path, s->path);
	request->msg.mn_Node.ln_Name = LINUX_PREVIEW_NAME;
	request->msg.mn_Length = sizeof(*request);
	request->folder = s->folder;
	request->allowed = archive_allowed;
	request->fd = -1;
	request->users = 2;
	Forbid();
	if ((port = FindPort(handler)))
		PutMsg(port, &request->msg);
	Permit();
	if (!port)
	{
		free(request);
		request = NULL;
	}
	return request;
}

static PreviewSection *new_section(ListerPreview *p, PreviewEntry *e)
{
	const char *handler = preview_selection_handler(p->selection);
	PreviewSection *s = AllocVec(sizeof(*s) + strlen(e->path) + 1, MEMF_CLEAR);
	if (!s)
		return NULL;
	strcpy(s->path, e->path);
	strcpy(s->access, e->access);
	s->size = e->size;
	s->revision = e->revision;
	s->width = p->image_width;
	s->folder = e->folder;
	s->requested = !s->folder && p->count == 1 && !e->paused;
	if (*handler)
		s->request = new_request(handler, s);
	else
		s->host = previewhost_open(s->path, -1, s->width, p->picture, s->requested, e->resume_ms, s->folder);
	if (!s->host && !s->request)
		s->frame.complete = TRUE;
	return s;
}

// Without overflow, jump straight to the first visible section. Otherwise
// the wheel needs only the heights between the old and new positions.
static void find_first(ListerPreview *p)
{
	if (!p->extra)
	{
		p->first = p->offset / p->stride;
		p->first_y = (long long)p->first * p->stride;
		return;
	}
	while (p->first && p->first_y > p->offset)
		p->first_y -= p->stride + preview_selection_entry(p->selection, --p->first)->extra;
	while (p->first < p->count)
	{
		int height = p->stride + preview_selection_entry(p->selection, p->first)->extra;
		if (p->first_y + height > p->offset)
			break;
		p->first_y += height;
		++p->first;
	}
}

static void update_sections(ListerPreview *p)
{
	PreviewSection *old = p->visible, **link = &p->visible;
	find_first(p);
	int top = p->body + (int)(p->first_y - p->offset);

	p->visible = NULL;
	for (unsigned int i = p->first; i < p->count && top <= p->bottom; ++i)
	{
		PreviewEntry *e = preview_selection_entry(p->selection, i);
		PreviewSection *s = take_section(&old, e, p->image_width);
		if (!s && !(s = new_section(p, e)))
			break;
		s->index = i;
		s->top = top;
		top += p->stride + e->extra;
		s->bottom = top;
		s->next = NULL;
		*link = s;
		link = &s->next;
	}
	while (old)
	{
		PreviewSection *s = old;
		old = old->next;
		free_section(s);
	}
}

// The handler counted the drawer, or has the contents of the file, which the
// helper then shows as those of any other
static void poll_request(ListerPreview *p, PreviewSection *s, const PreviewEntry *e)
{
	const LinuxPreviewRequest *request = s->request;
	PreviewFrame *frame = &s->frame;
	int state = DOPUS_ATOMIC_LOAD(request->state);

	if (state == LINUX_PREVIEW_WAITING)
		return;
	if (state == LINUX_PREVIEW_READY && s->folder)
	{
		frame->files = request->files;
		frame->folders = request->folders;
		frame->bytes = request->bytes;
		frame->partial = request->partial;
		frame->counted = TRUE;
	}
	else if (state == LINUX_PREVIEW_READY)
		s->host = previewhost_open(s->path, request->fd, s->width, p->picture, s->requested, e->resume_ms, FALSE);
	frame->complete = !s->host;
	frame->blocked = !s->host && !frame->counted;
	s->changed = TRUE;
	p->dirty |= frame->blocked;
	drop_request(s);
}

static void poll_section(ListerPreview *p, PreviewSection *s)
{
	PreviewEntry *e = preview_selection_entry(p->selection, s->index);
	PreviewFrame *frame = &s->frame;
	int result;
	if (s->request)
		poll_request(p, s, e);
	if (!s->host || (frame->complete && !frame->waiting))
		return;
	int known = frame->pixels != NULL;
	result = previewhost_poll(s->host, frame);
	if (result < 0)
	{
		frame->complete = frame->blocked = TRUE;
		frame->waiting = frame->playing = FALSE;
		if (s->folder)
			s->changed = TRUE;
		else
			p->dirty = TRUE;
	}
	else if (result > 0)
	{
		s->details = !s->folder && (!known || !frame->pixels);
		if (frame->pixels)
			e->resume_ms = frame->position_ms;
		s->changed = TRUE;
	}
}

static void control(PreviewSection *s, BOOL play, long long seek)
{
	previewhost_control(s->host, play, seek);
	s->requested = play;
	s->frame.waiting = s->frame.complete = FALSE;
	s->changed = TRUE;
}

// AxRT can report a pipe or socket as ST_FILE. Only the helper checks
// the host file type, so a slow mount never blocks the lister.
static BOOL poll_sections(ListerPreview *p)
{
	PreviewSection *s;
	unsigned int removed = 0;
	for (s = p->visible; s; s = s->next)
	{
		s->index -= removed;
		poll_section(p, s);
		if (s->frame.not_file)
		{
			p->extra -= preview_selection_entry(p->selection, s->index)->extra;
			preview_selection_remove(p->selection, s->index);
			++removed;
			if (p->preferred > (int)s->index)
				--p->preferred;
		}
	}
	p->count -= removed;
	return removed != 0;
}

// Keep measured space when a section leaves the screen. New details can
// only extend it, so reflow never brings another unmeasured section in.
static void fit_sections(Lister *lister, ListerPreview *p)
{
	long long before = p->extra;
	for (PreviewSection *s = p->visible; s; s = s->next)
	{
		if (!p->dirty && !s->details && !(s->folder && s->changed))
			continue;
		PreviewEntry *e = preview_selection_entry(p->selection, s->index);
		int extra = lister_preview_measure(lister, p, s) - p->stride;
		if (extra > e->extra)
		{
			p->extra += extra - e->extra;
			e->extra = extra;
		}
	}
	if (p->extra != before)
	{
		scroll_panel(p, p->offset);
		update_sections(p);
	}
}

static BOOL can_play(ListerPreview *p, PreviewSection *s)
{
	int y = preview_picture_y(p, s);
	if (!s->frame.video || s->frame.blocked)
		return FALSE;
	if (preview_selection_entry(p->selection, s->index)->paused)
		return FALSE;
	return y <= p->bottom && y + p->picture > p->body;
}

// A partially scrolled section with only its metadata on screen is a
// still. Prefer an explicit Play over the first visible video.
static ULONG update_media(ListerPreview *p)
{
	PreviewSection *s, *active = NULL;
	ULONG delay = 0;
	for (s = p->visible; s; s = s->next)
		if (can_play(p, s) && (!active || (int)s->index == p->preferred))
			active = s;
	for (s = p->visible; s; s = s->next)
	{
		if (s->frame.video && !s->frame.blocked && s->requested != (active == s))
			control(s, active == s, -1);
		if (!s->frame.complete && !s->folder)
			delay = 40000;
		else if ((!s->frame.complete || s->frame.waiting) && !delay)
			delay = 250000;
	}
	return delay;
}

static void refresh_list(Lister *lister, int width)
{
	lister->preview_width = width;
	if (lister_dual_one_window(lister))
		lister_refresh(lister, LREFRESH_FULL);
	else
		lister_refresh_display(lister, REFRESHF_FULL | REFRESHF_SLIDERS);
}

static void restore_title(Lister *lister)
{
	if (lister_dual_one_window(lister))
		lister_dual_refresh(lister, LREFRESH_FULL);
	else
		lister_show_title(lister, TRUE);
}

static void update_layout(Lister *lister, ListerPreview *p)
{
	int previous_tab = lister->preview_tab_left;
	int width = reserve_width(lister, p);
	lister->preview_tab_left = p->compact && !width ? preview_right(lister, TRUE) - PREVIEW_TAB + 1 : 0;
	if (width != lister->preview_width)
		refresh_list(lister, width);
	else if (previous_tab != lister->preview_tab_left && (lister->more_flags & LISTERF_TITLE))
		restore_title(lister);
	panel_geometry(lister, p);
	if (!p->count || p->compact || p->image_width < 1 || p->bottom < p->body)
		clear_sections(p);
	else
		update_sections(p);
	DOPUS_ATOMIC_STORE(lister->preview_redraw, FALSE);
}

static void schedule(ListerPreview *p, ULONG delay)
{
	if (delay && !TimerActive(p->timer))
		StartTimer(p->timer, 0, delay);
}

static void update_selection(ListerPreview *p)
{
	p->count = preview_selection_count(p->selection);
	p->offset = 0;
	p->extra = 0;
	p->preferred = -1;
	p->dirty = TRUE;
}

static BOOL panel_allowed(Lister *lister)
{
	// A lister of GTK widgets shows the preview in its own window
	return lister_valid_window(lister) && !(lister->flags & LISTERF_VIEW_ICONS) && !lister->view_hidden &&
		   !(DOPUS_ATOMIC_LOAD(environment->env->env_lister_flags) & ENVLF_NO_PREVIEW);
}

static void hide_preview(Lister *lister)
{
	int width = lister->preview_width;
	BOOL was_tab = lister->preview->compact;
	close_panel(lister);
	if (!lister_valid_window(lister) || (lister->flags & LISTERF_VIEW_ICONS))
		return;
	if (width)
		refresh_list(lister, 0);
	else if (was_tab && (lister->more_flags & LISTERF_TITLE))
		restore_title(lister);
}

void lister_preview_resized(Lister *lister, UQUAD before)
{
	if (lister->preview)
		preview_selection_resized(lister->preview->selection, before, lister->cur_buffer->buf_SelectedBytes[0]);
}

static void preview_panel_idle(Lister *lister)
{
	ListerPreview *p = lister->preview;
	int changed;
	if (!panel_allowed(lister))
	{
		if (p)
			hide_preview(lister);
		return;
	}
	if (!p && !(lister->preview = p = new_panel(lister)))
		return;
	CheckTimer(p->timer);
	if (lister->host_resize_pending || lister->flags & (LISTERF_BUSY | LISTERF_LOCK))
		return;
	changed = preview_selection_update(lister, &p->selection);
	if (changed < 0)
	{
		schedule(p, 40000);
		return;
	}
	if (changed)
		update_selection(p);
	if (p->dirty || DOPUS_ATOMIC_LOAD(lister->preview_redraw))
		update_layout(lister, p);
	if (poll_sections(p))
		update_layout(lister, p);
	if (!p->dirty && !p->visible)
		return;
	fit_sections(lister, p);
	schedule(p, update_media(p));
	lister_preview_paint(lister, p);
}

void lister_preview_idle(Lister *lister)
{
	preview_panel_idle(lister);
	poll_row_icons(lister);
}

static PreviewSection *section_at(ListerPreview *p, int y)
{
	PreviewSection *s;
	for (s = p->visible; s; s = s->next)
		if (y >= s->top && y < s->bottom)
			return s;
	return NULL;
}

static void seek_to(ListerPreview *p, PreviewSection *s, int x)
{
	int start = preview_seek_x(p), length = preview_image_x(p) + p->image_width - 26 - start;
	long long duration = s->frame.duration_ms;
	if (duration > 0 && length > 0)
	{
		int offset = MIN(length, MAX(0, x - start));
		control(s, s->requested, duration / length * offset + duration % length * offset / length);
	}
}

static void press_section(ListerPreview *p, PreviewSection *s, int x, int y)
{
	PreviewEntry *e = preview_selection_entry(p->selection, s->index);
	int bar = preview_controls_y(p, s);
	if (y >= s->path_y && y < s->path_end && *e->path)
	{
		lister_clip_text(e->path, strlen(e->path));
		return;
	}
	if (!s->host || s->frame.blocked || y < preview_picture_y(p, s) || y > bar + p->line + 6)
		return;
	if (!s->frame.video)
		return;
	if (y >= bar && x >= preview_seek_x(p) && x < preview_image_x(p) + p->image_width - 26)
	{
		p->drag = DRAG_SEEK;
		p->grab = y;
		seek_to(p, s, x);
		return;
	}
	e->paused = s->frame.playing;
	p->preferred = e->paused ? -1 : (int)s->index;
	control(s, !e->paused, -1);
}

static void press_panel(ListerPreview *p, int x, int y)
{
	if (p->compact || (y < p->body && x > p->right - PREVIEW_TAB))
	{
		p->mode = p->compact ? MODE_OPEN : MODE_COLLAPSED;
		p->dirty = TRUE;
	}
	else if (x < p->left + PREVIEW_SPLIT)
		p->drag = DRAG_DIVIDER;
	else if (y >= p->body && x > p->right - PREVIEW_SCROLL && p->range)
	{
		if (y >= p->thumb && y < p->thumb + p->thumb_height)
		{
			p->grab = y - p->thumb;
			p->drag = DRAG_SCROLL;
		}
		else
			scroll_panel(p, p->offset + (y < p->thumb ? -1 : 1) * (p->bottom - p->body));
	}
	else if (y >= p->body)
	{
		PreviewSection *s = section_at(p, y);
		if (s)
			press_section(p, s, x, y);
	}
}

static void move_drag(ListerPreview *p, int x, int y, BOOL end)
{
	int travel = p->bottom - p->body + 1 - p->thumb_height;
	if (p->drag == DRAG_SCROLL && travel > 0)
		scroll_panel(p, p->range * (y - p->body - p->grab) / travel);
	else if (p->drag == DRAG_DIVIDER && end)
	{
		p->wanted = MAX(1, p->right - x + 1);
		p->dirty = TRUE;
	}
	else if (p->drag == DRAG_SEEK && end)
	{
		PreviewSection *s = section_at(p, p->grab);
		if (s)
			seek_to(p, s, x);
	}
}

static BOOL drag_panel(Lister *lister, ListerPreview *p, struct IntuiMessage *msg)
{
	BOOL end = msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTUP;
	if (msg->Class == IDCMP_MOUSEMOVE || end)
		move_drag(p, msg->MouseX, msg->MouseY, end);
	if (end || msg->Class == IDCMP_INACTIVEWINDOW)
	{
		p->drag = DRAG_NONE;
		DOPUS_ATOMIC_AND(lister->window->Flags, ~WFLG_REPORTMOUSE);
	}
	return msg->Class == IDCMP_MOUSEMOVE || msg->Class == IDCMP_MOUSEBUTTONS;
}

static int wheel_steps(struct IntuiMessage *msg)
{
	if (msg->Class == IDCMP_RAWKEY)
	{
		if (msg->Code == RAWKEY_WHEEL_UP)
			return -1;
		if (msg->Code == RAWKEY_WHEEL_DOWN)
			return 1;
	}
	return 0;
}

static BOOL inside_panel(const ListerPreview *p, const Lister *lister, int x, int y)
{
	int bottom = p->compact && !lister->preview_width ? p->body - 1 : p->bottom;
	return x >= p->left && x <= p->right && y >= p->top && y <= bottom;
}

BOOL lister_preview_input(Lister *lister, struct IntuiMessage *msg)
{
	ListerPreview *p = lister->preview;
	int wheel;
	if (!p || !lister_valid_window(lister))
		return FALSE;
	if (p->drag)
		return drag_panel(lister, p, msg);
	if (!inside_panel(p, lister, msg->MouseX, msg->MouseY))
		return FALSE;
	if ((wheel = wheel_steps(msg)))
	{
		scroll_panel(p, p->offset + wheel * 3 * p->line);
		return TRUE;
	}
	if (msg->Class != IDCMP_MOUSEBUTTONS)
		return FALSE;
	// Never open the menu or editor of a file at this height in the list.
	if (msg->Code != SELECTDOWN)
		return msg->Code == MENUDOWN || msg->Code == MIDDLEDOWN;
	press_panel(p, msg->MouseX, msg->MouseY);
	if (p->drag)
		DOPUS_ATOMIC_OR(lister->window->Flags, WFLG_REPORTMOUSE);
	return TRUE;
}
