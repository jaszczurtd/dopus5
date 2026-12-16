/*
Directory Opus 5
AxRT (Linux) port: colours of files and folders
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#include "dopus.h"
#include "linux_form.h"
#include "linux_launch.h"
#include "linux_file_colours.h"
#include "linux_file_colours_host.h"

#define COLOURS_DIR "DOpus5:System"
#define COLOURS_FILE "file-colours"
// Set Colour starts with this colour for an entry without one, until a
// colour is chosen
#define COLOURS_FIRST 0xcc0000

static struct SignalSemaphore colours_lock;
static ColourTable *colours;
static char *colours_file;
static long colours_last = COLOURS_FIRST;
static Cfg_Function *colours_set_function, *colours_clear_function;

void file_colours_init(void)
{
	char *path;

	InitSemaphore(&colours_lock);
	colours_set_function = new_default_function("FileColour", global_memory_pool);
	colours_clear_function = new_default_function("FileColour CLEAR", global_memory_pool);
	if (!(path = AllocVec(DOPUS_PATH_SIZE, 0)))
		return;
	if (linux_host_path(COLOURS_DIR, path, DOPUS_PATH_SIZE - sizeof(COLOURS_FILE) - 1) && (colours = colourhost_new()))
	{
		strcat(path, "/" COLOURS_FILE);
		colours_file = path;
		colourhost_load(colours, colours_file);
	}
	else
		FreeVec(path);
}

void file_colours_cleanup(void)
{
	colourhost_free(colours);
	colours = 0;
	FreeVec(colours_file);
	colours_file = 0;
}

// Writes the table after a change (the table is locked)
static void colours_save(void)
{
	if (!colourhost_save(colours, colours_file))
		D(bug("file colours: %s not written\n", colours_file));
}

// Are there colours at all? (a quick test without a host path)
static BOOL colours_any(void)
{
	BOOL any;

	if (!colours)
		return FALSE;
	ObtainSemaphoreShared(&colours_lock);
	any = colourhost_count(colours) > 0;
	ReleaseSemaphore(&colours_lock);
	return any;
}

char *file_colours_buffer_dir(DirBuffer *buffer)
{
	char *path, *dir = 0;

	// No host directory for a device or buffer list, or a custom handler's
	// (FTP) path, which is no volume of the runtime
	if (!colours || !buffer->buf_ExpandedPath[0] || buffer->buf_CustomHandler[0] ||
		(buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST)) || !(path = AllocVec(DOPUS_PATH_SIZE, 0)))
		return 0;
	if (linux_host_path(buffer->buf_ExpandedPath, path, DOPUS_PATH_SIZE) &&
		(dir = AllocMemH(buffer->memory, strlen(path) + 1)))
		strcpy(dir, path);
	FreeVec(path);
	return dir;
}

// Is a name in a list of entries?
static int colours_listed(const char *name, void *data)
{
	struct MinList *list = data;
	DirEntry *entry;

	for (entry = (DirEntry *)list->mlh_Head; entry->de_Node.dn_Succ; entry = (DirEntry *)entry->de_Node.dn_Succ)
		if (!strcmp(entry->de_Node.dn_Name, name))
			return 1;
	return 0;
}

void file_colours_prune(const char *host_dir, struct MinList *entries)
{
	if (!host_dir || !colours)
		return;
	ObtainSemaphore(&colours_lock);
	if (colourhost_prune(colours, host_dir, colours_listed, entries) > 0)
		colours_save();
	ReleaseSemaphore(&colours_lock);
}

// The colour of an entry of a buffer, selected or not
static long colours_of(DirBuffer *buffer, DirEntry *entry)
{
	long rgb;

	if (!buffer->buf_HostDir ||
		(ENTRYTYPE(entry->de_Node.dn_Type) != ENTRY_FILE && ENTRYTYPE(entry->de_Node.dn_Type) != ENTRY_DIRECTORY))
		return -1;
	ObtainSemaphoreShared(&colours_lock);
	rgb = colourhost_get(colours, buffer->buf_HostDir, entry->de_Node.dn_Name);
	ReleaseSemaphore(&colours_lock);
	return rgb;
}

long file_colours_entry(DirBuffer *buffer, DirEntry *entry)
{
	if (!colours || !buffer || !entry->de_Node.dn_Succ || (entry->de_Flags & ENTF_SELECTED))
		return -1;
	return colours_of(buffer, entry);
}

void file_colours_deleted(const char *name)
{
	char *host;

	if (!colours_any() || !(host = AllocVec(DOPUS_PATH_SIZE, 0)))
		return;
	if (linux_host_name(name, host, DOPUS_PATH_SIZE))
	{
		ObtainSemaphore(&colours_lock);
		if (colourhost_remove(colours, host) > 0)
			colours_save();
		ReleaseSemaphore(&colours_lock);
	}
	FreeVec(host);
}

// A rename of host paths: the colours follow
static void colours_move(const char *from, const char *to)
{
	int count;

	ObtainSemaphore(&colours_lock);
	count = colourhost_count(colours);
	if (colourhost_move(colours, from, to) > 0 || colourhost_count(colours) != count)
		colours_save();
	ReleaseSemaphore(&colours_lock);
}

void file_colours_moved(const char *from, const char *to)
{
	char *host;

	if (!colours_any() || !(host = AllocVec(DOPUS_PATH_SIZE * 2, 0)))
		return;
	if (linux_host_name(from, host, DOPUS_PATH_SIZE) && linux_host_name(to, host + DOPUS_PATH_SIZE, DOPUS_PATH_SIZE))
		colours_move(host, host + DOPUS_PATH_SIZE);
	FreeVec(host);
}

void file_colours_renamed(const char *host_dir, const char *from, const char *to)
{
	char *host;

	if (!host_dir || !colours_any() || !(host = AllocVec(DOPUS_PATH_SIZE * 2, 0)))
		return;
	if (snprintf(host, DOPUS_PATH_SIZE, "%s/%s", host_dir, from) < DOPUS_PATH_SIZE &&
		snprintf(host + DOPUS_PATH_SIZE, DOPUS_PATH_SIZE, "%s/%s", host_dir, to) < DOPUS_PATH_SIZE)
		colours_move(host, host + DOPUS_PATH_SIZE);
	FreeVec(host);
}

void file_colours_menu_state(Lister *lister, const char *name, BOOL *can_set, BOOL *can_clear)
{
	DirBuffer *buffer = lister->cur_buffer;
	DirEntry *entry, *clicked;

	*can_set = *can_clear = FALSE;
	if (!colours || (lister->flags & LISTERF_VIEW_ICONS))
		return;
	buffer_lock(buffer, FALSE);
	if (buffer->buf_HostDir &&
		(clicked = find_entry(&buffer->entry_list, (char *)name, 0, buffer->more_flags & DWF_CASE)))
	{
		*can_set = TRUE;
		if (!(clicked->de_Flags & ENTF_SELECTED))
			*can_clear = colours_of(buffer, clicked) >= 0;
		else
			for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ && !*can_clear;
				 entry = (DirEntry *)entry->de_Node.dn_Succ)
				*can_clear = (entry->de_Flags & ENTF_SELECTED) && colours_of(buffer, entry) >= 0;
	}
	buffer_unlock(buffer);
}

void file_colours_menu_run(Lister *lister, DirEntry *entry, BOOL clear)
{
	Cfg_Function *function = clear ? colours_clear_function : colours_set_function;

	if (!function)
		return;
	if (entry->de_Flags & ENTF_SELECTED)
		function_launch_quick(FUNCTION_RUN_FUNCTION, function, lister_dual_active_side(lister));
	else
		file_run_function(lister, entry, function, 0, 0);
}

// The colour of a host path, -1 for none
static long colours_of_path(const char *name)
{
	char *host;
	long rgb = -1;

	if (!colours || !(host = AllocVec(DOPUS_PATH_SIZE, 0)))
		return -1;
	if (linux_host_name(name, host, DOPUS_PATH_SIZE))
	{
		size_t len = strlen(host);
		char *leaf;

		// colourhost_get() takes the directory and the name (a folder's
		// name has a trailing "/")
		while (len > 1 && host[len - 1] == '/')
			host[--len] = 0;
		if ((leaf = strrchr(host, '/')) && leaf[1])
		{
			*leaf++ = 0;
			ObtainSemaphoreShared(&colours_lock);
			rgb = colourhost_get(colours, *host ? host : "/", leaf);
			ReleaseSemaphore(&colours_lock);
		}
	}
	FreeVec(host);
	return rgb;
}

// Set Colour asks for the colour of the entries: 0xRRGGBB, -2 when cancelled
static long colours_ask(FunctionHandle *handle, const char *name, long initial)
{
	Lister *lister = function_lister_current(&handle->source_paths);
	struct Window *parent = lister ? lister->window : NULL;
	const char *buttons[] = {GetString(&locale, MSG_OK_BUTTON), GetString(&locale, MSG_CANCEL_BUTTON)};
	char message[80], value[16];
	char *values[] = {value};
	size_t capacities[] = {sizeof(value)};
	struct DialogField field = {.page = "",
								.label = GetString(&locale, MSG_FILE_COLOUR_LABEL),
								.kind = DIALOG_FIELD_COLOR,
								.maximum = 0xffffff,
								.number = initial};
	struct DialogForm form = {.title = GetString(&locale, MSG_FILE_COLOUR_TITLE),
							  .message = message,
							  .buttons = buttons,
							  .fields = &field,
							  .parent = (IPTR)parent,
							  .button_count = 2,
							  .field_count = 1,
							  .default_button = 0,
							  .cancel_button = 1,
							  .modal = parent != NULL};
	int response;

	if (handle->entry_count > 1)
		lsprintf(message, GetString(&locale, MSG_FILE_COLOUR_COUNT), (long)handle->entry_count);
	else
		stccpy(message, name, sizeof(message));
	value[0] = 0;
	if ((response = function_linux_form(handle, &form, values, capacities)) != 0)
	{
		if (response < 0)
			DisplayBeep(parent ? parent->WScreen : NULL);
		return -2;
	}
	return value[0] ? strtol(value, 0, 10) & 0xffffff : initial;
}

// COLOUR=RRGGBB (also #RRGGBB): the colour, -1 when it is not one
static long colours_parse(const char *text)
{
	char *end;
	long rgb;

	if (*text == '#')
		text++;
	if (strlen(text) != 6)
		return -1;
	rgb = strtol(text, &end, 16);
	return (*end || rgb < 0) ? -1 : rgb;
}

// FileColour [NAME] [COLOUR=RRGGBB] [CLEAR]: gives the entries a colour
// (without COLOUR, asked for), or with CLEAR takes theirs away. The listers
// show the change at once.
DOPUS_FUNC(function_filecolour)
{
	FunctionEntry *entry;
	char *source_file, *host;
	long rgb = -2;
	BOOL changed = FALSE;

	handle->instruction_flags = 0;
	if (instruction->funcargs)
	{
		if (instruction->funcargs->FA_Arguments[2])
			rgb = -1;
		else if (instruction->funcargs->FA_Arguments[1] &&
				 (rgb = colours_parse((char *)instruction->funcargs->FA_Arguments[1])) < 0)
		{
			function_error_text(handle, ERROR_BAD_NUMBER);
			return 0;
		}
	}
	if (!colours || !(source_file = AllocVec(DOPUS_PATH_SIZE * 2, 0)))
		return 0;
	host = source_file + DOPUS_PATH_SIZE;

	while ((entry = function_get_entry(handle)))
	{
		if (!function_build_source(handle, entry, source_file))
			break;

		// Without a colour, asked for once, starting from the first entry's
		if (rgb == -2)
		{
			long initial = colours_of_path(source_file);

			if ((rgb = colours_ask(handle, entry->name, initial >= 0 ? initial : colours_last)) == -2)
			{
				function_abort(handle);
				break;
			}
			colours_last = rgb;
		}

		// An entry without a host path (a private RAM:) has no colour
		if (linux_host_name(source_file, host, DOPUS_PATH_SIZE))
		{
			ObtainSemaphore(&colours_lock);
			if ((rgb < 0 ? colourhost_unset(colours, host) : colourhost_set(colours, host, rgb)) > 0)
				changed = TRUE;
			ReleaseSemaphore(&colours_lock);
		}
		function_end_entry(handle, entry, 1);
	}
	FreeVec(source_file);

	// Saved once for all the entries, and shown in every lister (the other
	// panel or lister may show the same directory)
	if (changed)
	{
		ObtainSemaphore(&colours_lock);
		colours_save();
		ReleaseSemaphore(&colours_lock);
		IPC_ListCommand(&GUI->lister_list, LISTER_REFRESH_WINDOW, REFRESHF_FULL, 0, 0);
	}
	return 1;
}
