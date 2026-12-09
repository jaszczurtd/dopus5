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

#include <stdlib.h>

#include "dopus.h"

// Where to break a line of text: the last punctuation at or before index
// from, else the last place where a small letter meets a big one, not at or
// before back_limit. Returns the length of the line (0: no such place); skip
// gets 1 when the break is a space, which the next line leaves out
short TextBreakPoint(char *text, short from, short back_limit, short *skip)
{
	short fit1;

	*skip = 0;

	// See if there's a space not too far away
	for (fit1 = from; fit1 > back_limit; fit1--)
	{
		// Split at punctuation
		if (text[fit1] == ' ' || text[fit1] == '-' || text[fit1] == '.' || text[fit1] == '*' || text[fit1] == '+' ||
			text[fit1] == '&' || text[fit1] == '|' || text[fit1] == '=' || text[fit1] == ',' || text[fit1] == '_')
			break;
	}

	// No split here?
	if (fit1 <= back_limit)
	{
		// Split at big letter/little letter
		for (fit1 = from; fit1 > back_limit; fit1--)
		{
			if (text[fit1] >= 'a' && text[fit1] <= 'z' && text[fit1 + 1] >= 'A' && text[fit1 + 1] <= 'Z')
				break;
		}
	}

	// No place to break
	if (fit1 <= back_limit)
		return 0;

	// Break at this point
	if (text[fit1] == ' ')
	{
		*skip = 1;
		return fit1;
	}
	return fit1 + 1;
}

static const char label_ellipsis[] = "...";

// Keep both ends of a label. Give the suffix extra space for the extension
// when it fits alongside the ellipsis and the first character.
static short text_middle_ellipsis(struct RastPort *rp, char *text, short len, short width, short *start, short *end)
{
	struct TextExtent ex;
	short dots_width = TextLength(rp, label_ellipsis, sizeof(label_ellipsis) - 1);
	short room = width - dots_width;
	short first = 1;
	short suffix_room, max_suffix, suffix_width;
	short extension = len - 1;

#ifdef DOPUS_AXRT
	if (rp->Flags & RPF_UTF8)
		first = UTF8Sequence(text, len);
#endif
	max_suffix = room - TextLength(rp, text, first);
	suffix_room = room / 2;
	while (extension > 0 && text[extension] != '.')
		--extension;
	if (extension > 0 && extension < len - 1)
	{
		short extension_width = TextLength(rp, text + extension, len - extension);
		if (extension_width > suffix_room)
			suffix_room = extension_width;
	}
	if (max_suffix > 0 && suffix_room > max_suffix)
		suffix_room = max_suffix;
	if (suffix_room > room)
		suffix_room = room;
	*end = (suffix_room > 0) ? TextFit(rp, text + len - 1, len, &ex, 0, -1, suffix_room, rp->TxHeight) : 0;
	suffix_width = TextLength(rp, text + len - *end, *end);
	*start = (room > suffix_width) ? TextFit(rp, text, len - *end, &ex, 0, 1, room - suffix_width, rp->TxHeight) : 0;
	return TextLength(rp, text, *start) + dots_width + suffix_width;
}

void TextMultiLine(struct RastPort *rp,
				   char *text,
				   short text_len,
				   short max_width,
				   short max_lines,
				   short flags,
				   struct TextExtent *extent)
{
	short x, startx, y, first = 1;
	short lines_left = max_lines;
#ifdef DOPUS_AXRT
	UWORD rast_flags = rp->Flags;
#endif

	// No text?
	if (!text)
		return;

	// Get length
	if (text_len == -1)
		text_len = strlen(text);
#ifdef DOPUS_AXRT
	if (text_len > 0 && UTF8Multibyte(text, text_len))
		rp->Flags |= RPF_UTF8;
#endif

	// Get current position
	x = rp->cp_x;
	y = rp->cp_y;
	startx = x;

	// No maximum width?
	if (max_width <= rp->Font->tf_XSize)
	{
		struct TextExtent ex;

		// Get extent
		TextExtent(rp, text, text_len, &ex);

		// Center?
		if (flags & TMLF_CENTER)
		{
			// Center horizontally
			x -= ex.te_Width >> 1;

			// Position for text
			if (!(flags & TMLF_EXTENT))
				Move(rp, x, y);
		}

		// User wants extent
		if (extent)
		{
			// Fix rectangle
			ex.te_Extent.MinX = x;
			ex.te_Extent.MinY = y - rp->TxBaseline;
			ex.te_Extent.MaxX = x + ex.te_Width - 1;
			ex.te_Extent.MaxY = ex.te_Extent.MinY + ex.te_Height - 1;

			// Get extent
			*extent = ex;
		}

		// Draw if not just getting extent
		if (!(flags & TMLF_EXTENT))
		{
			Text(rp, text, text_len);
		}

#ifdef DOPUS_AXRT
		rp->Flags = rast_flags;
#endif
		return;
	}

	// Clear extent
	if (extent)
	{
		extent->te_Width = 0;
		extent->te_Height = 0;
		extent->te_Extent.MinX = 0;
		extent->te_Extent.MinY = y - rp->TxBaseline;
	}

	// Go through string
	while (text_len > 0)
	{
		short fit, fit1, skip = 0, tail = 0;
		BOOL shortened;
		struct TextExtent ex;

		// Get amount of the string that will fit
		fit = TextFit(rp, text, text_len, &ex, 0, 1, max_width + (max_lines == 0), rp->TxHeight);
		shortened = lines_left == 1 && fit < text_len;

		if (shortened)
			ex.te_Width = text_middle_ellipsis(rp, text, text_len, max_width, &fit, &tail);
		else if (!fit)
		{
			if (!max_lines)
				break;
#ifdef DOPUS_AXRT
			fit = (rp->Flags & RPF_UTF8) ? UTF8Sequence(text, text_len) : 1;
#else
			fit = 1;
#endif
			ex.te_Width = TextLength(rp, text, fit);
		}

		// Don't split less than 4 characters onto a line
		else if (!max_lines && fit < text_len && text_len - fit < 4)
		{
			// Get full length
			fit = text_len;

			// Get new size
			ex.te_Width = TextLength(rp, text, fit);
		}

		// Did it not all fit?
		else if (fit < text_len)
		{
			short back_limit, search_from = fit + 1;
			BOOL force = (environment->env->desktop_flags & DESKTOPF_FORCE_SPLIT) != 0;

			// Calculate the amount we can go backwards
			back_limit = force ? (fit >> 1) : 0;
			if (max_lines)
				search_from = fit - (text[fit] != ' ');
#ifdef DOPUS_AXRT
			else if (rp->Flags & RPF_UTF8)
				search_from = fit - (text[fit] != ' ');
#endif

			// Get a space?
			if ((fit1 = TextBreakPoint(text, search_from, back_limit, &skip)) > 0)
			{
				// Break at this point
				fit = fit1;

				// Get new size
				ex.te_Width = TextLength(rp, text, fit);
			}

			// Otherwise, don't split?
			else if (!max_lines && !force)
			{
				// Get full width of text
				fit = text_len;
				ex.te_Width = TextLength(rp, text, text_len);
			}
		}

		// Center for text?
		if (flags & TMLF_CENTER)
		{
			x = startx - (ex.te_Width >> 1);
		}

		// Start at left
		else
		{
			x = startx;
		}

		// Draw if not just getting extent
		if (!(flags & TMLF_EXTENT))
		{
			// Draw text
			Move(rp, x, y);
			if (fit)
				Text(rp, text, fit);
			if (shortened)
			{
				Text(rp, label_ellipsis, sizeof(label_ellipsis) - 1);
				if (tail)
					Text(rp, text + text_len - tail, tail);
			}
		}

		// Bump y position
		y += rp->TxHeight;

		// Got user extent?
		if (extent)
		{
			// First time through?
			if (first)
			{
				// Initialise x position
				extent->te_Extent.MinX = x;
				first = 0;
			}

			// Otherwise, check x position
			else if (x < extent->te_Extent.MinX)
				extent->te_Extent.MinX = x;

			// Increment width
			if (ex.te_Width > extent->te_Width)
				extent->te_Width = ex.te_Width;

			// Increment height
			extent->te_Height += rp->TxHeight;
		}

		if (lines_left && --lines_left == 0)
			break;
		text += fit + skip;
		text_len -= fit + skip;
	}

	// Fix extent rectangle
	if (extent)
	{
		extent->te_Extent.MaxX = extent->te_Extent.MinX + extent->te_Width - 1;
		extent->te_Extent.MaxY = extent->te_Extent.MinY + extent->te_Height - 1;
	}
#ifdef DOPUS_AXRT
	rp->Flags = rast_flags;
#endif
}

void TabbedTextOut(struct RastPort *rp, char *string, short len, short tabsize, short tab_origin)
{
	short segment, pos;

	// Calculate tabsize in pixels
	tabsize *= rp->TxWidth;

	// Go through string
	for (pos = 0, segment = 0; pos <= len; pos++)
	{
		// Got a tab, or end of string?
		if (string[pos] == '\t' || string[pos] == 0 || pos == len)
		{
			short offset;

			// Draw this segment
			if (pos > segment)
				Text(rp, string + segment, pos - segment);

			// End of string?
			if (string[pos] != '\t')
				break;

			// Pixel position given?
			if (string[pos + 1] == '\b')
			{
				short col;

				// Get pixel column
				col = atoi(&string[pos + 2]);
				for (pos = pos + 2; string[pos] && string[pos] != '\b'; pos++)
					;

				// Move to this offset
				offset = tab_origin + col;
			}

			// Normal tab
			else
			{
				// Get next tab offset
				offset = rp->cp_x - tab_origin;
				offset += tabsize;
				offset /= tabsize;
				offset *= tabsize;
				offset += tab_origin;
			}

			// In JAM2 mode, fill background
			if (rp->DrawMode == JAM2)
			{
				short fgpen = rp->FgPen, y = rp->cp_y - rp->TxBaseline;
				SetAPen(rp, rp->BgPen);
				RectFill(rp, rp->cp_x, y, offset - 1, y + rp->TxHeight - 1);
				SetAPen(rp, fgpen);
			}

			// Move forward for next tab
			Move(rp, offset, rp->cp_y);

			// Get pointer for next segment
			segment = pos + 1;
		}
	}
}

short TabbedTextExtent(struct RastPort *rp,
					   char *string,
					   short len,
					   short tabsize,
					   short tab_origin,
					   struct TextExtent *extent)
{
	short segment, pos, x;

	// Get starting x-coordinate
	x = rp->cp_x;

	// Calculate tabsize in pixels
	tabsize *= rp->TxWidth;

	// Initialise extent
	if (extent)
	{
		extent->te_Height = rp->TxHeight;
		extent->te_Extent.MinX = x;
		extent->te_Extent.MinY = rp->cp_y - rp->TxBaseline;
		extent->te_Extent.MaxY = extent->te_Extent.MinY + rp->TxHeight - 1;
	}

	// Go through string
	for (pos = 0, segment = 0; pos <= len; pos++)
	{
		// Got a tab, or end of string?
		if (string[pos] == '\t' || string[pos] == 0 || pos == len)
		{
			short offset;

			// Add length of this segment
			if (pos > segment)
				x += TextLength(rp, string + segment, pos - segment);

			// End of string?
			if (string[pos] != '\t')
				break;

			// Pixel position given?
			if (string[pos + 1] == '\b')
			{
				short col;

				// Get pixel column
				col = atoi(&string[pos + 2]);
				for (pos = pos + 2; string[pos] && string[pos] != '\b'; pos++)
					;

				// Move to this offset
				offset = tab_origin + col;
			}

			// Normal tab
			else
			{
				// Get next tab offset
				offset = x - tab_origin;
				offset += tabsize;
				offset /= tabsize;
				offset *= tabsize;
				offset += tab_origin;
			}

			// Add offset for next tab
			x = offset;

			// Get pointer for next segment
			segment = pos + 1;
		}
	}

	// Complete extent
	if (extent)
	{
		extent->te_Extent.MaxX = x - 1;
		extent->te_Width = x - extent->te_Extent.MinX;
	}

	return (short)(x - rp->cp_x);
}
