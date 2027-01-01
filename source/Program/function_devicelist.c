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
#include "linux_places.h"
#ifdef DOPUS_AXRT
	#include <dopus/linux_mounts.h>
	#include "linux_path_text_host.h"
#endif

#ifndef __amigaos3__
	#pragma pack(2)
#endif
struct device_data
{
	char name[80];			// Disk name
	char full[8];			// Percent full string
	char free[27];			// Free space string
	char used[27];			// Used space string
	struct DosList *dos;	// DOS list pointer
	struct DateStamp date;	// Date
	short valid;			// Validating?
#ifdef DOPUS_AXRT
	char total[27];	 // Capacity string
	char fsys[16];	// File system (Linux: the type of the mount)
#else
	char fsys[6];			// File system
#endif
};
#ifndef __amigaos3__
	#pragma pack()
#endif

enum { ARG_NEW, ARG_FULL, ARG_BRIEF };

static void devlist_append_long(char *buffer, LONG value)
{
	char number[16];
	char *ptr;
	ULONG val;
	BOOL negative = 0;

	ptr = number + sizeof(number) - 1;
	*ptr = 0;

	if (value < 0)
	{
		negative = 1;
		val = (ULONG)(-(value + 1)) + 1;
	}
	else
		val = (ULONG)value;

	do
	{
		*--ptr = (char)('0' + (val % 10));
		val /= 10;
	} while (val);

	if (negative)
		*--ptr = '-';

	strcat(buffer, ptr);
}

static void devlist_append_column(char *buffer, LONG position)
{
	strcat(buffer, "\t\b");
	devlist_append_long(buffer, position);
	strcat(buffer, "\b");
}

// Full name of an assign target for the FULL list
static void devlist_lock_name(BPTR lock, char *buffer, long len)
{
#ifdef DOPUS_AXRT
	// By the volume of the Linux file system (ROOT:), not by the runtime's
	// internal device name (EMU:)
	if (!NameFromLock(lock, buffer, len))
		*buffer = 0;
#else
	DevNameFromLockDopus(lock, buffer, len);
#endif
}

#ifdef DOPUS_AXRT
	// The places of the device list are non-binding assigns (linux_places.c)
	#define DEVLIST_PLACE(type) ((type) == DLT_NONBINDING)
#else
	#define DEVLIST_PLACE(type) 0
#endif

#ifdef DOPUS_AXRT
// FULL list on Linux: a place shows its directory of the Linux file system,
// the type of the file system and the device it is on
// ("/home/user/Music  ext4 /dev/sda2")
static void devlist_linux_place(char *buffer, long len)
{
	char host[256], type[32], dev[96], text[400];

	if (!linux_mount_host_path(buffer, host, sizeof(host)))
		return;
	if (strlen(host) > 1 && host[strlen(host) - 1] == '/')
		host[strlen(host) - 1] = 0;
	stccpy(text, host, sizeof(text));
	if (linux_mount_of(host, dev, sizeof(dev), type, sizeof(type), 0, 0))
	{
		strcat(text, "  ");
		strcat(text, type);
		strcat(text, " ");
		strcat(text, dev);
	}
	stccpy(buffer, text, len);
}

// The type of the Linux file system a volume is on (the root of ROOT:, the
// directory of RAM Disk:); FALSE when it is no volume on Linux
static BOOL devlist_linux_fsys(const char *device_name, char *fsys, short len)
{
	char name[256], host[256];
	BPTR lock;
	BOOL ok = FALSE;

	if (!(lock = Lock((char *)device_name, ACCESS_READ)))
		return FALSE;
	if (NameFromLock(lock, name, sizeof(name)) && linux_mount_host_path(name, host, sizeof(host)))
		ok = linux_mount_of(host, 0, 0, fsys, len, 0, 0);
	UnLock(lock);
	return ok;
}

// The assigns of the device list in the order of the places (the list of the
// Environment, then the media), each with the rows of its paths behind it
static void devlist_sort_places(struct List *list)
{
	struct List sorted;
	struct Node *node, **order, *next;
	short index, count = 0;

	// Look each name up once. Each lookup locks and searches the table.
	if (!(order = AllocVec(PLACES_MAX * sizeof(*order), MEMF_CLEAR)))
		return;
	for (node = list->lh_Head; node->ln_Succ; node = node->ln_Succ)
	{
		if (node->ln_Type == 255 || (index = places_index((char *)(node + 1))) < 0)
			continue;
		order[index] = node;
		if (index >= count)
			count = index + 1;
	}
	NewList(&sorted);
	for (index = 0; index < count; ++index)
	{
		if (!(node = order[index]))
			continue;
		do
		{
			next = node->ln_Succ;
			Remove(node);
			AddTail(&sorted, node);
			node = next;
		} while (node->ln_Succ && node->ln_Type == 255);
	}
	FreeVec(order);

	// Rows without an assign, which none of the above took
	while ((node = RemHead(list)))
		AddTail(&sorted, node);
	while ((node = RemHead(&sorted)))
		AddTail(list, node);
}
#endif

// Room for the path of an assign in the FULL list, after its name (32)
#define DEVLIST_PATH_LEN 256

// FULL list: the directories of the assigns in list, after UnLockDosList().
// NameFromLock() sends a packet to a handler, which may need the DOS list
// itself (a disk change), so the scan under LockDosList() only marks the
// assigns with a lock (ln_Pri 1); a non-binding assign brings its path. The
// further directories of a multi-directory assign follow it as rows of their
// own (ln_Type 255).
static void devlist_assign_paths(struct List *list, APTR memory)
{
	struct Node *node, *last, *row;

	for (node = list->lh_Head; node->ln_Succ; node = last->ln_Succ)
	{
		struct DevProc *dvp = 0;
		char *path = (char *)(node + 1) + 32, name[DEVLIST_PATH_LEN];

		last = node;
		if (node->ln_Type == 255)
			continue;
		while (node->ln_Pri && (dvp = GetDeviceProc((char *)(node + 1), dvp)))
		{
			devlist_lock_name(dvp->dvp_Lock, name, sizeof(name));
			if (!*path)
				strcpy(path, name);
			else if ((row = AllocMemH(memory, sizeof(struct Node) + strlen(name) + 1)))
			{
				row->ln_Type = 255;
				strcpy((char *)(row + 1), name);
				Insert(list, row, last);
				last = row;
			}
			if (!(dvp->dvp_Flags & DVPF_ASSIGN))
				break;
		}
		FreeDeviceProc(dvp);
#ifdef DOPUS_AXRT
		devlist_linux_place(path, DEVLIST_PATH_LEN);
#endif
	}
}

// The buffer behind the list, if it has a handler. A panel of a dual lister that
// showed the device list from its start has no buffer behind the list
static DirBuffer *devicelist_custom_buffer(Lister *lister)
{
	DirBuffer *buffer = lister->old_buffer;

	return (buffer && *buffer->buf_CustomHandler) ? buffer : 0;
}

// DEVICELIST internal function
DOPUS_FUNC(function_devicelist)
{
	Lister *lister;
	short type;
	struct DosList *doslist, *list_entry;
	static short type_order[3] = {LDF_DEVICES, LDF_VOLUMES, LDF_ASSIGNS};
	DirEntry *add_after = 0;
	char device_name[80];
	struct List list[3];
	struct Node *node;
	DirBuffer *custom, *special;

	// New lister?
	if (instruction->funcargs && instruction->funcargs->FA_Arguments[ARG_NEW] &&
		!(handle->result_flags & FRESULTF_MADE_LISTER))
	{
		// Open new lister
		if ((lister = lister_new(0)))
		{
			ULONG init_flags = 0;

			// Set flag for devicelist if appropriate
			if (command->function == FUNC_DEVICELIST)
			{
				// Set device list flag
				lister->lister->lister.flags |= DLSTF_DEVICE_LIST;

				// Which sort of device-list?
				if (instruction->funcargs)
				{
					// Full?
					if (instruction->funcargs->FA_Arguments[ARG_FULL])
						lister->lister->lister.flags |= DLSTF_DEV_FULL;

					// Brief?
					else if (instruction->funcargs->FA_Arguments[ARG_BRIEF])
						lister->lister->lister.flags |= DLSTF_DEV_BRIEF;
				}
			}

			// Or cache list
			else
				lister->lister->lister.flags |= DLSTF_CACHE_LIST;

			if (environment->env->lister_options & LISTEROPTF_DUAL_DEFAULT)
				init_flags |= LISTERF_DUAL;

			// Tell it to open
			IPC_Command(lister->ipc, LISTER_INIT, init_flags, GUI->screen_pointer, 0, 0);
		}

		// Return, lister will generate its own list
		return 1;
	}

	// Get current lister
	if (!(lister = function_lister_current(&handle->source_paths)))
		return 1;

	// Make window into a "special" buffer
	{
		LONG title_id = (command->function == FUNC_BUFFERLIST) ? MSG_BUFFER_LIST : MSG_DEVICE_LIST;

		IPC_Command(lister->ipc,
					LISTER_SHOW_SPECIAL_BUFFER,
					title_id,
					0,
					0,
					(struct MsgPort *)-1);
	}

	// Not cur_buffer: a click may show the other panel of a dual lister meanwhile
	special = lister->special_buffer;

	// Does lister have a handler?
	custom = devicelist_custom_buffer(lister);

	// Set "device list" flag
	DOPUS_ATOMIC_OR(lister->flags, LISTERF_DEVICE_LIST);

	// Clear flag
	special->flags &= ~DWF_VALID;
	special->more_flags &= ~(DWF_DEVICE_LIST | DWF_DEV_FULL | DWF_DEV_BRIEF | DWF_CACHE_LIST);

	// Buffer list?
	if (command->function == FUNC_BUFFERLIST)
	{
		DirBuffer *buffer;
		Att_List *list;

		// Mark as a cache list
		special->more_flags |= DWF_CACHE_LIST;

		// Create temporary list
		if ((list = Att_NewList(0)))
		{
			Att_Node *node;
			DirEntry *entry = 0;

			// Lock buffer list
			lock_listlock(&GUI->buffer_list, FALSE);

			// Go through buffers
			for (buffer = (DirBuffer *)GUI->buffer_list.list.lh_Head; buffer->node.ln_Succ;
				 buffer = (DirBuffer *)buffer->node.ln_Succ)
			{
				// Valid directory?
				if (buffer->flags & DWF_VALID)
				{
					char *ptr;

					// Looking for custom buffer?
					if (custom)
					{
						// If this buffer doesn't match the handler, we ignore it
						if (stricmp(custom->buf_CustomHandler, buffer->buf_CustomHandler) != 0)
							continue;

						// Or, if the lister doesn't match the handler, we ignore it
						else if (custom->buf_OwnerLister != buffer->buf_OwnerLister)
							continue;
					}

					// Otherwise, if this is a custom buffer we ignore it
					else if (*buffer->buf_CustomHandler)
						continue;

					// Copy path, strip /
					strcpy(handle->work_buffer, buffer->buf_Path);
					if (*(ptr = handle->work_buffer + strlen(handle->work_buffer) - 1) == '/')
						*ptr = 0;

					// Add to list
					if (handle->work_buffer[0])
						Att_NewNode(list, handle->work_buffer, (IPTR)buffer, ADDNODE_SORT | ADDNODE_EXCLUSIVE);
				}
			}

			// Unlock buffer list
			unlock_listlock(&GUI->buffer_list);

			// Go through sorted list
			for (node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
			{
				// Add entry
				buffer_lock(special, TRUE);
				if ((entry = add_file_entry(special,
											create_file_entry(special,
															  0,
															  FilePart(node->node.ln_Name),
															  -1,
															  0,
															  0,
															  0,
															  0,
															  SUBENTRY_BUFFER,
															  node->node.ln_Name,
															  0,
															  0),
											entry)))
				{
					// set userdata to point to buffer
					entry->de_UserData = (IPTR)node->data;
				}
				buffer_unlock(special);
			}

			// Free temporary list
			Att_RemList(list, 0);
		}
	}

	// Device list
#ifdef DOPUS_AXRT
	// The Linux file system and places instead of the runtime's devices and assigns
	else if ((places_sync(), doslist = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ)))
#else
	else if ((doslist = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ)))
#endif
	{
		short max_name_width = 0, max_dev_width = 0, max_full_width = 0, max_free_width = 0, max_used_width = 0,
			  need_vol = 0;
#ifdef DOPUS_AXRT
		short max_total_width = 0;
#endif
		char *dev_format, *asn_format, *dev_val_format;
		char dev_format_buf[256], dev_val_format_buf[128], asn_format_buf[128];
		short asn_first_x, asn_multi_x;
		BOOL full = 0, brief = 0;
		short num;

		// Mark as a device list
		special->more_flags |= DWF_DEVICE_LIST;

		// Which sort of device-list?
		if (instruction->funcargs)
		{
			// Full?
			if (instruction->funcargs->FA_Arguments[ARG_FULL])
			{
				full = 1;
				special->more_flags |= DWF_DEV_FULL;
			}

			// Brief?
			else if (instruction->funcargs->FA_Arguments[ARG_BRIEF])
			{
				brief = 1;
				special->more_flags |= DWF_DEV_BRIEF;
			}
		}

		// Brief device list?
		if (brief)
			num = 2;
		else
			num = 3;

		// Go through the types of entries
		for (type = 0; type < num; type++)
		{
			// Initialise list
			NewList(&list[type]);

			// Scan list
			list_entry = doslist;
			while ((list_entry = NextDosEntry(list_entry, type_order[type])))
			{
				// Valid device?
				if (list_entry->dol_Type == DLT_DIRECTORY || list_entry->dol_Task ||
					DEVLIST_PLACE(list_entry->dol_Type))
				{
					// Convert name
					BtoCStr(list_entry->dol_Name, device_name, 32);
#ifdef DOPUS_AXRT
					if (!places_shown(type_order[type], list_entry, device_name))
						continue;
#endif
					strcat(device_name, ":");

					// Create entry; an assign of the FULL list has room for its
					// path (devlist_assign_paths())
					if ((node = AllocMemH(handle->entry_memory,
										  sizeof(struct Node) + 32 + ((full && type == 2) ? DEVLIST_PATH_LEN : 1))))
					{
						node->ln_Type = list_entry->dol_Type;
						strcpy((char *)(node + 1), device_name);
						if (full && type == 2 && DEVLIST_PLACE(list_entry->dol_Type))
							stccpy((char *)(node + 1) + 32,
								   (char *)list_entry->dol_misc.dol_assign.dol_AssignName,
								   DEVLIST_PATH_LEN);
						else
							node->ln_Pri = (full && type == 2);
						AddTail(&list[type], node);
					}
				}
			}
		}

		// Unlock DOS list
		UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
		if (full)
			devlist_assign_paths(&list[2], handle->entry_memory);
#ifdef DOPUS_AXRT
		if (num > 2)
			devlist_sort_places(&list[2]);
#endif

		// Go through the lists to get maximum name width
		for (type = 0; type < num; type++)
		{
			// Go through the list we created
			for (node = list[type].lh_Head; node->ln_Succ; node = node->ln_Succ)
			{
				// Device or volume?
				if (type == 0 || type == 1)
				{
					D_S(struct InfoData, info)
					struct DevProc *proc;
					struct DosList *dos;
					struct device_data *data;
					LONG res = 0;

					// Get device process
					if (!(proc = GetDeviceProc((char *)(node + 1), 0)))
						continue;

						// Get current information, check it's valid
#ifdef __AROS__
					if (((struct Library *)DOSBase)->lib_Version < 50)
					{
						// res=Info(proc->dvp_Lock,info);
						BPTR lock;
						if ((lock = Lock((char *)(node + 1), SHARED_LOCK)))
						{
							res = Info(lock, info);
							UnLock(lock);
						}
					}
					else
#endif
						res = DoPkt(proc->dvp_Port, ACTION_DISK_INFO, (SIPTR)MKBADDR(info), 0, 0, 0, 0);

					if (!res || !(dos = (struct DosList *)BADDR(info->id_VolumeNode)) ||
						info->id_DiskType == ID_NO_DISK_PRESENT || info->id_DiskType == ID_UNREADABLE_DISK ||
						info->id_DiskType == ID_NOT_REALLY_DOS || info->id_DiskType == ID_KICKSTART_DISK)
					{
						// Free device process and proceed to next entry
						FreeDeviceProc(proc);
						continue;
					}

					// If this is a volume, see if we already have it in the list
					if (type == 1)
					{
						struct Node *test;
						struct device_data *data;

						// Go through device list
						for (test = list[0].lh_Head; test->ln_Succ; test = test->ln_Succ)
						{
							// Get device data
							if ((data = (struct device_data *)test->ln_Name))
							{
								// Compare dos list pointer
								if (data->dos == dos)
									break;
							}
						}

						// Did it exist?
						if (test->ln_Succ)
						{
							// Free device process and proceed to next entry
							FreeDeviceProc(proc);
							continue;
						}
					}

					// Allocate some data
					if ((data = AllocMemH(handle->entry_memory, sizeof(struct device_data))))
					{
						short len;

						// Convert name, store doslist pointer
						BtoCStr(dos->dol_Name, data->name, 32);
						data->dos = dos;
#ifdef DOPUS_AXRT
						// ROOT: is the root of Linux, not its user root
						if (!stricmp((char *)(node + 1), "ROOT:"))
							strcat(data->name, PATHTEXT_ROOT_MARK);
#endif

						// Save date
						data->date = dos->dol_misc.dol_volume.dol_VolumeDate;

						// Is disk validating?
						if (info->id_DiskState == ID_VALIDATING)
						{
							data->valid = 1;
						}

						// Nope, it's ok
						else
						{
							ULONG disktype;

							// Get percent used. Widen through ULONG (not via direct (UQUAD)
							// sign-extension) and cap at 100% so misbehaving filesystems that
							// report id_NumBlocksUsed > id_NumBlocks don't produce "1208%".
							if (info->id_NumBlocks == 0)
							{
								strcpy(data->full, "100");
							}
							else
							{
#ifdef USE_64BIT
								UQUAD u_used = (UQUAD)(ULONG)info->id_NumBlocksUsed;
								UQUAD u_num = (UQUAD)(ULONG)info->id_NumBlocks;
								UQUAD percent;
								if (u_used > u_num)
									u_used = u_num;
								percent = (u_used * 100) / u_num;
								if (percent > 100)
									percent = 100;
								lsprintf(data->full, "%lu", (ULONG)percent);
#else
								ULONG u_used = (ULONG)info->id_NumBlocksUsed;
								ULONG u_num = (ULONG)info->id_NumBlocks;
								ULONG percent;
								if (u_used > u_num)
									u_used = u_num;
								percent = UMult32(u_used, 100) / u_num;
								if (percent > 100)
									percent = 100;
								lsprintf(data->full, "%lu", percent);
#endif
							}

							// Get space free and used. If the filesystem reports
							// id_NumBlocksUsed > id_NumBlocks (seen on amiberry
							// directory-mounts whose host-reported values are
							// inconsistent), subtraction wraps to a 64-bit garbage
							// value that would render as tens of terabytes. Show
							// "?" in that case rather than a nonsense size.
							if ((ULONG)info->id_NumBlocksUsed > (ULONG)info->id_NumBlocks)
							{
								strcpy(data->free, "?");
								strcpy(data->used, "?");
#ifdef DOPUS_AXRT
								strcpy(data->total, "?");
#endif
							}
							else
							{
#ifdef USE_64BIT
								UQUAD tmp;
								tmp = ((UQUAD)(ULONG)info->id_NumBlocks - (UQUAD)(ULONG)info->id_NumBlocksUsed) *
									  (UQUAD)(ULONG)info->id_BytesPerBlock;
								BytesToString64(
									&tmp,
									data->free,
									sizeof(data->free),
									1,
									(environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
								tmp = (UQUAD)(ULONG)info->id_NumBlocksUsed * (UQUAD)(ULONG)info->id_BytesPerBlock;
								BytesToString64(
									&tmp,
									data->used,
									sizeof(data->used),
									1,
									(environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
	#ifdef DOPUS_AXRT
								// The capacity beside free and used space
								tmp = (UQUAD)(ULONG)info->id_NumBlocks * (UQUAD)(ULONG)info->id_BytesPerBlock;
								BytesToString64(
									&tmp,
									data->total,
									sizeof(data->total),
									1,
									(environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
	#endif
#else
								BytesToString(
									((ULONG)info->id_NumBlocks - (ULONG)info->id_NumBlocksUsed) * (ULONG)info->id_BytesPerBlock,
									data->free,
									1,
									(environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
								BytesToString(
									(ULONG)info->id_NumBlocksUsed * (ULONG)info->id_BytesPerBlock,
									data->used,
									1,
									(environment->env->settings.date_flags & DATE_1000SEP) ? GUI->decimal_sep : 0);
#endif
							}

							// Check widths
							if ((len = lister_get_length(lister, data->full)) > max_full_width)
								max_full_width = len;
							if ((len = lister_get_length(lister, data->free)) > max_free_width)
								max_free_width = len;
							if ((len = lister_get_length(lister, data->used)) > max_used_width)
								max_used_width = len;
#ifdef DOPUS_AXRT
							if ((len = lister_get_length(lister, data->total)) > max_total_width)
								max_total_width = len;
#endif

							// Get disk type from DOS list if it's set
							disktype = dos->dol_misc.dol_volume.dol_DiskType;

							// If it's not, get it from Info
							if (!disktype)
								disktype = info->id_DiskType;

#ifdef DOPUS_AXRT
							// Linux: the type of the file system of the mount
							// (the runtime calls every volume DOS0)
							if (!devlist_linux_fsys((char *)(node + 1), data->fsys, sizeof(data->fsys)))
#endif
							{
								// Get filesystem string
								data->fsys[0] = (char)((disktype >> 24) & 0xff);
								data->fsys[1] = (char)((disktype >> 16) & 0xff);
								data->fsys[2] = (char)((disktype >> 8) & 0xff);

								// Last character might be either a number or a letter
								data->fsys[3] = (char)(disktype & 0xff);
								if (data->fsys[3] < 10)
									data->fsys[3] += '0';
								data->fsys[4] = 0;
							}
						}

						// Store pointer to data
						node->ln_Name = (char *)data;

						// Check widths
						if ((len = lister_get_length(lister, data->name)) > max_name_width)
							max_name_width = len;
						if (type == 0 && (len = lister_get_length(lister, (char *)(node + 1))) > max_dev_width)
							max_dev_width = len;
						else if (type != 0)
							need_vol = 1;
					}

					// Unlock device process
					FreeDeviceProc(proc);
				}

				// Assign
				else
				{
					short len;

					// Check name width
					if (node->ln_Type != 255 && (len = lister_get_length(lister, (char *)(node + 1))) > max_name_width)
						max_name_width = len;
				}
			}
		}

		// Get format string pointers
		dev_format = dev_format_buf;
		dev_val_format = dev_val_format_buf;
		asn_format = asn_format_buf;

		// Need to use volume string in device list?
		if (need_vol)
		{
			// Check maximum device width against volume string
			if (max_dev_width < (type = lister_get_length(lister, GetString(&locale, MSG_VOLUME))))
				max_dev_width = type;
			else
				need_vol = 0;
		}

		// Build format strings
		{
			short name_w, dev_w, full_w, free_w, used_w, pad;
#ifdef DOPUS_AXRT
			short total_w;
#endif

			// Calculate column positions
			name_w = max_name_width + (pad = lister_get_length(lister, "   "));
			dev_w = name_w + max_dev_width + ((need_vol) ? pad : (lister_get_length(lister, "()") + pad));
			full_w = dev_w + max_full_width + lister_get_length(lister, "% , ") +
					 lister_get_length(lister, GetString(&locale, MSG_FULL));
			free_w = full_w + max_free_width + lister_get_length(lister, " , ") +
					 lister_get_length(lister, GetString(&locale, MSG_FREE));
#ifdef DOPUS_AXRT
			// Linux: the capacity follows the used space
			used_w = free_w + max_used_width + lister_get_length(lister, " , ") +
					 lister_get_length(lister, GetString(&locale, MSG_USED));
			total_w = used_w + max_total_width + pad + lister_get_length(lister, GetString(&locale, MSG_DEVICE_TOTAL));
#else
			used_w = free_w + max_used_width + pad + lister_get_length(lister, GetString(&locale, MSG_USED));
#endif

			// Build format for main device list. Do this without RawDoFmt
			// because AROS x64 can consume literal "%%s" fragments as
			// format arguments when building a second-stage format string.
			strcpy(dev_format, "%s");
			devlist_append_column(dev_format, name_w);
			strcat(dev_format, "%s");
			devlist_append_column(dev_format, dev_w);
			strcat(dev_format, "%s%% ");
			strcat(dev_format, GetString(&locale, MSG_FULL));
			strcat(dev_format, ",");
			devlist_append_column(dev_format, full_w);
			strcat(dev_format, "%s ");
			strcat(dev_format, GetString(&locale, MSG_FREE));
			strcat(dev_format, ",");
			devlist_append_column(dev_format, free_w);
			strcat(dev_format, "%s ");
			strcat(dev_format, GetString(&locale, MSG_USED));
#ifdef DOPUS_AXRT
			strcat(dev_format, ",");
			devlist_append_column(dev_format, used_w);
			strcat(dev_format, "%s ");
			strcat(dev_format, GetString(&locale, MSG_DEVICE_TOTAL));
			devlist_append_column(dev_format, total_w);
#else
			devlist_append_column(dev_format, used_w);
#endif
			strcat(dev_format, "[%s]");

			// Used if a device is being validated
			strcpy(dev_val_format, "%s");
			devlist_append_column(dev_val_format, name_w);
			strcat(dev_val_format, "%s");
			devlist_append_column(dev_val_format, dev_w);
			strcat(dev_val_format, GetString(&locale, MSG_VALIDATING));

			// Used for assign list
			strcpy(asn_format, "%s");
			devlist_append_column(asn_format, name_w);
			strcat(asn_format, GetString(&locale, MSG_ASSIGN));

			// Get assign coordinates
			asn_first_x = dev_w;
			asn_multi_x = dev_w - lister_get_length(lister, "+ ");
		}

		// Go through the lists again to build device list
		for (type = 0; type < num; type++)
		{
			DirEntry *last_entry = 0;

			// Go through the list we created
			for (node = list[type].lh_Head; node->ln_Succ; node = node->ln_Succ)
			{
				char *comment = 0;
				struct DateStamp *date = 0;

				// Device?
				if (type == 0 || type == 1)
				{
					struct device_data *data;

					// Valid data entry?
					if ((data = (struct device_data *)node->ln_Name))
					{
						char buf[120];

						// Build device name
						if (type == 0)
						{
							buf[0] = '(';
							stccpy(buf + 1, (char *)(node + 1), sizeof(buf) - 1);
							if (buf[1])
								buf[strlen(buf) - 1] = ')';
						}
						else
							strcpy(buf, GetString(&locale, MSG_VOLUME));

						// Valid?
						if (!data->valid)
						{
							// Build display string
							lsprintf(handle->work_buffer,
									 dev_format,
									 (IPTR)data->name,
									 (IPTR)buf,
									 (IPTR)data->full,
									 (IPTR)data->free,
									 (IPTR)data->used,
#ifdef DOPUS_AXRT
									 (IPTR)data->total,
#endif
									 (IPTR)data->fsys);
						}

						// Validating
						else
						{
							// Build display string
							lsprintf(handle->work_buffer, dev_val_format, (IPTR)data->name, (IPTR)buf);
						}

						// Use device name as comment
						comment = data->name;

						// Get date pointer
						date = &data->date;
					}

					// No valid entry, continue to next
					else
						continue;
				}

				// Assign
				else
				{
					// Multi-directory assign?
					if (node->ln_Type == 255)
					{
						handle->work_buffer[0] = 0;
						devlist_append_column(handle->work_buffer, asn_multi_x);
						strcat(handle->work_buffer, "+ ");
						strcat(handle->work_buffer, (char *)(node + 1));
						if ((comment = AllocMemH(handle->entry_memory, strlen((char *)(node + 1)) + 1)))
							strcpy(comment, (char *)(node + 1));
					}

					// Build display string
					else
					{
						lsprintf(handle->work_buffer, asn_format, (IPTR)(char *)(node + 1));
						if (full)
						{
							devlist_append_column(handle->work_buffer, asn_first_x);
							strcat(handle->work_buffer, ((char *)(node + 1)) + 32);
						}
					}
				}

#ifdef DOPUS_AXRT
				// The assigns keep the order of the places: add_file_entry()
				// sorts a device entry by its name, unless it comes after
				// the last entry of the list
				if (type == 2 && node->ln_Type != 255)
				{
					add_after = (DirEntry *)special->entry_list.mlh_TailPred;
					if (!add_after->de_Node.dn_Pred)
						add_after = 0;
				}
#endif

				// Create an entry for this node; the lister may read its list meanwhile
				buffer_lock(special, TRUE);
				last_entry = add_file_entry(special,
											create_file_entry(special,
															  0,
															  (char *)(node + 1),
															  (node->ln_Type == DLT_DIRECTORY || node->ln_Type == 255 ||
															   DEVLIST_PLACE(node->ln_Type))
																  ? DLT_DIRECTORY
																  : DLT_DEVICE,
															  ENTRY_DEVICE,
															  date,
															  comment,
															  0,
															  (node->ln_Type == 255) ? SUBENTRY_BUFFER : 0,
															  handle->work_buffer,
															  0,
															  0),
											(node->ln_Type == 255 && last_entry) ? last_entry : add_after);
				buffer_unlock(special);
			}

			// Find entry at the end of the list
			add_after = (DirEntry *)special->entry_list.mlh_TailPred;
			if (!add_after->de_Node.dn_Pred)
				add_after = 0;
		}
	}

	// Get icons
	if (lister->flags & LISTERF_VIEW_ICONS || lister->flags & LISTERF_ICON_ACTION)
		lister_get_icons(handle, lister, 0, GETICONSF_CLEAN | GETICONSF_NO_REFRESH);

	return 1;
}
