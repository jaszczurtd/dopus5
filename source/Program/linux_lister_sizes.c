/*

Directory Opus 5
AxRT (Linux) port: the sizes of files that another program is writing

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

While a program writes to a file of the directory shown, the lister looks
at the files in view and changes their sizes and dates in place. It is not
busy meanwhile and draws only the rows that changed. The order of the list
and the date of the directory stay as they are: the read after the last
write sorts the list, and new files are still noticed.

*/

#include "dopus.h"
#include "linux_launch.h"
#include "linux_size_host.h"

// Longest look, in milliseconds: on a network share each file may cost a
// round trip. The next look goes on where this one stopped
#define SIZES_TIME 20

static BOOL sizes_same_second(const struct DateStamp *a, const struct DateStamp *b)
{
	return a->ds_Days == b->ds_Days && a->ds_Minute == b->ds_Minute &&
		   a->ds_Tick / TICKS_PER_SECOND == b->ds_Tick / TICKS_PER_SECOND;
}

// Takes the size and the date of the file at path into its entry; FALSE
// when they are the same
static BOOL sizes_update_entry(DirBuffer *buffer, DirEntry *entry, const char *path)
{
	unsigned long long size;
	long long modified;
	struct DateStamp date;

	if (!sizehost_file(path, &size, &modified))
		return FALSE;
	date_from_host(modified, &date);
	if (entry->de_Size == size && sizes_same_second(&entry->de_Date, &date))
		return FALSE;

	buffer->buf_TotalBytes[0] += size - entry->de_Size;
	if (entry->de_Flags & ENTF_SELECTED)
		buffer->buf_SelectedBytes[0] += size - entry->de_Size;
	entry->de_Size = size;
	entry->de_Date = date;
	date_build_string(&entry->de_Date, entry->de_DateBuf, 1);
	return TRUE;
}

// Makes room for the new size and date of an entry; TRUE when a column
// became wider
static BOOL sizes_widen_columns(Lister *lister, DirEntry *entry)
{
	if (lister == NULL || entry == NULL)
	{
		return FALSE;
	}
	DirBuffer *buffer = lister->cur_buffer;
	short size = buffer->buf_FieldWidth[DISPLAY_SIZE], date = buffer->buf_FieldWidth[DISPLAY_DATE];
	char text[LISTER_DATE_SIZE];

	lister_size_string(
		entry, text, sizeof(text), (environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
	lister_check_max_length(lister, text, &buffer->size_length, DISPLAY_SIZE);
	lister_check_max_length(lister, lister_display_date(entry, text), NULL, DISPLAY_DATE);
	return buffer->buf_FieldWidth[DISPLAY_SIZE] > size || buffer->buf_FieldWidth[DISPLAY_DATE] > date;
}

// Goes through the files in view and draws the rows that changed. With a
// wider column (wider) the caller draws the list. TRUE when any changed
static BOOL sizes_update_view(Lister *lister, DirBuffer *buffer, BOOL *wider)
{
	if (lister == NULL || buffer == NULL)
	{
		return FALSE;
	}
	char path[sizeof(buffer->buf_ExpandedPath) + MAX_FILENAME_LEN + 1];
	const char *dir = linux_buffer_dir(buffer, path);
	size_t len = strlen(dir);
	long long start = sizehost_clock();
	short row, sub, rows = lister_visible_rows(lister), first = lister->host_sizes_row;
	DirEntry *entry;
	BOOL changed = FALSE;

	lister->host_sizes_row = 0;
	if (!len || len >= sizeof(buffer->buf_ExpandedPath) ||
		!(entry = lister_entry_at_line(buffer, buffer->buf_VertOffset, &sub, 0)))
		return FALSE;
	if (dir != path)
		strcpy(path, dir);
	if (path[len - 1] != '/')
		path[len++] = '/';

	for (row = -sub; entry->de_Node.dn_Succ && row < rows;
		 row += lister_entry_lines(entry), entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		if (row < first || entry->de_Node.dn_Type > ENTRY_FILE)
			continue;
		if (sizehost_clock() - start >= SIZES_TIME)
		{
			lister->host_sizes_row = row;
			break;
		}
		stccpy(path + len, entry->de_Node.dn_Name, MAX_FILENAME_LEN);
		HostNameFromAmiga(path + len);
		if (!sizes_update_entry(buffer, entry, path))
			continue;
		changed = TRUE;
		if (wider != NULL)
		{
			if (sizes_widen_columns(lister, entry))
				*wider = TRUE;
			if (!*wider)
				display_entry(entry, lister, row);
		}
		else
		{
			changed = FALSE;
		}
	}
	return changed;
}

// Called from the LISTER PROCESS
void lister_sizes_update(Lister *lister)
{
	if (lister == NULL)
	{
		return;
	}
	DirBuffer *buffer = lister->cur_buffer;
	UQUAD selected;
	BOOL changed = FALSE, wider = FALSE;

	// An edited name is in its entry; and a function may use the buffer:
	// look again at the next interval rather than wait for it here
	if (!lister_valid_window(lister) || (lister->flags & LISTERF_VIEW_ICONS) || lister->edit_type >= 0 ||
		!GetSemaphore(&buffer->semaphore, SEMF_EXCLUSIVE | SEMF_ATTEMPT, 0))
		return;
	selected = buffer->buf_SelectedBytes[0];
	if (!(buffer->flags & DWF_READING))
		changed = sizes_update_view(lister, buffer, &wider);
	// The entries are no longer those of the last read: with no count to
	// match, the next one does not take the directory for unchanged
	if (changed)
		buffer->buf_HostEntries = 0;
	FreeSemaphore(&buffer->semaphore);
	if (!changed)
		return;

	lister_preview_resized(lister, selected);
	if (wider)
		lister_refresh_display(lister, REFRESHF_SLIDERS);
	select_show_info(lister, 0);
}
