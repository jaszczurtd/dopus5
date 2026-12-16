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
#ifdef DOPUS_AXRT
	#include "linux_file_colours.h"
#endif

enum { RENAME_NAME, RENAME_NEWNAME };

typedef struct
{
	short wild_flag;
	short confirm_each;
	char new_name_edit[256];
	char old_name_edit[256];
} RenameData;

// RENAME internal function
DOPUS_FUNC(function_rename)
{
	FunctionEntry *entry;
	int ret = 1, count = 1;
	char *source_file, *dest_file, *dest_name;
	char *new_name;
	PathNode *path;
	RenameData *data;
	BOOL progress = 0;

	// Get current source path
	if (!(path = function_path_current(&handle->source_paths)))
		return 0;

	// Get pointer to data
	data = (RenameData *)handle->inst_data;

	// Tell this lister to update it's datestamp at the end
	path->flags |= LISTNF_UPDATE_STAMP;

	// Allocate memory for strings
	if (!(source_file = AllocVec(FUNC_PATH_LEN * 4, MEMF_CLEAR)))
		return 0;
	dest_file = source_file + FUNC_PATH_LEN;
	dest_name = dest_file + FUNC_PATH_LEN;
	new_name = dest_name + FUNC_PATH_LEN;

	// Go through entries
	while ((entry = function_get_entry(handle)))
	{
		BOOL file_ok = 1, asked = 0;

		// Update progress indicator
		if (function_progress_update(handle, entry, count))
		{
			function_abort(handle);
			ret = 0;
			break;
		}

		// Build source name
		if (!function_build_source(handle, entry, source_file))
		{
			ret = 0;
			break;
		}

		// Get destination filename
		strcpy(dest_name, entry->name);

		// An icon entry?
		if (entry->flags & FUNCENTF_ICON)
		{
			size_t name_len = strlen(new_name);

			// Get new name, tack a .info to the end
			if (name_len > FUNC_PATH_LEN - sizeof(".info"))
			{
				function_error_text(handle, ERROR_LINE_TOO_LONG);
				ret = 0;
				break;
			}
			memcpy(dest_name, new_name, name_len);
			memcpy(dest_name + name_len, ".info", sizeof(".info"));
		}

		// Normal entry
		else
		{
			// Do we have to ask for a name?
			if (!data->wild_flag)
			{
				// Name supplied in arguments?
				if (instruction->funcargs && instruction->funcargs->FA_Arguments[RENAME_NAME] &&
					instruction->funcargs->FA_Arguments[RENAME_NEWNAME])
				{
					// Store names
					const char *old_pattern = FilePart((char *)instruction->funcargs->FA_Arguments[RENAME_NAME]);
					const char *new_pattern = FilePart((char *)instruction->funcargs->FA_Arguments[RENAME_NEWNAME]);

					if (strlen(old_pattern) >= sizeof(data->old_name_edit) ||
						strlen(new_pattern) >= sizeof(data->new_name_edit))
					{
						function_error_text(handle, ERROR_LINE_TOO_LONG);
						ret = 0;
						break;
					}
					strcpy(data->old_name_edit, old_pattern);
					strcpy(data->new_name_edit, new_pattern);
					ret = 1;
				}

				// Need to ask
				else
				{
					// Ask for a new name
					strcpy(data->new_name_edit, entry->name);
				ask_point:
					strcpy(data->old_name_edit, entry->name);
					asked = 1;
					if (!(ret = function_request(handle,
												 GetString(&locale, MSG_ENTER_NEW_NAME),
												 SRF_BUFFER | SRF_BUFFER2 | SRF_PATH_FILTER,
												 data->new_name_edit,
												 GUI->def_filename_length,
												 data->old_name_edit,
												 GUI->def_filename_length,
												 GetString(&locale, MSG_RENAME),
												 GetString(&locale, MSG_SKIP),
												 GetString(&locale, MSG_ABORT),
												 0)))
					{
						function_abort(handle);
						break;
					}

					// Skip?
					if (ret == 2)
					{
						file_ok = 0;
						ret = 0;
					}

					// Otherwise
					else
					{
						// Turn -1 into 1
						if (ret == -1)
							ret = 1;
					}
				}

				// Got file?
				if (file_ok)
				{
					// Does the new name contain wildcards?
					if (strchr(data->new_name_edit, '*'))
					{
						// If the old name doesn't, make it a *
						if (!(strchr(data->old_name_edit, '*')))
							strcpy(data->old_name_edit, "*");

						// Set wildcard flag
						data->wild_flag = 1;
					}

					// No wildcards
					else
					{
						// Store new name
						strcpy(dest_name, data->new_name_edit);
					}
				}
			}

			// Wildcard rename?
			if (data->wild_flag)
			{
				int match;

				// Progress indicator not shown yet?
				if (!progress)
				{
					// Turn progress indicator on
					function_progress_on(handle,
										 GetString(&locale, MSG_PROGRESS_RENAMING),
										 handle->entry_count,
										 PWF_FILENAME | PWF_GRAPH);
					progress = 1;
				}

				// Get new name
				match = rename_get_wild(
					data->old_name_edit, data->new_name_edit, entry->name, dest_name, sizeof(data->new_name_edit));
				if (match < 0)
				{
					function_error_text(handle, ERROR_LINE_TOO_LONG);
					ret = 0;
					break;
				}
				file_ok = match > 0;
			}

			// Still ok?
			if (file_ok)
			{
				// Get new name
				strcpy(new_name, dest_name);
			}
		}

		// Ok to do this file?
		if (file_ok)
		{
			// Check names are different
			if (strcmp(dest_name, entry->name) != 0)
			{
				// Get destination path
				strcpy(dest_file, handle->source_path);
				if (!AddPart(dest_file, dest_name, FUNC_PATH_LEN))
				{
					function_error_text(handle, ERROR_LINE_TOO_LONG);
					ret = 0;
					break;
				}

				// Check destination is ok
				if ((stricmp(dest_name, entry->name)) == 0 ||
					(ret = check_file_destination(handle, entry, dest_file, &data->confirm_each)) == 1)
				{
					short suc = 0;

					// Loop while unsuccessful
					while (!suc)
					{
						// Got a lister entry?
						if (entry->entry)
						{
							// Use original function
							suc = OriginalRename(source_file, dest_file);
						}

						// Otherwise, allow patched function to be used
						else
						{
							suc = Rename(source_file, dest_file);
						}

						// Successful?
						if (suc)
						{
							ret = 1;
							break;
						}

						LONG error = IoErr();
#ifdef DOPUS_AXRT
						// The file has already been renamed. Its optional .info may
						// have disappeared since the lister collected the pair.
						if ((entry->flags & FUNCENTF_ICON) && error == ERROR_OBJECT_NOT_FOUND)
						{
							ret = 1;
							break;
						}
#endif
						// Display error
						if (!(ret = function_error(handle, entry->name, MSG_RENAMING, error)) || ret == -1)
							break;

						if (asked)
							goto ask_point;
					}
				}

				// Successful?
				if (ret == 1)
				{
					BPTR lock;

					// Mark this entry for removal
					entry->flags |= FUNCENTF_REMOVE;
#ifdef DOPUS_AXRT
					// Its colour follows the new name
					file_colours_moved(source_file, dest_file);
#endif

					// Lock the new file
					if ((lock = Lock(dest_file, ACCESS_READ)))
					{
						// Examine it
#ifdef USE_64BIT
						ExamineLock64(lock, (FileInfoBlock64 *)handle->s_info);
#else
						Examine(lock, handle->s_info);
#endif
						UnLock(lock);

						// Was it a link?
						if (entry->entry && entry->entry->de_Flags & ENTF_LINK)
						{
							// Get new name from user string (cut to what the
							// FileInfoBlock holds)
							stccpy(handle->s_info->fib_FileName,
								   FilePart(dest_file),
								   sizeof(handle->s_info->fib_FileName));

							// Set type appropriately
							handle->s_info->fib_DirEntryType =
								(handle->s_info->fib_DirEntryType < 0) ? ST_LINKFILE : ST_LINKDIR;
						}

						// Add new file to listers
						function_filechange_addfile(handle, path->path, handle->s_info, 0, 0, FilePart(dest_file));

						// Is it a directory?
						if (handle->s_info->fib_DirEntryType > 0)
							function_filechange_rename(handle, source_file, dest_file);
					}
				}

				// File has failed
				else
					file_ok = 0;
			}
		}

		// Aborted?
		if (ret == -1)
		{
			function_abort(handle);
			ret = 0;
			break;
		}

		// Get next entry, increment count
		count += function_end_entry(handle, entry, file_ok);

		// Reset result code
		ret = 1;
	}

	// Free data
	FreeVec(source_file);

	return ret;
}

// Substitute the part matched by the first '*'. Return 0 for no match or an
// empty result, and -1 when the result will not fit in the destination.
int rename_get_wild(const char *src_pattern,
					const char *dst_pattern,
					const char *old_name,
					char *new_name,
					size_t capacity)
{
	const char *src_star = strchr(src_pattern, '*');
	const char *dst_star = strchr(dst_pattern, '*');
	size_t name_len = strlen(old_name), keep_len, dst_prefix, dst_suffix;
	size_t src_prefix = src_star ? (size_t)(src_star - src_pattern) : 0;
	size_t src_suffix = src_star ? strlen(src_star + 1) : 0;

	if (!dst_star || src_prefix > name_len || src_suffix > name_len - src_prefix ||
		(src_prefix && strnicmp((char *)old_name, (char *)src_pattern, src_prefix) != 0) ||
		(src_suffix && stricmp((char *)old_name + name_len - src_suffix, (char *)src_star + 1) != 0))
		return 0;

	keep_len = name_len - src_prefix - src_suffix;
	dst_prefix = dst_star - dst_pattern;
	dst_suffix = strlen(dst_star + 1);
	if (dst_prefix >= capacity || keep_len >= capacity - dst_prefix || dst_suffix >= capacity - dst_prefix - keep_len)
		return -1;

	memcpy(new_name, dst_pattern, dst_prefix);
	memcpy(new_name + dst_prefix, old_name + src_prefix, keep_len);
	memcpy(new_name + dst_prefix + keep_len, dst_star + 1, dst_suffix + 1);
	return new_name[0] != 0;
}
