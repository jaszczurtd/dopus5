/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

#include "dopus.h"
#include "misc.h"
#ifdef DOPUS_AXRT
	#include <graphics/rpattr.h>
	#include "linux_mime.h"
	#include "linux_file_colours.h"
	#include "linux_trash_view.h"
	#include "linux_xdnd.h"
#endif

#define PEXTRA 8

// Display a directory list
// Called from LISTER PROCESS
// One row down the text view: the next row of the entry, else the first row
// of the next entry (the tail of the list stays)
static void lister_next_line(DirEntry **entry, short *sub, long *index)
{
	if (!(*entry)->de_Node.dn_Succ)
		return;
	if (++*sub >= lister_entry_lines(*entry))
	{
		*entry = (DirEntry *)(*entry)->de_Node.dn_Succ;
		*sub = 0;
		++*index;
	}
}

static void lister_draw_entry(Lister *lister,
							  DirEntry *entry,
							  short x,
							  short y,
							  short offset,
							  short width,
							  short line,
							  short sub,
							  long index);
static void setdispcol(DirEntry *entry, Lister *lister, long index);
#ifdef DOPUS_AXRT
static UBYTE lister_entry_opacity(DirBuffer *buffer, DirEntry *entry);
static void lister_dim_text(Lister *lister, struct RastPort *rp);
#endif
static void builddisplayrow(DirEntry *, char *, size_t, Lister *, DirBuffer *, short, BOOL, short *, char *);
static struct RastPort *lister_row_bitmap(Lister *, short, short);
static BOOL builddisplaystring_prop(DirEntry *, Lister *, short, short, BOOL, short, char *);

// What is left of a column. TextFit() takes a negative width for a huge one
static short lister_text_room(short width, short used)
{
	return width > used ? width - used : 0;
}

#ifdef DOPUS_AXRT
	#include <dopus/lister_spacing.h>

static short lister_icon_space(const struct MimeIconPixels *icon)
{
	return icon ? icon->width + 1 +
					  lister_look_icon_space(lister_icon_spacing_pixels(environment->env->env_icon_spacing))
				: 0;
}

// The space before a name. Folders and files share one icon column, so that
// their names line up
short lister_entry_icon_space(const Lister *lister, const DirEntry *entry)
{
	short width, cell = lister_look_cell_space();

	if (!entry->de_Node.dn_Succ || entry->de_Node.dn_Type == ENTRY_DEVICE)
		return cell;
	if (entry->de_Node.dn_Type >= ENTRY_DIRECTORY ? !lister->folder_icon : !lister->file_icon_size)
		return cell;
	width = lister->folder_icon ? (short)lister->folder_icon->width : lister->file_icon_size;
	return cell + width + 1 + lister_look_icon_space(lister_icon_spacing_pixels(environment->env->env_icon_spacing));
}

// The theme icon of the file's MIME type, by its name; the lister keeps the
// icons of the last types it showed
static const struct MimeIconPixels *lister_file_icon(Lister *lister, const DirEntry *entry)
{
	const char *mime = mime_name_type(entry->de_Node.dn_Name, !(entry->de_Protection & FIBF_EXECUTE));
	short size = lister->file_icon_size, num;
	ListerFileIcon *slot;

	for (num = 0; num < lister->file_icon_count; num++)
		if (lister->file_icons[num].size == size && !strcmp(lister->file_icons[num].mime, mime))
			return lister->file_icons[num].icon;
	if (lister->file_icon_count < LISTER_FILE_ICONS)
		slot = &lister->file_icons[lister->file_icon_count++];
	else
	{
		// Full: the oldest goes
		memmove(lister->file_icons, lister->file_icons + 1, sizeof(lister->file_icons) - sizeof(lister->file_icons[0]));
		slot = &lister->file_icons[LISTER_FILE_ICONS - 1];
	}
	slot->mime = mime;
	slot->size = size;
	slot->icon = mime_list_type_icon(mime, size);
	return slot->icon;
}

// A program's icon is borrowed for this draw only. It has the same
// straight-alpha ARGB bytes as a theme icon.
static const struct MimeIconPixels *lister_name_icon(Lister *lister,
													 const DirEntry *entry,
													 struct MimeIconPixels *program)
{
	if (entry->de_Node.dn_Type >= ENTRY_DIRECTORY)
		return lister->folder_icon;
	short size = lister->file_icon_size;
	if (lister->folder_icon && lister->folder_icon->width < (ULONG)size)
		size = lister->folder_icon->width;
	const UBYTE *pixels = lister_preview_icon(lister, entry, size);
	if (!pixels)
		return lister_file_icon(lister, entry);
	program->argb = (ULONG *)pixels;
	program->width = program->height = size;
	return program;
}

// The icon before the name in a row of the device list: a drive or an
// assign, none for the paths of a multi-path assign below it
static const struct MimeIconPixels *lister_device_icon(const Lister *lister, const DirEntry *entry)
{
	if (entry->de_Node.dn_Type != ENTRY_DEVICE || entry->de_SubType == SUBENTRY_BUFFER)
		return NULL;
	if (entry->de_Size == DLT_DEVICE)
		return lister->drive_icon;
	return entry->de_Size == DLT_DIRECTORY ? lister->assign_icon : NULL;
}

short lister_drive_name_offset(const Lister *lister, const DirEntry *entry, short *tab_origin)
{
	// All rows share the detail columns, and the names of drives and assigns
	// start after their icons
	short drive = lister_icon_space(lister->drive_icon), assign = lister_icon_space(lister->assign_icon);

	*tab_origin = lister_look_cell_space() + (drive > assign ? drive : assign);
	return lister_device_icon(lister, entry) ? *tab_origin : lister_look_cell_space();
}

short lister_name_icon_padding(const Lister *lister, const DirEntry *entry)
{
	short space = lister_entry_icon_space(lister, entry);
	return lister->cur_buffer->buf_FieldWidth[DISPLAY_NAME] >= space + lister->text_area.rast.TxWidth ? space : 0;
}

static BOOL lister_entry_beyond_ascii(DirEntry *entry)
{
	NetworkInfo *network = NULL;

	if (lister_beyond_ascii(entry->de_Node.dn_Name) ||
		lister_beyond_ascii((char *)GetTagData(DE_DisplayString, 0, entry->de_Tags)) ||
		lister_beyond_ascii((char *)GetTagData(DE_Comment, 0, entry->de_Tags)) ||
		lister_beyond_ascii((char *)GetTagData(DE_Filetype, 0, entry->de_Tags)))
		return TRUE;
	if (entry->de_Flags & ENTF_NETWORK)
		network = (NetworkInfo *)GetTagData(DE_NetworkInfo, 0, entry->de_Tags);
	return network && (lister_beyond_ascii(network->owner) || lister_beyond_ascii(network->group));
}

// Icons, extra spaces and UTF-8 names need a row drawn column by column
static BOOL lister_needs_columns(const Lister *lister, DirEntry *entry, char *display_date)
{
	return lister->drive_icon || lister->assign_icon || lister_name_icon_padding(lister, entry) ||
		   lister_look_cell_space() ||
		   (entry->de_Node.dn_Succ && (lister_entry_beyond_ascii(entry) || lister_beyond_ascii(display_date)));
}
#endif

void lister_display_dir(Lister *lister)
{
	short delta = 0, top_line, bottom_line;
	short count;
	short y_pos, visible_rows;
	short draw_width, draw_x_pos, draw_offset;
	short line, sub = 0;
	long index;
	DirBuffer *buffer;
	DirEntry *entry;
	short scroll_x_amount = 0, scroll_y_amount;
	BOOL refresh = 0;

	// If invalid window, return
	if (!lister || !lister_valid_window(lister))
		return;

	// Icon mode or no refresh?
	if (lister->flags & (LISTERF_VIEW_ICONS | LISTERF_NO_REFRESH))
		return;

	// Get current buffer
	buffer = lister->cur_buffer;
	visible_rows = lister_visible_rows(lister);

	// Lock current buffer
	buffer_lock(buffer, FALSE);

	// Redraw the whole display?
	if (buffer->buf_OldVertOffset == -1)
	{
		top_line = 0;
		bottom_line = visible_rows;

		// Update title
		if (lister->more_flags & LISTERF_TITLE)
			lister_show_title(lister, 1);
#ifdef DOPUS_AXRT
		linux_trash_view_bar_show(lister);
#endif
	}

	// Otherwise, do we need to scroll?
	else
	{
		// Calculate scroll distance
		if (!(delta = buffer->buf_VertOffset - buffer->buf_OldVertOffset))
		{
			buffer_unlock(buffer);
			return;
		}

		// Scroll up; new lines appear at the top
		if (delta < 0)
		{
			top_line = 0;
			bottom_line = -delta;
		}

		// Scroll down; new lines appear at the bottom
		else
		{
			// The old partial row must also be drawn at its new height.
			top_line = lister->text_height - delta;
			bottom_line = visible_rows;
		}

		// Scroll more than full page or not at all?
		if (ABS(delta) >= lister->text_height)
		{
			top_line = 0;
			bottom_line = visible_rows;
			delta = 0;
		}
	}

	// Initialise horizontal drawing width and position
	draw_width = lister->text_width;
	draw_x_pos = lister->text_area.rect.MinX;
	draw_offset = 0;

	// Every entry one row: find entry at the top of the window; quicker to
	// start from the bottom?
	if (lister_total_lines(buffer) == buffer->buf_TotalEntries[0])
	{
		index = buffer->buf_VertOffset;
		if (buffer->buf_VertOffset > (buffer->buf_TotalEntries[0] >> 1))
		{
			// Go from bottom
			for (entry = (DirEntry *)buffer->entry_list.mlh_TailPred, count = buffer->buf_TotalEntries[0] - 1;
				 entry->de_Node.dn_Pred && count > buffer->buf_VertOffset;
				 entry = (DirEntry *)entry->de_Node.dn_Pred, count--)
				;
		}
		else
		{
			// Go from top
			for (entry = (DirEntry *)buffer->entry_list.mlh_Head, count = 0;
				 entry->de_Node.dn_Succ && count < buffer->buf_VertOffset;
				 entry = (DirEntry *)entry->de_Node.dn_Succ, count++)
				;
		}
	}

	// Entries of several rows: the entry and its row at the top (buf_VertOffset
	// counts rows); past the end the tail of the list, drawn as empty rows
	else if (!(entry = lister_entry_at_line(buffer, buffer->buf_VertOffset, &sub, &index)))
		entry = (DirEntry *)&buffer->entry_list.mlh_Tail;

	// Scroll horizontally?
	if (buffer->buf_OldHorizOffset != -1)
	{
		short hdelta;

		// Get horizontal delta
		hdelta = buffer->buf_HorizOffset - buffer->buf_OldHorizOffset;

		// See if we actually need to scroll
		if (hdelta != 0 && ABS(hdelta) < lister->text_width)
		{
			// Get amount to scroll
			scroll_x_amount = hdelta;

			// Need to render on the right side of the window?
			if (hdelta > 0)
			{
				draw_x_pos = lister->text_area.rect.MaxX + 1 - scroll_x_amount;
				draw_offset = lister->text_width - hdelta;
			}

			// Store horizontal draw width
			draw_width = ABS(hdelta);

			// Update title
			if (lister->more_flags & LISTERF_TITLE)
				lister_show_title(lister, 1);
		}
	}

	// Get amount to scroll vertically
	scroll_y_amount = delta * lister->row_height;

	// Any scrolling to do?
	if (scroll_x_amount || scroll_y_amount)
	{
		GUI_Element *element;

		// Use full lister display if scrolling vertically
		element = (!scroll_x_amount) ? &lister->list_area : &lister->text_area;

		// Is the window smart refresh?
		if (!(DOPUS_ATOMIC_LOAD(lister->window->Flags) & WFLG_SIMPLE_REFRESH))
		{
			// Scroll display
			ClipBlit(&lister->text_area.rast,
					 element->rect.MinX + ((scroll_x_amount > 0) ? scroll_x_amount : 0),
					 lister->text_area.rect.MinY + ((scroll_y_amount > 0) ? scroll_y_amount : 0),
					 &lister->text_area.rast,
					 element->rect.MinX - ((scroll_x_amount < 0) ? scroll_x_amount : 0),
					 lister->text_area.rect.MinY - ((scroll_y_amount < 0) ? scroll_y_amount : 0),
					 element->box.Width - (ABS(scroll_x_amount)),
					 lister->text_area.box.Height - (ABS(scroll_y_amount)),
					 0xc0);
		}

		// Simple
		else
		{
			// Set correct pen for background fill
			SetBPen(&lister->text_area.rast, lister_colour_pen(lister, ENVCOL_FILES_UNSEL, 1));

			// Scroll display
			ScrollRaster(&lister->text_area.rast,
						 scroll_x_amount,
						 scroll_y_amount,
						 element->rect.MinX,
						 lister->text_area.rect.MinY,
						 element->rect.MaxX,
						 lister->text_area.rect.MaxY);

			// Any damage?
			if (lister->text_area.rast.Layer->Flags & LAYERREFRESH)
			{
				struct Rectangle rect;

				// Get rectangle to show new areas
				rect = element->rect;
				if (scroll_x_amount < 0)
					rect.MaxX = lister->text_area.rect.MinX - (scroll_x_amount + 1);
				else if (scroll_x_amount > 0)
					rect.MinX = lister->text_area.rect.MaxX - (scroll_x_amount - 1);
				else if (scroll_y_amount < 0)
					rect.MaxY = lister->text_area.rect.MinY - (scroll_y_amount + 1);
				else if (scroll_y_amount > 0)
					rect.MinY = lister->text_area.rect.MaxY - (scroll_y_amount - 1);

					// Modify damage list
#ifdef LOCKLAYER_OK
				LockLayer(0, lister->window->WLayer);
#else
				Forbid();
#endif
				DOPUS_DAMAGE_LOCK(lister->window->WLayer);
				OrRectRegion(lister->window->WLayer->DamageList, &rect);
				DOPUS_DAMAGE_UNLOCK(lister->window->WLayer);
#ifdef LOCKLAYER_OK
				UnlockLayer(lister->window->WLayer);
#else
				Permit();
#endif

				// Do system refresh
				BeginRefresh(lister->window);
				refresh = 1;

				// Redraw the whole display
				top_line = 0;
				bottom_line = visible_rows;
				delta = 0;
				draw_width = lister->text_width;
				draw_x_pos = lister->text_area.rect.MinX;
				draw_offset = 0;
			}
		}
	}

	// If we're scrolling down, move to the first entry we actually have to draw
	if (delta > 0)
	{
		for (count = 0; count < top_line && entry->de_Node.dn_Succ; count++)
			lister_next_line(&entry, &sub, &index);
	}

	y_pos = lister->text_area.rect.MinY + lister->text_area.font->tf_Baseline + top_line * lister->row_height;

	// Non-proportional font?
	if (!(lister->more_flags & LISTERF_PROP_FONT))
	{
		// Convert x coordinates to characters
		draw_offset = (draw_offset + buffer->buf_HorizOffset) / lister->text_area.rast.TxWidth;
		draw_width = draw_width / lister->text_area.rast.TxWidth;
	}

	// Go through the lines we need to render
	for (line = top_line; line < bottom_line; line++)
	{
		// Display this row of the entry, then the next row
		lister_draw_entry(lister, entry, draw_x_pos, y_pos, draw_offset, draw_width, line, sub, index);
		lister_next_line(&entry, &sub, &index);

		// Increment y position
		y_pos += lister->row_height;

		// Update keyboard selector
		if (lister->flags & LISTERF_KEY_SELECTION && lister->selector_pos == line)
			show_list_selector(lister, line, 0);
	}

	// Finish system refresh
	if (refresh)
	{
		EndRefresh(lister->window, TRUE);
	}

	// Remember old offsets
	buffer->buf_OldVertOffset = buffer->buf_VertOffset;
	buffer->buf_OldHorizOffset = buffer->buf_HorizOffset;

	// Unlock buffer
	buffer_unlock(buffer);
}

// Display an entry whose first row is at a given position (row of the text
// view; the rows outside the view are left out)
// Called from LISTER PROCESS
void display_entry(DirEntry *entry, Lister *lister, int position)
{
	short width = lister->text_width, offset = 0, sub, lines, visible_rows;
	DirBuffer *buffer = lister->cur_buffer;
	long index = buffer->buf_VertOffset + position;

	// If iconified or in icon view, return
	if (!lister_valid_window(lister) || (lister->flags & LISTERF_VIEW_ICONS))
		return;
	visible_rows = lister_visible_rows(lister);

	// Non-proportional font?
	if (!(lister->more_flags & LISTERF_PROP_FONT))
	{
		// Convert x coordinates to characters
		offset = lister->cur_buffer->buf_HorizOffset / lister->text_area.rast.TxWidth;
		width = width / lister->text_area.rast.TxWidth;
	}

	lines = (entry->de_Node.dn_Succ) ? lister_entry_lines(entry) : 1;
	if (entry->de_Node.dn_Succ && lister_total_lines(buffer) != buffer->buf_TotalEntries[0] &&
		(environment->env->env_flags & ENVF_STRIPED_ROWS))
		lister_entry_at_line(buffer, index, 0, &index);
	for (sub = 0; sub < lines; sub++)
	{
		int row = position + sub;

		if (row < 0 || row >= visible_rows)
			continue;

		// Display entry
		lister_draw_entry(
			lister,
			entry,
			lister->text_area.rect.MinX,
			lister->text_area.rect.MinY + lister->text_area.font->tf_Baseline + (lister->row_height * row),
			offset,
			width,
			row,
			sub,
			index);

		// Update keyboard selector
		if (lister->flags & LISTERF_KEY_SELECTION && lister->selector_pos == row)
			show_list_selector(lister, row, 0);
	}
}

#ifdef DOPUS_AXRT
// The date to show in a row, NULL below the last entry; the one being edited
// there stays as it is
static char *lister_row_date(Lister *lister, DirEntry *entry, short line, char *date)
{
	if (!entry->de_Node.dn_Succ)
		return NULL;
	if (line == lister->cursor_line && lister->edit_type == DISPLAY_DATE)
		return entry->de_DateBuf;
	return lister_display_date(entry, date);
}
#endif

// Draw the display buffer in a whole row, from offset, width characters wide.
// In a very wide lister, or one scrolled far, the buffer ends before the row
static void lister_draw_text(Lister *lister, short offset, short width, short x, short y)
{
	struct RastPort *rp = &lister->text_area.rast;
	short text_top = lister_row_text_top(lister);
	short row_top = y - rp->TxBaseline;
	short row_bottom = row_top + lister->row_height - 1;
	short right = x + width * rp->TxWidth - 1;
	short length = MAXDISPLAYLENGTH - 1 - offset;

	if (width <= 0)
		return;
	length = (length < 0) ? 0 : (length > width) ? width : length;

	Move(rp, x, y + text_top);
	Text(rp, lister->display_buf + offset, length);

	SetAPen(rp, rp->BgPen);
	if (length < width)
		RectFill(rp, x + length * rp->TxWidth, row_top, right, row_bottom);
	if (text_top > 0)
		RectFill(rp, x, row_top, right, row_top + text_top - 1);
	if (row_top + text_top + rp->TxHeight <= row_bottom)
		RectFill(rp, x, row_top + text_top + rp->TxHeight, right, row_bottom);
}

// Draw the text of one row of an entry (sub: the row within the entry)
static void lister_draw_entry(Lister *lister,
							  DirEntry *entry,
							  short x,
							  short y,
							  short offset,
							  short width,
							  short line,
							  short sub,
							  long index)
{
	struct RastPort *rp = &lister->text_area.rast;
	short row_top = y - rp->TxBaseline;
	short row_height = lister->text_area.rect.MaxY - row_top + 1;
	short row_bottom;
	BOOL partial = row_height < lister->row_height;
	short shift = 0, margin = 0;
	BOOL attributes = sub == 0;
	BOOL prop = (lister->more_flags & LISTERF_PROP_FONT) != 0;
	char *display_date = entry->de_Node.dn_Succ ? entry->de_DateBuf : NULL;
#ifdef DOPUS_AXRT
	char date[LISTER_DATE_SIZE];

	if (lister->view_hidden)
		return;
#endif

	if (!partial)
		row_height = lister->row_height;
	row_bottom = row_top + row_height - 1;

	// Set pen colours
	setdispcol(entry, lister, index);

#ifdef DOPUS_AXRT
	if (entry->de_Node.dn_Succ && !(lister->edit_type >= 0 && line - sub == lister->cursor_line))
	{
		// The centre of the entry can fall between rows. Draw that text
		// in both rows and blit only the part visible in each.
		shift = (lister_entry_lines(entry) - 1) * lister->row_height / 2 - sub * lister->row_height;
		attributes = shift + lister_row_text_top(lister) > -rp->TxHeight &&
					 shift + lister_row_text_top(lister) < lister->row_height;
		if (attributes)
			margin = ABS(shift);
	}
	if (attributes)
		display_date = lister_row_date(lister, entry, line, date);
#endif

	// Draw UTF-8 a column at a time so byte offsets cannot split a glyph.
	if (prop
#ifdef DOPUS_AXRT
		|| lister_needs_columns(lister, entry, display_date)
#endif
	)
	{
		short pixel_offset = prop ? lister->cur_buffer->buf_HorizOffset + offset : offset * rp->TxWidth;
		short pixel_width = prop ? width : width * rp->TxWidth;

		// Build string to display
		if (builddisplaystring_prop(entry, lister, line, sub, attributes, shift, display_date))
		{
			ClipBlit(&lister->render_rast,
					 pixel_offset + PEXTRA,
					 margin,
					 &lister->text_area.rast,
					 x,
					 row_top,
					 pixel_width,
					 row_height,
					 0xc0);
		}
	}

	// Non-proportional
	else
	{
		short span[2] = {0, 0};
		struct RastPort *row = 0;

		if (width > 0 && (margin || partial))
			row = lister_row_bitmap(lister, width * rp->TxWidth, margin);

		builddisplayrow(entry,
						lister->display_buf,
						sizeof(lister->display_buf),
						lister,
						lister->cur_buffer,
						sub,
						attributes && (row || shift >= 0),
						row ? span : 0,
						display_date);
		if (row)
		{
			short start = offset;
			short limit = sizeof(lister->display_buf) - 1;
			short end = (offset + width < limit) ? offset + width : limit;
			short cuts[] = {span[0], span[1], end};
			short column;

			for (column = 0; column < 3; column++)
			{
				short stop = (cuts[column] < end) ? cuts[column] : end;

				if (stop > start)
				{
					short baseline = margin + row->TxBaseline + lister_row_text_top(lister) + (column == 1 ? 0 : shift);
					Move(row, PEXTRA + (start - offset) * row->TxWidth, baseline);
					Text(row, lister->display_buf + start, stop - start);
					start = stop;
				}
			}
			ClipBlit(row, PEXTRA, margin, rp, x, row_top, width * rp->TxWidth, row_height, 0xc0);
		}
		else if (!partial)
			lister_draw_text(lister, offset, width, x, y);
		else if (width > 0)
		{
			SetAPen(rp, rp->BgPen);
			RectFill(rp, x, row_top, x + width * rp->TxWidth - 1, row_bottom);
		}
	}

	// Erase edges of lister
	SetAPen(&lister->text_area.rast, lister->text_area.rast.BgPen);
	if (lister->text_area.rect.MinX > lister->list_area.rect.MinX)
		RectFill(
			&lister->text_area.rast, lister->list_area.rect.MinX, row_top, lister->text_area.rect.MinX - 1, row_bottom);
	if (lister->text_area.rect.MaxX < lister->list_area.rect.MaxX)
		RectFill(
			&lister->text_area.rast, lister->text_area.rect.MaxX + 1, row_top, lister->list_area.rect.MaxX, row_bottom);

	// Valid entry?
	if (entry->de_Node.dn_Succ)
	{
		// Entry highlight?
		if (entry->de_Flags & ENTF_HIGHLIGHT)
			entry_highlight(lister, y);

		// Editing line? (the first row of the entry)
		if (line == lister->cursor_line && sub == 0)
		{
			short w, text_top = lister_row_text_top(lister);
			short cursor_height = (row_height - text_top < rp->TxHeight) ? row_height - text_top : rp->TxHeight;

			// Get position of cursor
			x = lister->text_area.rect.MinX + lister->cursor_pos - lister->cur_buffer->buf_HorizOffset;
			y -= lister->text_area.font->tf_Baseline;
			y += text_top;
			w = lister_edit_cursor_width(lister, &lister->text_area.rast);

			// Within display?
			if (cursor_height > 0 && x + lister->text_area.rast.TxWidth - 1 <= lister->text_area.rect.MaxX)
			{
				// Show cursor
#ifdef __AROS__
				struct BitMap *bm;
				struct RastPort rp;

				// Blitting overlapping regions doesn't always work, so we use a dummy RastPort
				if ((bm = AllocBitMap(w, cursor_height, 1, 0, lister->text_area.rast.BitMap)))
				{
					InitRastPort(&rp);
					rp.BitMap = bm;
					ClipBlit(&rp, 0, 0, &lister->text_area.rast, x, y, w, cursor_height, 0x50);
					FreeBitMap(bm);
				}
#else
				ClipBlit(&lister->text_area.rast, x, y, &lister->text_area.rast, x, y, w, cursor_height, 0x50);
#endif
			}
		}
	}
}

// Change pens to the colours needed to display an entry
// Called from the LISTER PROCESS
static void setdispcol(DirEntry *entry, Lister *lister, long index)
{
	short fpen, bpen;

	// Get pen colours
	getdispcol(entry, lister, index, &fpen, &bpen);

	/*
		// Highlighted entry?
		if (lister->last_highlight==entry)
		{
			short temp;

			// Swap the pens
			temp=fpen;
			fpen=bpen;
			bpen=temp;
		}
	*/

	// Under 39, set pens using the fast call
	if (((struct Library *)GfxBase)->lib_Version >= 39)
	{
		SetABPenDrMd(&lister->text_area.rast, fpen, bpen, JAM2);
	}

	// Under 37
	else
	{
		// Have pens changed?
		if (lister->text_area.rast.FgPen != fpen)
			SetAPen(&lister->text_area.rast, fpen);
		if (lister->text_area.rast.BgPen != bpen)
			SetBPen(&lister->text_area.rast, bpen);
	}

#ifdef DOPUS_AXRT
	// Mix the text colour (including Set Colour) with the actual background
	// of this row. The 256 pens of a screen seldom have one free.
	long custom = file_colours_entry(lister->cur_buffer, entry);
	lister->row_opacity = lister_entry_opacity(lister->cur_buffer, entry);

	if ((lister->dim_row = (custom >= 0 || lister->row_opacity < 100) && GUI->screen_pointer))
	{
		ULONG fg[3], bg[3];
		short a;

		GetRGB32(GUI->screen_pointer->ViewPort.ColorMap, fpen, 1, fg);
		GetRGB32(GUI->screen_pointer->ViewPort.ColorMap, bpen, 1, bg);
		for (a = 0; custom >= 0 && a < 3; a++)
			fg[a] = ((custom >> (16 - a * 8)) & 0xff) << 24;
		lister->dim_text[0] = lister->dim_text[1] = 0xff000000;
		for (a = 0; a < 3; a++)
		{
			lister->dim_text[0] |= hidden_mix(fg[a] >> 24, bg[a] >> 24, lister->row_opacity) << (16 - a * 8);
			lister->dim_text[1] |= (bg[a] >> 24) << (16 - a * 8);
		}
	}
	lister_dim_text(lister, &lister->text_area.rast);
#endif

	// Bold set?
	if (lister->text_area.rast.AlgoStyle & FSF_BOLD)
	{
		// Don't need it any more?
		if (!(entry->de_Flags & ENTF_LINK))
			SetSoftStyle(&lister->text_area.rast, 0, FSF_BOLD);
	}

	// Need it?
	else if (entry->de_Flags & ENTF_LINK)
		SetSoftStyle(&lister->text_area.rast, FSF_BOLD, FSF_BOLD);
}

// Get the pens for an entry shown on a display line
void getdispcol(DirEntry *entry, Lister *lister, long index, short *fpen, short *bpen)
{
	short col = ENVCOL_FILES_UNSEL;

	// Valid entry?
	if (entry->de_Node.dn_Succ)
	{
		// Look at entry type
		switch (ENTRYTYPE(entry->de_Node.dn_Type))
		{
		// File
		case ENTRY_FILE:

			// Is file selected?
			if (entry->de_Flags & ENTF_SELECTED)
				col = ENVCOL_FILES_SEL;

			// Device colour?
			else if (entry->de_Flags & ENTF_COLOUR_DEVICE)
				col = ENVCOL_DEVICES;

			// Not selected
			else
				col = ENVCOL_FILES_UNSEL;
			break;

		// Device
		case ENTRY_DEVICE:

			// Selected?
			if (entry->de_Flags & ENTF_SELECTED)
				col = ENVCOL_FILES_SEL;

			// Is entry a device or a volume (ie not an assign)
			else if (entry->de_Size == DLT_DEVICE)
				col = ENVCOL_DEVICES;

			// Assign
			else
				col = ENVCOL_VOLUMES;
			break;

		// Directory
		case ENTRY_DIRECTORY:

			// Selected?
			if (entry->de_Flags & ENTF_SELECTED)
				col = ENVCOL_DIRS_SEL;

			// Assign colour?
			else if (entry->de_Flags & ENTF_COLOUR_ASSIGN)
				col = ENVCOL_VOLUMES;

			// Not selected
			else
				col = ENVCOL_DIRS_UNSEL;
			break;

		// Unknown type
		default:
			*fpen = 1;
			*bpen = 0;
			return;
		}
	}

	// Get pens, custom or configured
	*fpen = lister_colour_pen(lister, col, 0);
	*bpen = lister_colour_pen(lister, col, 1);

	// Unselected files and directories of every other entry of the list use
	// the stripe background (the entry at this row of the view)
	if ((col == ENVCOL_FILES_UNSEL || col == ENVCOL_DIRS_UNSEL) && entry->de_Node.dn_Succ && (index & 1) &&
		(environment->env->env_flags & ENVF_STRIPED_ROWS))
		*bpen = lister_colour_pen(lister, ENVCOL_STRIPE, 1);
}

#ifdef DOPUS_AXRT
// A cut entry stays dim even while selected.
static UBYTE lister_entry_opacity(DirBuffer *buffer, DirEntry *entry)
{
	if (!entry->de_Node.dn_Succ || entry->de_Node.dn_Type == ENTRY_DEVICE)
		return 100;
	if (linux_entry_cut(buffer, entry))
		return 50;
	if ((entry->de_Protection & FIBF_HIDDEN) && !(entry->de_Flags & ENTF_SELECTED))
		return environment_hidden_opacity();
	return 100;
}

// SetAPen() and the like end the direct colours, so restore them afterwards.
static void lister_dim_text(Lister *lister, struct RastPort *rp)
{
	if (lister->dim_row)
		SetRPAttrs(
			rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, lister->dim_text[0], RPTAG_BgColor, lister->dim_text[1], TAG_END);
}
#endif

#ifdef DOPUS_AXRT
// The rows of a name in a name column width pixels wide (a proportional font
// in rp, else characters of rp's width), at most max: start and len (each
// with max items, optional) get the part of the name in each row; returns
// the number of rows. A row breaks where TextBreakPoint() finds a place in
// its second half, else where the column ends; dots: the name goes on past
// the last row, which leaves room for "...". The column keeps a gap of one
// character to the next one
short lister_name_rows(struct RastPort *rp,
					   BOOL prop,
					   short width,
					   char *name,
					   short max,
					   short *start,
					   short *len,
					   BOOL *dots)
{
	short pos = 0, rows = 0, total, room, dots_room, chars;

	*dots = FALSE;
	total = (name) ? strlen(name) : 0;
	if (lister_beyond_ascii(name))
		prop = TRUE;
	room = width - rp->TxWidth;
	chars = (rp->TxWidth > 0) ? room / rp->TxWidth : 0;
	dots_room = (prop) ? TextLength(rp, "...", 3) : 3 * rp->TxWidth;
	if (max < 1)
		max = 1;

	// A column too narrow for a part and "...": one row, as wide as it is
	if (room < dots_room + rp->TxWidth)
	{
		if (start)
			start[0] = 0;
		if (len)
			len[0] = total;
		return 1;
	}

	while (pos < total && rows < max)
	{
		struct TextExtent ex;
		short left = total - pos, fit, cut, skip = 0;

		// What fits in the row
		if (prop)
		{
			// The drawing code uses advance width to decide whether a name
			// wraps. TextFit also counts ink overhang at either end.
			fit = (TextLength(rp, name + pos, left) <= room)
					  ? left
					  : TextFit(rp, name + pos, left, &ex, 0, 1, room, rp->TxHeight);
		}
		else
			fit = (left < chars) ? left : chars;
		if (fit < 1)
			fit = UTF8Char(name + pos, left);

		// The rest fits
		if (fit >= left)
			cut = left;

		// The last row: the part that leaves room for "..."
		else if (rows == max - 1)
		{
			cut = (prop) ? TextFit(rp, name + pos, left, &ex, 0, 1, room - dots_room, rp->TxHeight) : chars - 3;
			if (cut < 0)
				cut = 0;
			*dots = TRUE;
		}

		// A break in the second half of the row, else where the row ends
		else if ((cut = TextBreakPoint(name + pos, fit - 1, fit >> 1, &skip)) <= 0)
			cut = fit;

		if (start)
			start[rows] = pos;
		if (len)
			len[rows] = cut;
		++rows;
		pos += cut + skip;
		if (*dots)
			break;
	}

	// An empty name: one empty row
	if (!rows)
	{
		if (start)
			start[0] = 0;
		if (len)
			len[0] = 0;
		rows = 1;
	}
	return rows;
}
#endif

#ifdef DOPUS_AXRT
// A size in the largest unit of 1024 bytes that keeps it, rounded to tenths,
// below 1024 of that unit, with one decimal place unless it is a whole
// number ("512B", "2.6MB", "2TB")
void lister_size_units(UQUAD bytes, char *buf, size_t size)
{
	static const char units[][3] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
	short unit = 1, len;

	if (bytes < 1024)
	{
		ItoaU64(&bytes, buf, size, 0);
		unit = 0;
	}
	else
	{
		UQUAD num;
		short pre;

		while (unit < 6)
		{
			short shift = 10 * unit;
			UQUAD tenths = (bytes >> shift) * 10 +
						   (((bytes & (((UQUAD)1 << shift) - 1)) * 10 + ((UQUAD)1 << (shift - 1))) >> shift);

			if (tenths < 10240)
				break;
			++unit;
		}

		// DivideToString64() takes a 32-bit divisor
		pre = (10 * unit > 30) ? 10 * unit - 30 : 0;
		num = bytes >> pre;
		DivideToString64(buf, size, &num, (ULONG)1 << (10 * unit - pre), 1, 0);
	}
	len = strlen(buf);
	if ((size_t)len < size)
		stccpy(buf + len, units[unit], size - len);
}
#endif

// The text of a known size in the Size column: string_empty for no bytes,
// else the bytes (sep: thousands separator, 0 for none) or, with sizes in
// units in the Environment (Linux port), the size in KB, MB, GB...
void lister_size_string(DirEntry *entry, char *buf, size_t size, char sep)
{
	if (entry->de_Size == 0)
	{
		stccpy(buf, string_empty, size);
		return;
	}
#ifdef DOPUS_AXRT
	if (environment->env->env_lister_flags & ENVLF_SIZE_UNITS)
	{
		lister_size_units(entry->de_Size, buf, size);
		return;
	}
#endif
#ifdef USE_64BIT
	ItoaU64(&entry->de_Size, buf, size, sep);
#else
	(void)size;
	ItoaU(entry->de_Size, buf, sep);
#endif
}

// Build the string to display an entry of a buffer; sub: the row of the
// entry in the text view (-1: a listing, the name in one row)
// Called from the LISTER process
// One character into the display buffer of builddisplaystring(), none past
// its end: the columns together may be wider than the buffer (long names)
#define DISPLAY_PUT(c)          \
	do                          \
	{                           \
		char put_c = (c);       \
		if (buf_ptr < end_ptr)  \
			*buf_ptr++ = put_c; \
	} while (0)

void builddisplaystring(DirEntry *entry,
						char *display_buf,
						size_t capacity,
						Lister *lister,
						DirBuffer *buffer,
						short sub)
{
	builddisplayrow(entry, display_buf, capacity, lister, buffer, sub, sub <= 0, 0, entry->de_DateBuf);
}

// Position after a tab in a display string, within the display buffer. A column in
// pixels can follow, between two \b; -1 if the second one is missing
static short display_tab_pos(Lister *lister, char **text, short pos)
{
	char *ptr = *text + 1;
	long column;

	// Column position?
	if (*ptr == '\b')
	{
		column = atoi(++ptr) / lister->text_area.rast.TxWidth;
		if (!(ptr = strchr(ptr, '\b')))
			return -1;
		*text = ptr;
	}

	// Advance to next tab
	else
		column = ((pos + LISTER_TABSIZE) / LISTER_TABSIZE) * LISTER_TABSIZE;

	if (column < 0)
		return 0;
	return (column < MAXDISPLAYLENGTH) ? column : MAXDISPLAYLENGTH - 1;
}

static void builddisplayrow(DirEntry *entry,
							char *display_buf,
							size_t capacity,
							Lister *lister,
							DirBuffer *buffer,
							short sub,
							BOOL attributes,
							short *name_span,
							char *display_date)
{
	NetworkInfo *network = 0;
	char size_buf[27];
	register char *buf_ptr, *src_ptr;
	char *end_ptr;
	register short len;
	register short item;

	// If entry is invalid, fill string with spaces
	if (!entry->de_Node.dn_Succ)
	{
		CopyMem(str_space_string, display_buf, MAXDISPLAYLENGTH);
		display_buf[MAXDISPLAYLENGTH - 1] = 0;
		return;
	}

	// Does entry have a custom display string?
	if ((buf_ptr = (char *)GetTagData(DE_DisplayString, 0, entry->de_Tags)))
	{
		char *ptr;
		short pos = 0;

		// Fill with spaces
		CopyMem(str_space_string, display_buf, MAXDISPLAYLENGTH);
		display_buf[MAXDISPLAYLENGTH - 1] = 0;

		// Copy display string
		for (ptr = buf_ptr; *ptr; ptr++)
		{
			// Tab?
			if (*ptr == '\t')
			{
				if ((pos = display_tab_pos(lister, &ptr, pos)) < 0)
					break;
			}

			// Normal character, within the buffer
			else if (pos < MAXDISPLAYLENGTH - 1)
				display_buf[pos++] = *ptr;
		}

		return;
	}

	// See if file has network information
	if (entry->de_Flags & ENTF_NETWORK)
		network = (NetworkInfo *)GetTagData(DE_NetworkInfo, 0, entry->de_Tags);

	// If entry has a known size
	if (entry->de_Node.dn_Type <= ENTRY_FILE || (entry->de_Node.dn_Type >= ENTRY_DIRECTORY && entry->de_Size > 0))
		lister_size_string(entry,
						   size_buf,
						   sizeof(size_buf),
						   (environment->env->settings.date_flags & DATE_1000SEP)
							   ? ((entry->de_Flags & ENTF_FAKE) ? ',' : GUI->decimal_sep)
							   : 0);

	// Otherwise, clear size string
	else
		size_buf[0] = 0;

	// Get pointer to start and end of display buffer
	buf_ptr = display_buf;
	end_ptr = display_buf + capacity - 1;

	// Go through display items
	for (item = 0; item < DISPLAY_LAST; item++)
	{
		short display_item;
		char *column = buf_ptr;

		display_item = buffer->buf_ListFormat.display_pos[item];
		if (display_item < 0 || display_item >= DISPLAY_LAST)
			break;
		if (buf_ptr >= end_ptr)
			break;

		// Look at item type
		switch (display_item)
		{
		// Name
		case DISPLAY_NAME: {
			short name_width = buffer->buf_FieldWidth[DISPLAY_NAME];

			// Get length and pointer to name
			len = name_width / lister->text_area.rast.TxWidth;
			if ((src_ptr = entry->de_Node.dn_Name))
			{
#ifdef DOPUS_AXRT
				// A name longer than its column (lister_fix_horiz_len()):
				// this row's part of it, the last part ending in "..." when
				// the name does not fit in the rows of the entry; the gap to
				// the next column stays
				if (sub < 0)
				{
					short listing_width = strlen(src_ptr) + 1;

					if (len < listing_width)
						len = listing_width;
				}
				else if ((short)strlen(src_ptr) > len - 1 || sub > 0)
				{
					short start[LISTER_NAME_ROWS_MAX], part[LISTER_NAME_ROWS_MAX], rows, keep, row;
					BOOL dots;

					row = (sub < 0) ? 0 : sub;
					rows = lister_name_rows(&lister->text_area.rast,
											FALSE,
											name_width,
											src_ptr,
											lister_entry_lines(entry),
											start,
											part,
											&dots);
					if (row < rows && (rows > 1 || dots))
					{
						keep = part[row];
						src_ptr += start[row];
						while (*src_ptr && keep-- > 0 && len > 0)
						{
							DISPLAY_PUT(*src_ptr++);
							--len;
						}
						if (row == rows - 1 && dots)
						{
							for (keep = 0; keep < 3 && len > 0; keep++, len--)
								DISPLAY_PUT('.');
						}
						src_ptr = "";
					}
					else if (sub > 0)
						src_ptr = "";
				}
#endif
				// Copy name into buffer
				while (*src_ptr && len-- > 0)
					DISPLAY_PUT(*src_ptr++);
			}

			// Pad name with spaces
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;
		}

		// Size
		case DISPLAY_SIZE:

			// Get pointer to size buffer
			if (buffer->size_length > 0)
			{
				short size_len = strlen(size_buf);
				len = buffer->buf_FieldWidth[DISPLAY_SIZE] / lister->text_area.rast.TxWidth;
				src_ptr = size_buf;

				// Pad with spaces
				while (len > size_len + 1 && buf_ptr < end_ptr)
				{
					DISPLAY_PUT(' ');
					--len;
				}

				// Copy size into buffer
				while (*src_ptr && len-- > 0)
					DISPLAY_PUT(*src_ptr++);

				// Add an extra space
				DISPLAY_PUT(' ');
			}
			break;

		// Protection
		case DISPLAY_PROTECT:

			// Get pointer to protection buffer
			src_ptr = ENTRY_ACCESS(entry);
			len = buffer->buf_FieldWidth[DISPLAY_PROTECT] / lister->text_area.rast.TxWidth;

			// Copy protection into buffer. Add a space on the end
			while (*src_ptr && len-- > 1)
				DISPLAY_PUT(*src_ptr++);
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;

		// Date
		case DISPLAY_DATE:

			// Get length and pointer to date buffer
			len = buffer->buf_FieldWidth[DISPLAY_DATE] / lister->text_area.rast.TxWidth;
			src_ptr = display_date;

			// Copy date into buffer
			while (*src_ptr && len-- > 1)
				DISPLAY_PUT(*src_ptr++);

			// Pad date with spaces (including extra space)
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;

		// Comment
		case DISPLAY_COMMENT:

			// Get length of comment to display
			if (buffer->comment_length > 0)
			{
				len = buffer->buf_FieldWidth[DISPLAY_COMMENT] / lister->text_area.rast.TxWidth;

				// Check valid comment pointer
				if ((src_ptr = (char *)GetTagData(DE_Comment, 0, entry->de_Tags)))
				{
					// Copy comment into buffer
					while (*src_ptr && len-- > 1)
						DISPLAY_PUT(*src_ptr++);
				}

				// Pad with spaces
				while (len-- > 0)
					DISPLAY_PUT(' ');
			}
			break;

		// Version
		case DISPLAY_VERSION:

			// Get length of version to display
			if (buffer->version_length > 0)
			{
				VersionInfo *info;

				// Get length
				len = buffer->buf_FieldWidth[DISPLAY_VERSION] / lister->text_area.rast.TxWidth;

				// Fake entry?
				if (entry->de_Flags & ENTF_FAKE)
				{
					// Fake string
					DISPLAY_PUT('1');
					--len;
				}

				// Check we have version info
				else if (entry->de_Flags & ENTF_VERSION &&
						 (info = (VersionInfo *)GetTagData(DE_VersionInfo, 0, entry->de_Tags)))
				{
					char version_buf[40];
					short version_len;

					// Build string
					build_version_string(version_buf, info->vi_Version, info->vi_Revision, info->vi_Days, -1);

					// Get length
					version_len = strlen((src_ptr = version_buf));

					// Pad with spaces on left
					while (len > version_len + 1 && buf_ptr < end_ptr)
					{
						DISPLAY_PUT(' ');
						--len;
					}

					// Copy version into buffer
					while (*src_ptr && len-- > 1)
						DISPLAY_PUT(*src_ptr++);
				}

				// Pad with spaces
				while (len-- > 0)
					DISPLAY_PUT(' ');
			}
			break;

		// Filetype
		case DISPLAY_FILETYPE:

			// Get length of filetype to display
			if (buffer->type_length > 0)
			{
				len = buffer->buf_FieldWidth[DISPLAY_FILETYPE] / lister->text_area.rast.TxWidth;

				// Check valid filetype pointer
				if ((src_ptr = (char *)GetTagData(DE_Filetype, 0, entry->de_Tags)))
				{
					// Copy filetype into buffer
					while (*src_ptr && len-- > 1)
						DISPLAY_PUT(*src_ptr++);
				}

				// Pad with spaces
				while (len-- > 0)
					DISPLAY_PUT(' ');
			}
			break;

		// Owner
		case DISPLAY_OWNER:

			// Get length of owner string to display
			len = buffer->buf_FieldWidth[DISPLAY_OWNER] / lister->text_area.rast.TxWidth;

			// Get owner
			if (network && network->owner[0])
				src_ptr = network->owner;
			else
				src_ptr = string_no_owner;

			// Copy into buffer
			while (*src_ptr && len-- > 0)
				DISPLAY_PUT(*src_ptr++);

			// Pad with spaces
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;

		// Group
		case DISPLAY_GROUP:

			// Get length of group string to display
			len = buffer->buf_FieldWidth[DISPLAY_GROUP] / lister->text_area.rast.TxWidth;

			// Get group
			if (network && network->group[0])
				src_ptr = network->group;
			else
				src_ptr = string_no_group;

			// Copy into buffer
			while (*src_ptr && len-- > 0)
				DISPLAY_PUT(*src_ptr++);

			// Pad with spaces
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;

		// Network protection bits
		case DISPLAY_NETPROT:

			// Length to display
			len = buffer->buf_FieldWidth[DISPLAY_NETPROT] / lister->text_area.rast.TxWidth;

			// Get protection string
			if (network)
				src_ptr = network->net_protbuf;
			else
				src_ptr = "--------";

			// Copy into buffer
			while (*src_ptr && len-- > 0)
				DISPLAY_PUT(*src_ptr++);

			// Pad with spaces
			while (len-- > 0)
				DISPLAY_PUT(' ');
			break;
		}

		if (name_span && display_item == DISPLAY_NAME)
		{
			name_span[0] = column - display_buf;
			name_span[1] = buf_ptr - display_buf;
		}
		else if (!attributes && display_item != DISPLAY_NAME)
			memset(column, ' ', buf_ptr - column);
	}

	// Pad rest of display buffer with spaces
	if (sub >= 0)
		while (buf_ptr < end_ptr)
			DISPLAY_PUT(' ');
	*buf_ptr = 0;
}

// Highlight an entry
void entry_highlight(Lister *lister, short y)
{
	short x, x1, y1, sides = 0;
	struct RastPort *rp = &lister->text_area.rast;

	// Switch to COMPLEMENT
	SetDrMd(rp, COMPLEMENT);

	// Set line pattern
	SetDrPt(rp, 0xaaaa);

	// Get coordinates
	x = lister->text_area.rect.MinX;
	y -= lister->text_area.font->tf_Baseline;
	x1 = lister->text_area.rect.MaxX;
	y1 = y + lister->row_height - 1;
	if (y1 > lister->text_area.rect.MaxY)
		y1 = lister->text_area.rect.MaxY;

	// Do sides?
	if (lister->cur_buffer->buf_HorizOffset == 0)
		sides |= 1;
	if (lister->cur_buffer->buf_HorizLength + lister->cur_buffer->buf_HorizOffset <= lister->text_width)
		sides |= 2;

	// Draw highlight box
	Move(rp, x, y);
	Draw(rp, x1, y);
	if (sides & 2)
		Draw(rp, x1, y1);
	else
		Move(rp, x1, y1);
	Draw(rp, x, y1);
	if (sides & 1)
		Draw(rp, x, y);

	// Restore rastport
	SetDrMd(rp, JAM2);
	SetDrPt(rp, 0xffff);
}

// Read disk name and size and update name display
// Called from the LISTER PROCESS
void lister_update_name(Lister *lister)
{
	DirBuffer *buffer;

	// If iconified, return
	if (!lister_valid_window(lister))
		return;

	// Get buffer
	buffer = lister->cur_buffer;

	// Lock buffer
	buffer_lock(buffer, FALSE);

	// If window is not a device list
	if (buffer->entry_list.mlh_Head == (struct MinNode *)&buffer->entry_list.mlh_Tail ||
		((DirEntry *)buffer->entry_list.mlh_Head)->de_Node.dn_Type != ENTRY_DEVICE)
	{
		D_S(struct InfoData, info)

		// If no path, return immediately
		if (!buffer->buf_Path[0])
		{
			lister_show_name(lister);
			buffer_unlock(buffer);
			return;
		}

		// Get disk info; without it the sizes are 0
		if (!GetDiskInfo(buffer->buf_Path, info))
			memset(info, 0, sizeof(struct InfoData));

		// If the filesystem reports id_NumBlocksUsed > id_NumBlocks
		// (seen on amiberry directory-mounts with inconsistent host
		// stats), clamp used to total so the title bar doesn't display
		// a wrap-around tens-of-terabytes "free" figure.
		{
			ULONG num_blocks = (ULONG)info->id_NumBlocks;
			ULONG used_blocks = (ULONG)info->id_NumBlocksUsed;
			ULONG bytes_per_block = (ULONG)info->id_BytesPerBlock;
			if (used_blocks > num_blocks)
				used_blocks = num_blocks;

#ifdef USE_64BIT
			buffer->buf_TotalDiskSpace = num_blocks;
			buffer->buf_TotalDiskSpace64 = (UQUAD)bytes_per_block * (UQUAD)num_blocks;
			buffer->buf_FreeDiskSpace = num_blocks - used_blocks;
			buffer->buf_FreeDiskSpace64 =
				buffer->buf_TotalDiskSpace64 - ((UQUAD)bytes_per_block * (UQUAD)used_blocks);
#else
			buffer->buf_TotalDiskSpace = UMult32(bytes_per_block, num_blocks);
			buffer->buf_FreeDiskSpace =
				buffer->buf_TotalDiskSpace - UMult32(bytes_per_block, used_blocks);
#endif
		}

		// Is this the RAM disk?
		if (buffer->buf_FreeDiskSpace == 0 && strncmp(buffer->buf_Path, "RAM:", 4) == 0)
		{
			// Free space equals available memory
			buffer->buf_FreeDiskSpace = AvailMem(MEMF_ANY);
			buffer->buf_TotalDiskSpace += buffer->buf_FreeDiskSpace;
#ifdef USE_64BIT
	#warning this is probably not necessary anymore
			buffer->buf_FreeDiskSpace64 = (UQUAD)buffer->buf_FreeDiskSpace;
			buffer->buf_TotalDiskSpace64 += buffer->buf_FreeDiskSpace64;
#endif
		}

		// If disk is write protected, set READONLY flag in directory
		if (info->id_DiskState == ID_WRITE_PROTECTED)
			buffer->flags |= DWF_READONLY;
		else
			buffer->flags &= ~DWF_READONLY;
	}

	// Unlock buffer
	buffer_unlock(buffer);

	// Display name
	lister_show_name(lister);
}

// Refresh the display of a window
// Called from LISTER PROCESS
void lister_refresh_display(Lister *lister, ULONG flags)
{
	DirBuffer *buffer;

	// Colours changed; get the custom pens again
	if (flags & REFRESHF_COLOUR && lister->window)
	{
		lister_init_display_colours(lister);
		if (!(lister->flags & LISTERF_VIEW_ICONS) &&
			lister->row_height != lister_text_row_height(lister, lister->list_area.box.Height))
			flags |= REFRESHF_FULL | REFRESHF_SLIDERS;
	}

	if (lister_dual_one_window(lister))
	{
		lister_dual_refresh_display(lister, flags);
		return;
	}

	// Get current buffer
	buffer = lister->cur_buffer;

	// Resort?
	if (flags & REFRESHF_RESORT)
	{
		lister_resort(lister, 0);
		if (flags & REFRESHF_SORTSEL)
			buffer_sort_selected(lister->cur_buffer);
	}

	// Iconified?
	if (!lister_valid_window(lister))
		return;

	// Field titles enabled? (can't do this on a idcmp_refresh)
	if (environment->env->lister_options & LISTEROPTF_TITLES && !(flags & REFRESHF_REFRESH))
	{
		// User-changed state of field titles?
		if ((lister->cur_buffer->more_flags & DWF_HIDE_TITLE && lister->more_flags & LISTERF_TITLE) ||
			!(lister->cur_buffer->more_flags & DWF_HIDE_TITLE || lister->more_flags & LISTERF_TITLE))
		{
			// Hide title if needed
			if (lister->cur_buffer->more_flags & DWF_HIDE_TITLE)
			{
				DOPUS_ATOMIC_AND(lister->more_flags, ~LISTERF_TITLE);
				flags |= REFRESHF_FULL;
			}

			// Show title
			else if (!(lister->more_flags & LISTERF_HIDE_TITLE))
			{
				DOPUS_ATOMIC_OR(lister->more_flags, LISTERF_TITLE);
				flags |= REFRESHF_FULL;
			}
		}
	}

#ifdef DOPUS_AXRT
	// The buffer shown now has the buttons of the Trash view, or no more
	if (!(flags & REFRESHF_REFRESH) && linux_trash_view_bar_stale(lister))
		flags |= REFRESHF_FULL;
#endif

	// Full refresh?
	if (flags & REFRESHF_FULL)
	{
		// Initialise lister display
		lister_init_display(lister);

		// Erase area
		lister_init_lister_area(lister);
	}

	// Is key selection on?
	if (lister->flags & LISTERF_KEY_SELECTION && !(flags & REFRESHF_REFRESH))
	{
		// Is selector past the bottom of the list?
		if (lister->selector_pos >= lister->text_height ||
			buffer->buf_VertOffset + lister->selector_pos >= lister_total_lines(buffer))
		{
			// Set the new selector position
			set_list_selector(lister, 0xffff);
		}
	}

	// Colour?
	if (flags & REFRESHF_COLOUR)
	{
		// Got gauge?
		if (lister->gauge_gadget)
		{
			// Get new existing pens
			lister_init_colour(lister, ENVCOL_GAUGE, FALSE);

			// Update gauge gadget
			SetGadgetAttrs(lister->gauge_gadget,
						   lister->window,
						   0,
						   DGG_FillPen,
						   lister->lst_Colours[ENVCOL_GAUGE].cr_Pen[0],
						   DGG_FillPenAlert,
						   lister->lst_Colours[ENVCOL_GAUGE].cr_Pen[1],
						   TAG_END);
		}
	}

	// Sliders
	if (flags & REFRESHF_SLIDERS)
	{
		lister_fix_horiz_len(lister);
		lister_update_slider(lister, SLIDER_VERT | SLIDER_HORZ);
	}
	else if (lister->more_flags & LISTERF_NEED_RECALC)
		lister_fix_horiz_len(lister);

	// Not refreshing the sliders
	if (!(flags & REFRESHF_SLIDERS))
	{
		// Check vertical offset
		if (buffer->buf_VertOffset + lister->text_height > lister_total_lines(buffer))
			buffer->buf_VertOffset = lister_total_lines(buffer) - lister->text_height;
		if (buffer->buf_VertOffset < 0)
			buffer->buf_VertOffset = 0;

		// Check horizontal offset
		if (buffer->buf_HorizOffset > buffer->buf_HorizLength - lister->text_width)
			buffer->buf_HorizOffset = buffer->buf_HorizLength - lister->text_width;
		if (buffer->buf_HorizOffset < 0)
			buffer->buf_HorizOffset = 0;
	}

	// Disk name
	if (flags & REFRESHF_UPDATE_NAME)
		lister_refresh_name(lister);
	else if (flags & REFRESHF_NAME)
		lister_show_name(lister);

	// Path field?
	if (flags & REFRESHF_PATH)
		lister_update_pathfield(lister);

	// Status
	if (flags & REFRESHF_STATUS)
		lister_show_status(lister);

	// Icon mode?
	if (lister->flags & LISTERF_VIEW_ICONS)
	{
		// Allowed to do icons?
		if (!(flags & REFRESHF_NO_ICONS))
		{
			// Clear icon display?
			if (flags & REFRESHF_CLEAR_ICONS)
				backdrop_show_objects(lister->backdrop_info, BDSF_CLEAR_ONLY);

			// Refresh icons?
			else if (flags & REFRESHF_ICONS)
			{
				ULONG draw = BDSF_RECALC;
#ifdef DOPUS_AXRT
				// lister_init_lister_area() skips icon view. A full redraw
				// must blend hidden labels against the original background.
				if (flags & REFRESHF_FULL)
					draw |= BDSF_CLEAR;
#endif
				backdrop_show_objects(lister->backdrop_info, draw);
			}
		}
	}

	// Refresh files
	else
	{
		buffer->buf_OldVertOffset = -1;
		buffer->buf_OldHorizOffset = -1;
		lister_display_dir(lister);
	}
}

// Update a disk name and size
// Called from the LISTER PROCESS
void lister_refresh_name(Lister *lister)
{
	// Is volume available?
	if (VolumePresent(lister->cur_buffer))
	{
		// Update size information
		lister_update_name(lister);
		return;
	}

	// Otherwise, just redraw stored name
	lister_show_name(lister);
}

// Prepare a bitmap with room above and below the row for shifted text.
static struct RastPort *lister_row_bitmap(Lister *lister, short width, short margin)
{
	struct RastPort *rp = &lister->render_rast;
	short height = lister->row_height + 2 * margin + 2;

	if (!lister->render_bitmap || lister->render_bitmap_width < width ||
		GetBitMapAttr(lister->render_bitmap, BMA_HEIGHT) < height)
	{
		WaitBlit();
		DisposeBitMap(lister->render_bitmap);
		if (!(lister->render_bitmap = NewBitMap(
				  width + 16, height, lister->window->RPort->BitMap->Depth, 0, lister->window->RPort->BitMap)))
			return 0;

		lister->render_bitmap_width = width;
		CopyMem((char *)&lister->text_area.rast, (char *)rp, sizeof(struct RastPort));
		rp->BitMap = lister->render_bitmap;
		rp->Layer = 0;
		SetDrMd(rp, JAM2);
	}

#ifdef DOPUS_AXRT
	if (rp->Font != lister->text_area.rast.Font)
		SetFont(rp, lister->text_area.rast.Font);
#endif

	SetAPen(rp, lister->text_area.rast.BgPen);
	RectFill(rp, PEXTRA, margin, PEXTRA + width - 1, margin + lister->row_height - 1);

	if (((struct Library *)GfxBase)->lib_Version >= 39)
		SetABPenDrMd(rp, lister->text_area.rast.FgPen, lister->text_area.rast.BgPen, JAM2);
	else
	{
		SetAPen(rp, lister->text_area.rast.FgPen);
		SetBPen(rp, lister->text_area.rast.BgPen);
	}
#ifdef DOPUS_AXRT
	lister_dim_text(lister, rp);
#endif
	SetSoftStyle(rp, lister->text_area.rast.AlgoStyle & FSF_BOLD, FSF_BOLD);
	return rp;
}

#ifdef DOPUS_AXRT
// Scale alpha in a copy of the icon. WritePixelArrayAlpha() of AxRT
// ignores its global alpha.
static void lister_draw_name_icon(Lister *lister,
								  struct RastPort *rp,
								  const struct MimeIconPixels *icon,
								  short x,
								  short y)
{
	short row = lister->row_height;
	short height = icon->height < row ? icon->height : row;
	ULONG *argb = icon->argb, count = icon->width * icon->height, a;
	ULONG opacity = lister->row_opacity;

	if (opacity < 100)
	{
		if (lister->dim_icon_size < count)
		{
			FreeVec(lister->dim_icon);
			lister->dim_icon_size = (lister->dim_icon = AllocVec(count * sizeof(ULONG), MEMF_ANY)) ? count : 0;
		}
		if (lister->dim_icon)
		{
			// Pixels are A, R, G, B in memory order: the alpha is each first byte
			UBYTE *alpha = (UBYTE *)lister->dim_icon;

			CopyMem(icon->argb, lister->dim_icon, count * sizeof(ULONG));
			for (a = 0; a < count; a++, alpha += sizeof(ULONG))
				*alpha = (*alpha * opacity + 50) / 100;
			argb = lister->dim_icon;
		}
	}

	SetDrMd(rp, JAM1);
	WritePixelArrayAlpha(
		argb, 0, 0, icon->width * sizeof(ULONG), rp, x + 1, y + (row - height) / 2, icon->width, height, 0xffffffff);
	SetDrMd(rp, JAM2);
}
#endif

// Build a row using a proportional font. Attributes may share two rows.
// The size of an entry as the Size column shows it; empty when it is not known
void lister_entry_size(DirEntry *entry, char *buf, size_t size)
{
	if (entry->de_Node.dn_Type <= ENTRY_FILE || (entry->de_Node.dn_Type >= ENTRY_DIRECTORY && entry->de_Size > 0))
		lister_size_string(
			entry, buf, size, (environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
	else
		buf[0] = 0;
}

// The owner, group or network protection of an entry, as its column shows it
static char *lister_network_field(DirEntry *entry, short num)
{
	NetworkInfo *network =
		(entry->de_Flags & ENTF_NETWORK) ? (NetworkInfo *)GetTagData(DE_NetworkInfo, 0, entry->de_Tags) : 0;

	if (num == DISPLAY_OWNER)
		return (network && network->owner[0]) ? network->owner : string_no_owner;
	if (num == DISPLAY_GROUP)
		return (network && network->group[0]) ? network->group : string_no_group;
	return (network) ? network->net_protbuf : "--------";
}

// The version of an entry in version_buf, 0 without one
static char *lister_version_field(DirEntry *entry, char *version_buf)
{
	VersionInfo *info =
		(entry->de_Flags & ENTF_VERSION) ? (VersionInfo *)GetTagData(DE_VersionInfo, 0, entry->de_Tags) : 0;

	if (!info)
		return 0;
	build_version_string(version_buf, info->vi_Version, info->vi_Revision, info->vi_Days, -1);
	return version_buf;
}

// The text of a column of an entry other than its name, 0 for none. size_buf
// is its size (lister_entry_size()), version_buf room for its version (40
// bytes); *right is set for a text that is right justified
char *lister_entry_field(DirEntry *entry, short num, char *display_date, char *size_buf, char *version_buf, BOOL *right)
{
	char *text = 0;

	switch (num)
	{
	case DISPLAY_SIZE:
		text = size_buf;
		break;

	case DISPLAY_PROTECT:
		text = ENTRY_ACCESS(entry);
		break;

	case DISPLAY_DATE:
		text = display_date;
		break;

	case DISPLAY_COMMENT:
		text = (char *)GetTagData(DE_Comment, 0, entry->de_Tags);
		break;

	case DISPLAY_VERSION:
		text = lister_version_field(entry, version_buf);
		break;

	case DISPLAY_FILETYPE:
		text = (char *)GetTagData(DE_Filetype, 0, entry->de_Tags);
		break;

	case DISPLAY_OWNER:
	case DISPLAY_GROUP:
	case DISPLAY_NETPROT:
		text = lister_network_field(entry, num);
		break;
	}
	*right =
		(num == DISPLAY_SIZE || num == DISPLAY_PROTECT || num == DISPLAY_NETPROT || (num == DISPLAY_VERSION && text));
	return text;
}

static BOOL builddisplaystring_prop(DirEntry *entry,
									Lister *lister,
									short line,
									short sub,
									BOOL attributes,
									short shift,
									char *display_date)
{
	char size_buf[20], version_buf[40], *src_ptr;
	register short pos;
	register short item;
	DirBuffer *buffer = lister->cur_buffer;
	struct RastPort *rp;
	short width, margin = attributes ? ABS(shift) : 0;

	width = (buffer->buf_HorizLength > lister->window->Width) ? buffer->buf_HorizLength : lister->window->Width;
	if (!(rp = lister_row_bitmap(lister, width, margin)))
		return FALSE;

	// If entry is invalid, return empty bitmap
	if (!entry->de_Node.dn_Succ)
		return TRUE;

	// Does entry have a custom display string? (one row)
	if ((src_ptr = (char *)GetTagData(DE_DisplayString, 0, entry->de_Tags)))
	{
		short name_offset = 0, tab_origin = 0;

		if (sub > 0)
			return TRUE;
		// Draw display string
#ifdef DOPUS_AXRT
		name_offset = lister_drive_name_offset(lister, entry, &tab_origin);
		if (name_offset > lister_look_cell_space())
			lister_draw_name_icon(
				lister, rp, lister_device_icon(lister, entry), PEXTRA + lister_look_cell_space(), margin);
#endif
		Move(rp, PEXTRA + name_offset, margin + rp->TxBaseline + lister_row_text_top(lister));
		TabbedTextOut(rp, src_ptr, strlen(src_ptr), LISTER_TABSIZE, PEXTRA + tab_origin);
#ifdef DOPUS_AXRT
		// The row of a section of the Trash view: a rule to the end of the row
		if (TRASH_VIEW_SECTION(buffer, entry) && rp->cp_x + 2 * rp->TxWidth < PEXTRA + width)
			RectFill(rp,
					 rp->cp_x + rp->TxWidth,
					 margin + lister->row_height / 2,
					 PEXTRA + width - 1 - rp->TxWidth,
					 margin + lister->row_height / 2);
#endif
		return TRUE;
	}

	lister_entry_size(entry, size_buf, sizeof(size_buf));

	// Get pointer to start position
	pos = PEXTRA;

	// Go through display items
	for (item = 0; item < DISPLAY_LAST; item++)
	{
		BOOL right = 0;
		short split = 0, num, baseline;
		short field_width, text_x = pos;

		// Clear pointer
		src_ptr = 0;

		// Cache item type
		num = buffer->buf_ListFormat.display_pos[item];
		if (num < 0 || num >= DISPLAY_LAST)
			break;
		field_width = buffer->buf_FieldWidth[num];

		// Look at item type
		switch (num)
		{
		// Name
		case DISPLAY_NAME:
			src_ptr = entry->de_Node.dn_Name;
#ifdef DOPUS_AXRT
			{
				short padding = lister_name_icon_padding(lister, entry);
				struct MimeIconPixels program;
				const struct MimeIconPixels *icon = NULL;

				if (padding > lister_look_cell_space() && sub == 0)
					icon = lister_name_icon(lister, entry, &program);
				if (icon)
					lister_draw_name_icon(lister, rp, icon, pos + lister_look_cell_space(), margin);
				text_x += padding;
				field_width -= padding;
			}
#endif
			break;

		default:
			src_ptr = lister_entry_field(entry, num, display_date, size_buf, version_buf, &right);
			split = (num == DISPLAY_DATE && display_date == entry->de_DateBuf);
			text_x += lister_look_cell_space();
			field_width = lister_text_room(field_width, lister_look_cell_space());
			break;
		}

		baseline = margin + rp->TxBaseline + lister_row_text_top(lister) + (num == DISPLAY_NAME ? 0 : shift);
		if (!attributes && num != DISPLAY_NAME)
			src_ptr = 0;

		// Display string
		if (src_ptr && *src_ptr)
		{
			short tlen, used = 0;
			struct TextExtent ex;

			// Editing line?
			if (line == lister->cursor_line)
			{
				// Is this item being edited?
				if ((buffer->buf_ListFormat.display_pos[item]) == lister->edit_type)
				{
					// No right justification or splitting
					split = 0;
					right = 0;
				}
			}

			// Split into columns
			if (split)
			{
				short len, tlen;

				// Get length of first column
				for (len = 0; src_ptr[len]; len++)
					if (src_ptr[len] == ' ')
						break;

				// Get length we can display
				tlen = len;
				if (buffer->buf_CustomWidthFlags & (1 << num))
				{
					tlen = TextFit(rp, src_ptr, tlen, &ex, 0, 1, field_width, rp->TxHeight);
					used = ex.te_Width;
				}

				// Draw left column
				Move(rp, text_x, baseline);
				Text(rp, src_ptr, tlen);

				// Bump pointer
				src_ptr += len;
				while (*src_ptr == ' ')
					++src_ptr;

				// Right-justify second column
				right = 1;
			}

			// Get string length
			tlen = strlen(src_ptr);
#ifdef DOPUS_AXRT
			// A name longer than its column (lister_fix_horiz_len()): this
			// row's part of it, the last part ending in "..." when the name
			// does not fit in the rows of the entry; the gap to the next
			// column stays. Not while the name is being edited
			if (num == DISPLAY_NAME && !(line == lister->cursor_line && lister->edit_type == DISPLAY_NAME) &&
				(sub > 0 || TextLength(rp, src_ptr, tlen) > field_width - rp->TxWidth))
			{
				short start[LISTER_NAME_ROWS_MAX], part[LISTER_NAME_ROWS_MAX], rows;
				BOOL dots;

				rows = lister_name_rows(rp, TRUE, field_width, src_ptr, lister_entry_lines(entry), start, part, &dots);
				if (sub < rows && (rows > 1 || dots))
				{
					Move(rp, text_x, baseline);
					if (part[sub] > 0)
						Text(rp, src_ptr + start[sub], part[sub]);
					if (sub == rows - 1 && dots)
						Text(rp, "...", 3);
					tlen = 0;
				}
				else if (sub > 0)
					tlen = 0;
				else
					tlen = TextFit(rp, src_ptr, tlen, &ex, 0, 1, field_width, rp->TxHeight);
			}
			else if (sub > 0 && num == DISPLAY_NAME)
				tlen = 0;
			else
#endif
				if (buffer->buf_CustomWidthFlags & (1 << num))
			{
				if (right)
					used += rp->TxWidth;
				tlen = TextFit(rp, src_ptr, tlen, &ex, 0, 1, lister_text_room(field_width, used), rp->TxHeight);
			}

			// Text to display?
			if (tlen > 0)
			{
				// Right justified?
				if (right)
				{
					short x =
						pos + lister->cur_buffer->buf_FieldWidth[num] - rp->TxWidth - TextLength(rp, src_ptr, tlen);

					// Right justify position
					Move(rp, (x < 0) ? 0 : x, baseline);
				}

				// Left justified
				else
				{
					// Set position
					Move(rp, text_x, baseline);
				}

				// Draw text
				Text(rp, src_ptr, tlen);
			}
		}

		// Increment position
		if ((pos += lister->cur_buffer->buf_FieldWidth[num]) >= width + PEXTRA)
			break;
	}

	return TRUE;
}
