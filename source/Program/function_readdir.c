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
	#include "linux_launch.h"
	#include <dopus/linux_permissions.h>
	#include "linux_file_colours.h"
	#include "linux_places.h"
	#include "linux_trash_view.h"
#endif
#include <libraries/multiuser.h>
#include <proto/multiuser.h>

typedef struct
{
	DirBuffer *displayed;
	BOOL saw_entry;
} DirectoryRead;

static int read_dir(DirBuffer *, Lister *, FunctionHandle *, BPTR, DirectoryRead *, ReselectionData *);

static DirBuffer *function_read_buffer(Lister *lister, ULONG side);

#ifdef DOPUS_AXRT
// The entries of a directory in one value, whatever their order: name (the
// whole name of Linux), size, type, protection, date, comment and owner of
// each, as read_dir() reads them. A reread for a change notification that
// finds the value of the last read leaves the buffer and the display alone:
// the change was to nothing read_dir() reads (an access time, the same mode
// or owner set again)
typedef struct
{
	UQUAD sum;
	ULONG count;
} DirSignature;

static UQUAD signature_bytes(UQUAD hash, const void *data, size_t size)
{
	const UBYTE *byte = data;

	while (size--)
	{
		hash ^= *byte++;
		hash *= 1099511628211ULL;
	}
	return hash;
}

static void signature_add(DirSignature *signature, BPTR lock, const char *path, struct FileInfoBlock *fib)
{
	char full[MAX_FILENAME_LEN];
	const char *name = fib->fib_FileName;
	UQUAD hash = 14695981039346656037ULL, size = GETFIBSIZE(fib);
	LONG fields[] = {fib->fib_DirEntryType,
					 (LONG)fib->fib_Protection,
					 linux_mode(fib->fib_Protection, fib),
					 fib->fib_Date.ds_Days,
					 fib->fib_Date.ds_Minute,
					 fib->fib_Date.ds_Tick,
					 fib->fib_OwnerUID,
					 fib->fib_OwnerGID};

	if (linux_full_name(lock, path, fib->fib_FileName, fib->fib_DiskKey, full, sizeof(full)) > 0)
		name = full;
	hash = signature_bytes(hash, name, strlen(name) + 1);
	hash = signature_bytes(hash, &size, sizeof(size));
	hash = signature_bytes(hash, fields, sizeof(fields));
	hash = signature_bytes(hash, fib->fib_Comment, strlen(fib->fib_Comment) + 1);
	signature->sum += hash;
	++signature->count;
}

// The entries of the directory read again for a change notification match
// the buffer's last read: nothing to do. Called from the FUNCTION PROCESS
static BOOL read_dir_unchanged(Lister *lister, ULONG side, BPTR lock, const char *path, DirectoryRead *scan)
{
	D_S(struct FileInfoBlock, fileinfo)
	DirBuffer *buffer = function_read_buffer(lister, side);
	DirSignature now = {0, 0}, last;
	BOOL valid;

	buffer_lock(buffer, FALSE);
	valid = (buffer->flags & DWF_VALID) && !(buffer->flags & DWF_READING) && buffer->buf_HostSigned &&
			!stricmp(buffer->buf_Path, path);
	last.sum = buffer->buf_HostSignature;
	last.count = buffer->buf_HostEntries;
	buffer_unlock(buffer);
	if (!valid)
		return FALSE;

	#ifdef USE_64BIT
	if (!ExamineLock64(lock, (FileInfoBlock64 *)fileinfo))
		return FALSE;
	while (ExamineNext64(lock, (FileInfoBlock64 *)fileinfo))
	#else
	if (!Examine(lock, fileinfo))
		return FALSE;
	while (ExNext(lock, fileinfo))
	#endif
	{
		scan->saw_entry = TRUE;
		// As read_dir(): directories have no size
		if (fileinfo->fib_DirEntryType > 0)
			SETFIBSIZE(fileinfo, 0);
		signature_add(&now, lock, path, fileinfo);
		if (now.count > last.count)
			return FALSE;
	}
	return IoErr() == ERROR_NO_MORE_ENTRIES && now.count == last.count && now.sum == last.sum;
}

// A reread for a change notification draws what changed itself (or nothing):
// the lister gets no other refresh when the function lets it go, which would
// draw the same list again
static void read_dir_no_refresh(FunctionHandle *handle)
{
	if (!IsListEmpty((struct List *)&handle->source_paths.list))
		((PathNode *)handle->source_paths.list.mlh_Head)->flags |= LISTNF_NO_REFRESH;
}

// Keep the visible list and its selection until the notified read succeeds.
// The temporary buffer owns the new entries, including their tags.
static DirBuffer *read_dir_destination(DirectoryRead *scan, DirBuffer *current, Lister *lister, ULONG flags, BOOL same)
{
	DirBuffer *pending;

	if (!(flags & GETDIRF_HOSTCHANGE) || !same || (lister->flags & LISTERF_VIEW_ICONS))
		return current;
	if (!(pending = buffer_new()))
		return 0;
	pending->name_field_size = current->name_field_size;
	pending->comment_field_size = current->comment_field_size;
	scan->displayed = current;
	return pending;
}

// Called with the displayed buffer locked, just before sorting the new list.
static void read_dir_publish(DirBuffer *current, DirBuffer *pending)
{
	APTR old = current->memory;

	buffer_freedir(current, FALSE);
	current->memory = pending->memory;
	pending->memory = old;
	current->flags = pending->flags;
	current->buf_ListFormat = pending->buf_ListFormat;
	current->buf_DirectoryDate = pending->buf_DirectoryDate;
	current->buf_DiskType = pending->buf_DiskType;
	strcpy(current->buf_ObjectName, pending->buf_ObjectName);
	strcpy(current->buf_VolumeLabel, pending->buf_VolumeLabel);
}

static DirBuffer *read_dir_lock(DirectoryRead *scan, DirBuffer *pending)
{
	DirBuffer *current = scan->displayed ? scan->displayed : pending;
	buffer_lock(current, TRUE);
	if (current != pending)
		read_dir_publish(current, pending);
	return current;
}
#endif
void readdir_check_format(Lister *lister, ULONG side, char *path, ListFormat *, BOOL);

#ifdef DOPUS_AXRT
	// two paths of 512 bytes: names of Linux are up to 255 bytes each
	#define PATH_FULL_DEVICE handle->work_buffer
	#define PATH_FULL_NAME handle->work_buffer + 512
	#define PATH_FULL_LEN 512
#else
	#define PATH_FULL_DEVICE handle->work_buffer
	#define PATH_FULL_NAME handle->work_buffer + 768
	#define PATH_FULL_LEN 256
#endif

// Buffer of the panel being read (side is 1-based, 0 = normal lister)
static DirBuffer *function_read_buffer(Lister *lister, ULONG side)
{
	return (side) ? lister_dual_side_buffer(lister, side - 1) : lister->cur_buffer;
}

static void save_selection(Lister *lister, ULONG side, ReselectionData *reselect)
{
	ListerReselectData *packet;

	InitReselect(reselect);
	if ((packet = AllocVec(sizeof(ListerReselectData), MEMF_CLEAR)))
	{
		packet->reselect = reselect;
		packet->flags = RESELF_SAVE_FILETYPES;
		packet->side = side;
		if (!IPC_Command(lister->ipc, LISTER_MAKE_RESELECT, 0, packet, packet, REPLY_NO_PORT))
			FreeVec(packet);
	}
	else if (!side)
		IPC_Command(lister->ipc, LISTER_MAKE_RESELECT, RESELF_SAVE_FILETYPES, reselect, 0, REPLY_NO_PORT);
}

// The type of the disk of lock, 0 if unknown. Its volume's date goes to stamp,
// which stamp_ptr then points to
static ULONG read_disk_type(BPTR lock, struct DateStamp *stamp, struct DateStamp **stamp_ptr)
{
	D_S(struct InfoData, info)
	struct DosList *doslist;
	ULONG disktype = 0;

	if (!Info(lock, info))
		return 0;

	// Get dos list pointer and hence disk datestamp
	if ((doslist = (struct DosList *)BADDR(info->id_VolumeNode)))
	{
		// Get date stamp
		*stamp = doslist->dol_misc.dol_volume.dol_VolumeDate;
		*stamp_ptr = stamp;

		// Get disk type
		disktype = doslist->dol_misc.dol_volume.dol_DiskType;
	}

	return (disktype) ? disktype : (ULONG)info->id_DiskType;
}

// Sets up and reads a new directory. side is the 1-based dual panel to read
// into, 0 for a normal lister or the active panel.
// Called from FUNCTION PROCESS
void function_read_directory(FunctionHandle *handle, Lister *lister, ULONG side, char *source_path)
{
	ReselectionData reselect;
	BPTR lock;
	short ret;
	BOOL same = 0, noread = 0;
	struct DateStamp stamp, *stamp_ptr = 0;
	ListFormat oldformat;
	char *ptr;
	DirBuffer *buffer;
	ULONG disktype = 0;
	ListerReselectData *packet;
	ListerBufferFindData *find_packet;
	DirectoryRead scan = {0};
#ifdef DOPUS_AXRT
	char requested_path[PATH_FULL_LEN];

	// Callers may pass one half of work_buffer, where the results are stored.
	if (strlen(source_path) >= sizeof(requested_path))
	{
		function_error_text(handle, ERROR_LINE_TOO_LONG);
		return;
	}
	strcpy(requested_path, source_path);
	source_path = requested_path;
#endif

	// Resolve the panel now; the active panel may change while we read
	if (!side && lister_dual_active_index(lister) >= 0)
		side = lister_dual_active_index(lister) + 1;

	// If we're currently displaying a special buffer, return to a normal one
	IPC_Command(lister->ipc, LISTER_CHECK_SPECIAL_BUFFER, side, 0, 0, REPLY_NO_PORT);

	// Get last character of path, strip if it's a /
	ptr = source_path + strlen(source_path);
	if (ptr > source_path && ptr[-1] == '/')
		ptr[-1] = 0;

#ifdef DOPUS_AXRT
	// The files/ of a trash: the Trash view
	if (linux_trash_view_path(source_path))
	{
		linux_trash_view_read(handle, lister, side);
		return;
	}
#endif

	// Lock path to read
	if ((lock = Lock(source_path, ACCESS_READ)))
	{
		// Get full paths
#ifdef DOPUS_AXRT
		if (!NameFromLock(lock, PATH_FULL_NAME, PATH_FULL_LEN) ||
			!DevNameFromLockDopus(lock, PATH_FULL_DEVICE, PATH_FULL_LEN) ||
			linux_whole_path(PATH_FULL_NAME, PATH_FULL_LEN) < 0 ||
			linux_whole_path(PATH_FULL_DEVICE, PATH_FULL_LEN) < 0)
		{
			// The requested pathname can identify the directory even if the
			// FileInfoBlocks used by NameFromLock cannot.
			if (!strchr(source_path, ':') || !linux_existing_directory(source_path))
			{
				UnLock(lock);
				function_error_text(handle, ERROR_OBJECT_NOT_FOUND);
				return;
			}
			strcpy(PATH_FULL_NAME, source_path);
			strcpy(PATH_FULL_DEVICE, source_path);
		}
		places_prepare_recent(lock, PATH_FULL_NAME);
#else
		NameFromLock(lock, PATH_FULL_NAME, PATH_FULL_LEN);
		DevNameFromLockDopus(lock, PATH_FULL_DEVICE, PATH_FULL_LEN);
#endif

		// Get disk information
		disktype = read_disk_type(lock, &stamp, &stamp_ptr);
	}

	// Couldn't lock
	else
	{
		strcpy(PATH_FULL_NAME, source_path);
		strcpy(PATH_FULL_DEVICE, source_path);
	}

	// Make sure paths are terminated
	if (!AddPart(PATH_FULL_DEVICE, "", PATH_FULL_LEN) || !AddPart(PATH_FULL_NAME, "", PATH_FULL_LEN))
	{
		if (lock)
			UnLock(lock);
		function_error_text(handle, ERROR_LINE_TOO_LONG);
		return;
	}

#ifdef DOPUS_AXRT
	// A change notification for nothing the buffer holds: no reread
	if ((handle->flags & GETDIRF_HOSTCHANGE) && lock && read_dir_unchanged(lister, side, lock, PATH_FULL_DEVICE, &scan))
	{
		UnLock(lock);
		read_dir_no_refresh(handle);
		return;
	}
#endif

	// Store current list format
	oldformat = function_read_buffer(lister, side)->buf_ListFormat;

	// Search for this path in another buffer?
	if (handle->flags & GETDIRF_CANCHECKBUFS)
	{
		DirBuffer *buffer;
		/*
				char *ptr;

				// Get volume name
				if (ptr=strchr(PATH_FULL_NAME,':'))
				{
					char *volume;

					// Clear colon temporarily
					*ptr=0;

					// Allocate memory for volume name
					if (volume=AllocVec(strlen(PATH_FULL_NAME)+1,MEMF_CLEAR))
					{
						// Copy the volume name
						strcpy(volume,PATH_FULL_NAME);
					}

					// Restore the colon
					*ptr=':';

					// Save pointer to name
					ptr=volume;
				}
		*/

		// Look for path
		buffer = 0;
		if ((find_packet = AllocVec(sizeof(ListerBufferFindData), MEMF_CLEAR)))
		{
			find_packet->path = PATH_FULL_DEVICE;
			find_packet->stamp = stamp_ptr;
			find_packet->side = side;

			buffer = (DirBuffer *)IPC_Command(
				lister->ipc, LISTER_BUFFER_FIND, 0, find_packet, find_packet, REPLY_NO_PORT);
		}
		// The old message form names no panel; a dual panel skips the search
		else if (!side)
			buffer = (DirBuffer *)IPC_Command(
				lister->ipc, LISTER_BUFFER_FIND, (IPTR)stamp_ptr, (APTR)(IPTR)PATH_FULL_DEVICE, 0, REPLY_NO_PORT);

		if (buffer)
		{
			// Found it
			UnLock(lock);

			// Check for special sort format
			readdir_check_format(lister, side, PATH_FULL_NAME, &oldformat, same);

			// Store format
			lister_dual_set_format(lister, (short)side - 1, &oldformat);

			// Reset some flags in the buffer
			buffer->more_flags &= ~DWF_LOCK_STATE;

			// Show buffer in lister
			IPC_Command(lister->ipc, LISTER_SHOW_BUFFER, LISTER_SHOW_BUFFER_PACK_FLAGS(TRUE, side), buffer, 0, REPLY_NO_PORT);
			noread = 1;
		}
	}

	// Still reading?
	if (!noread)
	{
		// Empty buffer? A panel never re-uses a buffer the other panel shows
		// for another directory
		buffer = function_read_buffer(lister, side);
		if (handle->flags & GETDIRF_CANMOVEEMPTY ||
			(side && buffer == function_read_buffer(lister, (side == 1) ? 2 : 1) &&
			 stricmp(buffer->buf_Path, PATH_FULL_DEVICE)))
		{
			if ((find_packet = AllocVec(sizeof(ListerBufferFindData), MEMF_CLEAR)))
			{
				find_packet->path = PATH_FULL_DEVICE;
				find_packet->stamp = stamp_ptr;
				find_packet->side = side;

				// A dual panel gets no buffer when the only one left is shown
				// by the other panel
				if (!IPC_Command(lister->ipc, LISTER_BUFFER_FIND_EMPTY, 0, find_packet, find_packet, REPLY_NO_PORT) &&
					side)
					noread = 1;
			}
			else if (!side)
				IPC_Command(lister->ipc,
							LISTER_BUFFER_FIND_EMPTY,
							(IPTR)stamp_ptr,
							(APTR)(IPTR)PATH_FULL_DEVICE,
							0,
							REPLY_NO_PORT);

			// The old message form would work on the active panel
			else
				noread = 1;

			if (noread)
			{
				if (lock)
					UnLock(lock);
				function_error_text(handle, ERROR_NO_FREE_STORE);
				return;
			}
		}

		// Get buffer
		buffer = function_read_buffer(lister, side);

		// Same path?
		if (stricmp(buffer->buf_Path, PATH_FULL_DEVICE) == 0)
			same = 1;

#ifdef DOPUS_AXRT
		if (!(buffer = read_dir_destination(&scan, buffer, lister, handle->flags, same && lock)))
		{
			UnLock(lock);
			function_error_text(handle, ERROR_NO_FREE_STORE);
			return;
		}
#endif

		// Store paths
		strcpy(buffer->buf_Path, PATH_FULL_DEVICE);
		strcpy(buffer->buf_ExpandedPath, PATH_FULL_NAME);

		// Refresh path field
		IPC_Command(lister->ipc, LISTER_REFRESH_PATH, side, 0, 0, 0);

		// Display text (not for a change notification: the title stays)
#ifdef DOPUS_AXRT
		if (!(handle->flags & GETDIRF_HOSTCHANGE))
#endif
			status_text_side(lister, side, GetString(&locale, MSG_READING_DIRECTORY));

		// Save selection before the buffer is locked. The lister
		// may have to finish a refresh that waits for the buffer before it gets
		// to this message (it locks the buffer itself for it)
		if (handle->flags & GETDIRF_RESELECT)
			save_selection(lister, side, &reselect);

		// Lock buffer
		buffer_lock(buffer, TRUE);

		// Free buffer
		buffer_freedir(buffer, 0); /******* was 1 ******/

		// Default to previous format
		buffer->buf_ListFormat = oldformat;

		// Unlock buffer
		buffer_unlock(buffer);

		// Refresh window display
#ifdef DOPUS_AXRT
		// A reread for a change notification leaves the old list on the
		// screen until the new one is drawn: a list that empties and fills
		// again for every change of a file looks like a refresh out of nowhere.
		// A directory gone since the notification shows its empty list now
		if (!(handle->flags & GETDIRF_HOSTCHANGE) || !lock || (lister->flags & LISTERF_VIEW_ICONS))
#endif
			IPC_Command(lister->ipc,
						LISTER_REFRESH_WINDOW,
						REFRESHF_UPDATE_NAME | REFRESHF_STATUS | REFRESHF_SLIDERS | REFRESHF_CLEAR_ICONS,
						(APTR)(IPTR)side,
						0,
						REPLY_NO_PORT);

		// Invalid directory?
		if (!lock)
		{
			// Display error message
			function_error_text(handle, -1);
			ret = 0;
		}

		// Otherwise
		else
		{
			// Lock buffer
			buffer_lock(buffer, TRUE);

			// Check format
			readdir_check_format(lister, side, PATH_FULL_NAME, &oldformat, same);

			// Store format
			buffer->buf_ListFormat = oldformat;

			/**************/
			lister_dual_set_format(lister, (short)side - 1, &oldformat);
			/**************/

			// Save disk type
			buffer->buf_DiskType = disktype;

			// Get volume name
			stccpy(buffer->buf_VolumeLabel, buffer->buf_ExpandedPath, 32);
			if ((ptr = strchr(buffer->buf_VolumeLabel, ':')))
				*ptr = 0;

			// Unlock buffer
			buffer_unlock(buffer);

			// Read directory
			ret = read_dir(buffer, lister, handle, lock, &scan, (handle->flags & GETDIRF_RESELECT) ? &reselect : 0);
#ifdef DOPUS_AXRT
			if (scan.displayed)
			{
				buffer_free(buffer);
				buffer = scan.displayed;
			}
#endif
		}

		// Unlock directory
		UnLock(lock);

		// Store disk stamp
		if (stamp_ptr)
			buffer->buf_VolumeDate = *stamp_ptr;

		// Do reselection
		if (handle->flags & GETDIRF_RESELECT)
		{
			if (ret)
			{
				if ((packet = AllocVec(sizeof(ListerReselectData), MEMF_CLEAR)))
				{
					packet->reselect = &reselect;
					packet->flags = 0;
					packet->side = side;

					if (!IPC_Command(lister->ipc, LISTER_DO_RESELECT, 0, packet, packet, REPLY_NO_PORT))
						FreeVec(packet);
				}
				else if (!side)
					IPC_Command(lister->ipc, LISTER_DO_RESELECT, 0, (APTR)&reselect, 0, REPLY_NO_PORT);
			}
			FreeReselect(&reselect);
		}

		// Add to history list
		lister_add_history(lister, buffer);
	}

	// Refresh window display if read was successful
	if (lock)
	{
		short mode;
		ULONG refresh = REFRESHF_UPDATE_NAME | REFRESHF_STATUS | REFRESHF_SLIDERS | REFRESHF_CD;

#ifdef DOPUS_AXRT
		// After a change notification the status (SRCE, DEST) is the same:
		// drawing it again clears its gadgets for a moment. Only the counts
		// of the selection info change
		if (handle->flags & GETDIRF_HOSTCHANGE)
			refresh &= ~REFRESHF_STATUS;
#endif

		// Refresh
		IPC_Command(lister->ipc, LISTER_REFRESH_WINDOW, refresh, (APTR)(IPTR)side, 0, 0);
#ifdef DOPUS_AXRT
		if (handle->flags & GETDIRF_HOSTCHANGE)
			IPC_Command(lister->ipc, LISTER_SHOW_INFO, side, 0, 0, 0);
#endif

		// Check space gauge
		IPC_Command(lister->ipc, LISTER_SET_GAUGE, side, 0, 0, 0);

		// Get icons if necessary
		if (lister->flags & (LISTERF_VIEW_ICONS | LISTERF_ICON_ACTION))
			lister_get_icons(handle, lister, 0, GETICONSF_SHOW);

		// Initial mode
		mode = (lister->flags & LISTERF_VIEW_ICONS) ? 0 : LISTERMODE_ICON;

		// Get position entry
		if (!(GetListerPosition(PATH_FULL_NAME, 0, 0, &lister->other_dims, &mode, 0, 0, 0, GLPF_USE_MODE)))
		{
			// No entry; use same dimensions as current
			if (lister_valid_window(lister))
				lister->other_dims = *((struct IBox *)&lister->window->LeftEdge);
		}
	}
#ifdef DOPUS_AXRT
	// Only after a read that drew the list: without the directory the
	// lister keeps the refresh that ends the function
	if ((handle->flags & GETDIRF_HOSTCHANGE) && lock)
		read_dir_no_refresh(handle);
#endif
}

static short directory_columns(DirBuffer *buffer, NetworkInfo **network_ptr, NetworkInfo *network)
{
	short item, sniff = SNIFFF_NO_FILETYPES;

	for (item = 0; item < DISPLAY_LAST; item++)
	{
		short column = buffer->buf_ListFormat.display_pos[item];
		if (column == DISPLAY_OWNER || column == DISPLAY_GROUP || column == DISPLAY_NETPROT)
			*network_ptr = network;
		else if (column == DISPLAY_FILETYPE)
			sniff &= ~SNIFFF_NO_FILETYPES;
		else if (column == DISPLAY_VERSION)
			sniff |= SNIFFF_VERSION;
	}
	return sniff;
}

// Read a directory into a buffer
// Called from FUNCTION PROCESS
static int read_dir(DirBuffer *buffer,
					Lister *lister,
					FunctionHandle *handle,
					BPTR lock,
					DirectoryRead *scan,
					ReselectionData *reselect)
{
	long file_count = 0, dir_count = 0;
	D_S(struct FileInfoBlock, fileinfo)
	BPTR parent;
	DirEntry *entry;
	struct MinList file_list;
	struct DevProc *proc;
	NetworkInfo network, *network_ptr = 0;
	short sniff = directory_columns(buffer, &network_ptr, &network);
#ifdef DOPUS_AXRT
	DirSignature signature = {0, 0};
	BOOL complete = FALSE, failed = FALSE;
	char *host_dir;
#endif

	// Examine this object
#ifdef USE_64BIT
	if (!ExamineLock64(lock, (FileInfoBlock64 *)fileinfo))
#else
	if (!Examine(lock, fileinfo))
#endif
		return 0;

	// If object is a file, fail
	if (fileinfo->fib_DirEntryType < 0)
	{
		function_error_text(handle, ERROR_OBJECT_WRONG_TYPE);
		return 0;
	}

	// Get device process
	proc = GetDeviceProc(buffer->buf_Path, 0);

	// Store directory datestamp
	buffer->buf_DirectoryDate = fileinfo->fib_Date;

	// Set reading flag
	buffer->flags |= DWF_READING;

	// Is this a root?
	if (!(parent = ParentDir(lock)))
		buffer->flags |= DWF_ROOT;
	else
		UnLock(parent);

	// Save object name
	if (fileinfo->fib_FileName[0])
		strcpy(buffer->buf_ObjectName, fileinfo->fib_FileName);
	else
	{
		if (buffer->flags & DWF_ROOT)
		{
			char *ptr;

			stccpy(buffer->buf_ObjectName, buffer->buf_ExpandedPath, GUI->def_filename_length - 1);
			if ((ptr = strchr(buffer->buf_ObjectName, ':')))
				*ptr = 0;
		}
		else
			stccpy(buffer->buf_ObjectName, FilePart(buffer->buf_ExpandedPath), GUI->def_filename_length - 1);
	}

	// Initialise list
	NewList((struct List *)&file_list);
#ifdef DOPUS_AXRT
	buffer->buf_HostSigned = FALSE;
#endif

	// Loop until directory is empty
#ifdef USE_64BIT
	while (ExamineNext64(lock, (FileInfoBlock64 *)fileinfo))
#else
	while (ExNext(lock, fileinfo))
#endif
	{
		BOOL ok = 1;

		// Check abort
		if (function_check_abort(handle))
		{
			buffer->flags |= DWF_ABORTED;
			break;
		}

		// Ok to add?
		if (ok)
		{
			// Get network info if needed
			if (network_ptr)
			{
				network_get_info(network_ptr,
								 buffer,
								 proc,
								 fileinfo->fib_OwnerUID,
								 fileinfo->fib_OwnerGID,
								 fileinfo->fib_Protection);
			}

			// Directories are meant to have no size, apparently
			if (fileinfo->fib_DirEntryType > 0)
				SETFIBSIZE(fileinfo, 0);
#ifdef DOPUS_AXRT
			signature_add(&signature, lock, buffer->buf_Path, fileinfo);
#endif

			// Create entry
			if ((entry = create_file_entry_fib(buffer, lock, fileinfo, 0, 0, 0, network_ptr)))
			{
				// Add to list
				AddTail((struct List *)&file_list, (struct Node *)entry);

				// Increment counts
				if (ENTRYTYPE(entry->de_Node.dn_Type) == ENTRY_DIRECTORY)
					++dir_count;
				else
					++file_count;
			}

			// Failed
			else
			{
				function_error_text(handle, -1);
#ifdef DOPUS_AXRT
				failed = TRUE;
#endif
				break;
			}
		}
	}

#ifdef DOPUS_AXRT
	// The whole directory read: its signature (see read_dir_unchanged())
	complete = !(buffer->flags & DWF_ABORTED) && !failed && IoErr() == ERROR_NO_MORE_ENTRIES;
#endif

	// Free device process
	FreeDeviceProc(proc);

#ifdef DOPUS_AXRT
	// A second pass returning no entries after the signature pass saw
	// some is inconsistent. A real deletion also notifies the lister.
	if (scan->displayed && (!complete || (scan->saw_entry && !signature.count)))
		return 0;
#endif

	// Reselection list?
	if (reselect && reselect->flags & RESELF_SAVE_FILETYPES)
		GetReselectFiletypes(reselect, &file_list);

#ifdef DOPUS_AXRT
	// The colours of files (linux_file_colours.c): the lister finds them by
	// the host directory, and a whole read forgets those of names gone
	// (all names are in the list, the hidden ones too, before the rejects)
	host_dir = file_colours_buffer_dir(buffer);
	if (complete)
		file_colours_prune(host_dir, &file_list);
	buffer = read_dir_lock(scan, buffer);
	buffer->buf_HostDir = host_dir;
#else
	buffer_lock(buffer, TRUE);
#endif

	// Sort directory
	buffer_sort_list(buffer, &file_list, file_count, dir_count);

	// Unlock buffer
	buffer_unlock(buffer);

	// Get things?
	if (sniff != SNIFFF_NO_FILETYPES)
		filetype_find_typelist(lister, buffer, sniff);

	// Clear reading flag, set valid flag
	buffer->flags &= ~DWF_READING;
	buffer->flags |= DWF_VALID;
#ifdef DOPUS_AXRT
	if (complete)
	{
		buffer_lock(buffer, TRUE);
		buffer->buf_HostSignature = signature.sum;
		buffer->buf_HostEntries = signature.count;
		buffer->buf_HostSigned = TRUE;
		buffer_unlock(buffer);
	}
#endif

	return 1;
}

// Ask the filesystem for the user or group with this ID
static LONG network_query(struct DevProc *proc, LONG action, UWORD id, APTR info)
{
	return (info && proc && proc->dvp_Port) ? DoPkt(proc->dvp_Port, action, id, (IPTR)info, 0, 0, 0) : 0;
}

// Get network information for a file
void network_get_info(NetworkInfo *network,
					  DirBuffer *buffer,
					  struct DevProc *proc,
					  UWORD owner,
					  UWORD group,
					  ULONG protection)
{
	char *ptr;
	short a, b;

	// Initialise network info
	network->owner_id = owner;
	network->group_id = group;
	network->owner[0] = 0;
	network->group[0] = 0;

	// Valid owner?
	if (owner)
	{
		// If owner ID matches the last one, copy that name
		if (buffer->last_owner == owner)
			stccpy(network->owner, buffer->owner_name, sizeof(network->owner));

		// Try sending packet
		else if (network_query(proc, ACTION_UID_TO_USERINFO, owner, buffer->user_info))
		{
			// Store owner for next time
			buffer->last_owner = owner;
			strcpy(buffer->owner_name, buffer->user_info->ui_UserName);

			// Copy name
			stccpy(network->owner, buffer->user_info->ui_UserName, sizeof(network->owner));
		}

		// MUFS maybe?
		else if (buffer->mu_user_info && buffer->buf_DiskType != ID_ENVOY_DISK)
		{
			// Owner by someone?
			if (owner != muNOBODY_UID)
			{
				// Try for info
				buffer->mu_user_info->uid = owner;
				if (muGetUserInfo(buffer->mu_user_info, muKeyType_uid))
				{
					// Store owner for next time
					buffer->last_owner = owner;
					strcpy(buffer->owner_name, buffer->mu_user_info->UserID);

					// Copy name
					stccpy(network->owner, buffer->mu_user_info->UserID, sizeof(network->owner));
				}
			}
			else
				owner = 0;
		}

		// No owner yet?
		if (!*network->owner)
		{
			// Build number string
			lsprintf(network->owner, "%ld", owner);
		}
	}

	// Valid group?
	if (group)
	{
		// If group ID matches the last one, copy that name
		if (buffer->last_group == group)
			stccpy(network->group, buffer->group_name, sizeof(network->group));

		// Try sending packet
		else if (network_query(proc, ACTION_GID_TO_GROUPINFO, group, buffer->group_info))
		{
			// Store owner for next time
			buffer->last_group = group;
			strcpy(buffer->group_name, buffer->group_info->gi_GroupName);

			// Copy name
			stccpy(network->group, buffer->group_info->gi_GroupName, sizeof(network->group));
		}

		// MUFS maybe?
		else if (buffer->mu_group_info && buffer->buf_DiskType != ID_ENVOY_DISK)
		{
			// Try for info
			buffer->mu_group_info->gid = group;
			if (muGetGroupInfo(buffer->mu_group_info, muKeyType_gid))
			{
				// Store group for next time
				buffer->last_group = group;
				strcpy(buffer->group_name, buffer->mu_group_info->GroupID);

				// Copy name
				stccpy(network->group, buffer->mu_group_info->GroupID, sizeof(network->group));
			}
		}

		// No group yet?
		if (!*network->group)
		{
			// Build number string
			lsprintf(network->group, "%ld", group);
		}
	}

	// Get pointer to protection bits buffer
	ptr = network->net_protbuf;

	// Build group protection bits
	for (a = FIBB_GRP_READ, b = 0; a >= FIBB_GRP_DELETE; a--, b++)
	{
		if (!(protection & (1 << a)))
			*ptr++ = '-';
		else
			*ptr++ = ((char *)"rwed")[b];
	}

	// Build other protection bits
	for (a = FIBB_OTR_READ, b = 0; a >= FIBB_OTR_DELETE; a--, b++)
	{
		if (!(protection & (1 << a)))
			*ptr++ = '-';
		else
			*ptr++ = ((char *)"rwed")[b];
	}

	// Null-terminate
	*ptr = 0;
}

// Check sort format (side: 1-based dual panel, 0 = normal lister)
void readdir_check_format(Lister *lister, ULONG side, char *path, ListFormat *format, BOOL same)
{
	position_rec *pos;

	// Is format locked, or this is a rescan?
	if (lister->more_flags & LISTERF_LOCK_FORMAT || same)
	{
		// Use current format
		lister_dual_get_format(lister, (short)side - 1, format);
	}

	// See if position is supplied
	else if (!(pos = GetListerPosition(path, 0, 0, 0, 0, format, 0, 0, 0)) || !(pos->flags & POSITIONF_FORMAT))
	{
		// Use current format from lister
		lister_dual_get_format(lister, (short)side - 1, format);

		// Gauge flag is preserved from lister->format as-is (already copied above)
	}

	// Is the lister in icon mode?
	if (lister->flags & LISTERF_VIEW_ICONS)
	{
		// Filter icons on?
		if (format->flags & LFORMATF_REJECT_ICONS)
		{
			// Turn it off temporarily
			format->flags &= ~LFORMATF_REJECT_ICONS;
			format->flags |= LFORMATF_TEMP_ICONS;
		}
	}
}
