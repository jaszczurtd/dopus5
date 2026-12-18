/*
 * Directory Opus 5
 * AxRT (Linux) port. Bridge ASL file and drawer requests to the GTK helper.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the AROS Public License version 1.1.
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_filechooser.h"
#include "../Library/linux_dialog_host.h"
#include <dopus/linux_frames.h>
#include "../Library/linux_filechooser_protocol.h"
#include <dopus/linux_filechooser.h>
#include <dopus/path_size.h>

#define CHOOSER_MAX_SELECTION 32767
#define CHOOSER_START_PATH CHOOSER_PATH_BYTES

struct Selection
{
	char *drawer;
	char **files;
	unsigned int count, capacity;
};

struct ChooserBuffers
{
	char program[CHOOSER_START_PATH], folder[CHOOSER_START_PATH], initial[CHOOSER_START_PATH];
	char path[CHOOSER_PATH_BYTES];
	char pattern[CHOOSER_PATTERN_BYTES], compiled[CHOOSER_PATTERN_BYTES * 2 + 3];
};

static void free_selection(struct Selection *selection)
{
	unsigned int index;

	for (index = 0; index < selection->count; index++)
		FreeVec(selection->files[index]);
	FreeVec(selection->files);
	FreeVec(selection->drawer);
}

static char *selection_copy_string(const char *text)
{
	char *copy = AllocVec(strlen(text) + 1, 0);

	if (copy)
		strcpy(copy, text);
	return copy;
}

// A Linux name as AmigaDOS reads it (each ':' as U+F03A)
static char *selection_copy_name(const char *name)
{
	size_t size = HostNameAmigaLength(name) + 1;
	char *copy = AllocVec(size, 0);

	if (copy)
		HostNameToAmiga(copy, size, name);
	return copy;
}

static BOOL add_path(struct Selection *selection, char *path, const struct DialogChooser *choice)
{
	char drawer[DOPUS_PATH_SIZE];
	char *file = NULL;
	BOOL folder = choice->mode == DIALOG_CHOOSER_FOLDER;

	if (!chooser_path_fits(path, choice->path_capacity, folder) || (selection->drawer && !choice->multiple) ||
		selection->count == CHOOSER_MAX_SELECTION)
		return FALSE;

	if (!folder)
	{
		file = strrchr(path, '/') + 1;
		if (!*file)
			return FALSE;
		file[-1] = 0;
	}
	if (!linux_root_path(drawer, sizeof(drawer), path[0] ? path : "/"))
		return FALSE;
	if (!selection->drawer)
		selection->drawer = selection_copy_string(drawer);
	if (!selection->drawer || strcmp(drawer, selection->drawer))
		return FALSE;
	if (!file)
		return TRUE;
	if (selection->count == selection->capacity)
	{
		unsigned int capacity = selection->capacity ? selection->capacity * 2 : 8;
		char **files = AllocVec(capacity * sizeof(*files), 0);

		if (!files)
			return FALSE;
		if (selection->count)
			memcpy(files, selection->files, selection->count * sizeof(*files));
		FreeVec(selection->files);
		selection->files = files;
		selection->capacity = capacity;
	}
	if (!(selection->files[selection->count] = selection_copy_name(file)))
		return FALSE;
	selection->count++;
	return TRUE;
}

static BOOL chooser_pattern(struct ChooserBuffers *buffers, const char *pattern)
{
	char parsed[sizeof(buffers->compiled)] = {0};

	if (strlen(pattern) >= sizeof(buffers->pattern) ||
		(*pattern && ParsePatternNoCase((STRPTR)pattern, parsed, sizeof(parsed)) < 0))
		return FALSE;
	strcpy(buffers->pattern, pattern);
	strcpy(buffers->compiled, parsed);
	return TRUE;
}

// Does the Linux name match the patterns (AmigaDOS text, each ':' as U+F03A)?
static BOOL chooser_matches(const struct AxrtFileChooser *request,
							const struct ChooserBuffers *buffers,
							const char *host)
{
	char *name = selection_copy_name(host);
	BOOL match = name && (!buffers->compiled[0] || MatchPatternNoCase((STRPTR)buffers->compiled, name)) &&
				 (!request->accept_pattern || MatchPatternNoCase((STRPTR)request->accept_pattern, name)) &&
				 (!request->reject_pattern || !MatchPatternNoCase((STRPTR)request->reject_pattern, name));

	FreeVec(name);
	return match;
}

static BOOL chooser_paths(const struct AxrtFileChooser *request, char *program, char *folder, char *initial)
{
	struct Process *proc = (struct Process *)FindTask(NULL);
	struct Window *saved = proc->pr_WindowPtr;
	BOOL have_helper, have_folder;
	BPTR lock;

	proc->pr_WindowPtr = (struct Window *)-1;
	have_helper = linux_host_path("DOpus5:dopus-dialog", program, CHOOSER_START_PATH);
	have_folder = linux_host_path(request->drawer ? request->drawer : "", folder, CHOOSER_START_PATH);
	if (!have_folder)
	{
		// A real AmigaDOS drawer with no host path still needs ASL.
		if (request->drawer && (lock = Lock((STRPTR)request->drawer, ACCESS_READ)))
			UnLock(lock);
		else
			have_folder = linux_host_path("", folder, CHOOSER_START_PATH);
	}
	proc->pr_WindowPtr = saved;
	if (!have_helper || !have_folder)
		return FALSE;

	*initial = 0;
	if (request->file && request->file[0] && !strchr(request->file, ':') &&
		strlen(folder) + strlen(request->file) + 2 <= CHOOSER_START_PATH)
	{
		strcpy(initial, folder);
		if (initial[strlen(initial) - 1] != '/')
			strcat(initial, "/");
		HostNameFromAmiga(strcat(initial, request->file) + strlen(folder));
	}
	return TRUE;
}

int session_filechooser(const struct AxrtFileChooser *request)
{
	struct ChooserBuffers *buffers;
	struct Selection selection = {0};
	struct DialogChooser choice = {0};
	DialogHost *dialog;
	unsigned int startup_polls = 0;
	BOOL shown = FALSE, valid = TRUE, edited = FALSE;
	int value, result = -1;

	if (session_asl_quitting())
		return 0;
	if (!(buffers = AllocVec(sizeof(*buffers), MEMF_CLEAR)))
		return -1;
	if (!chooser_paths(request, buffers->program, buffers->folder, buffers->initial))
		goto done;
	if (request->pattern)
		chooser_pattern(buffers, request->pattern);
	choice.title = request->title;
	choice.okay = request->okay;
	choice.cancel = request->cancel;
	choice.folder = buffers->folder;
	choice.initial = buffers->initial;
	choice.pattern = buffers->pattern;
	choice.parent = (IPTR)request->window;
	choice.latin2 = linux_fonts_on();
	choice.mode = (request->flags2 & FRF_DRAWERSONLY)  ? DIALOG_CHOOSER_FOLDER
				  : (request->flags1 & FRF_DOSAVEMODE) ? DIALOG_CHOOSER_SAVE
													   : DIALOG_CHOOSER_OPEN;
	choice.multiple = choice.mode == DIALOG_CHOOSER_OPEN && (request->flags1 & FRF_DOMULTISELECT);
	choice.reject_icons = !!(request->flags2 & FRF_REJECTICONS);
	choice.editable = !!(request->flags1 & FRF_DOPATTERNS);
	choice.filter = choice.editable || request->accept_pattern || request->reject_pattern;
	choice.path_capacity = request->path_capacity <= DOPUS_PATH_SIZE ? request->path_capacity : DOPUS_PATH_SIZE;
	if (!(dialog = dialoghost_choose(buffers->program, &choice)))
		goto done;

	while (!session_asl_quitting())
	{
		int event = dialoghost_read(dialog, 50, &value, buffers->path, sizeof(buffers->path));

		if (event == DIALOGHOST_SHOWN)
			shown = TRUE;
		else if (event == DIALOGHOST_PATH && shown && valid)
		{
			char *basename = strrchr(buffers->path, '/');

			valid = basename &&
					(choice.mode == DIALOG_CHOOSER_FOLDER || chooser_matches(request, buffers, basename + 1)) &&
					add_path(&selection, buffers->path, &choice);
		}
		else if (event == DIALOGHOST_PATTERN)
		{
			BOOL accepted = choice.editable && chooser_pattern(buffers, buffers->path);

			edited |= accepted;
			dialoghost_filter_reply(dialog, accepted);
		}
		else if (event == DIALOGHOST_MATCH)
			dialoghost_filter_reply(dialog, chooser_matches(request, buffers, buffers->path));
		else if (event == DIALOGHOST_BUTTON && shown)
		{
			unsigned int count = choice.mode == DIALOG_CHOOSER_FOLDER ? 1 : selection.count;

			if (valid && selection.drawer && count && count == (unsigned int)value && !session_asl_quitting())
				result = request->select(request->context,
										 selection.drawer,
										 (const char *const *)selection.files,
										 selection.count,
										 edited ? buffers->pattern : NULL);
			break;
		}
		else if (event == DIALOGHOST_GONE || event == DIALOGHOST_CODE || (!shown && ++startup_polls >= 100))
			break;
	}
	dialoghost_stop(dialog);
	free_selection(&selection);
done:
	FreeVec(buffers);
	return result < 0 && (shown || session_asl_quitting()) ? 0 : result;
}
