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

/*
	icon.c for icon.module

	gjp  Nov 99 changes for V44 icon library etc
	68.15

	68.16 - fixed problem with copying of icon type when dupdiskobject


*/

#include "icon.h"
#include <dopus/bounded_string.h>
#ifdef DOPUS_AXRT
	#include "icon_disk_linux.h"
	#include "icon_amiga_linux.h"
	#include "icon_info_host.h"
	#include <dopus/linux_mounts.h>
	#include <Program/linux_mime_host.h>
	#include <Program/linux_places.h>
	#include <Program/linux_places_host.h>
	#include "../../Library/linux_dialog.h"
	#include "../../Library/linux_dialog_host.h"
	#include <dopus/linux_frames.h>
#endif

#if defined(__MORPHOS__)
/* MOS-only alpha blit API lives in cybergraphics.library; P96 has no equivalent. */
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#endif
#include <proto/newicon.h>
#include <libraries/newicon.h>

void icon_drop_44(icon_data *data, int x, int y);
BOOL icon_save_44(icon_data *data, char *save_name, BOOL err);

// Low bit of mod_data: 0=remap, 1=no-remap.  ICON_USE_WBINFO_FLAG (1<<16, in
// libraries/dopus5.h) tells us the user opted into OS WBInfo() in the GUI.
// 0x96604497 is a special sentinel passed by the WBInfo() patch path to
// prevent infinite recursion; it has bit 16 clear so naturally disables WBInfo
// for that call.
#define ICON_REMAP 0
#define ICON_NO_REMAP 1

#define AREA_TYPE_ICON_IMAGE 1
#define AREA_TYPE_ICON_TOOLTYPES 2

int LIBFUNC L_Module_Entry(REG(a0, struct List *files),
						   REG(a1, struct Screen *screen),
						   REG(a2, IPCData *ipc),
						   REG(a3, IPCData *main_ipc),
						   REG(d0, IPTR mod_id),
						   REG(d1, IPTR mod_data))
{
	icon_data *data;
	struct Node *node;
	struct Process *proc;
	APTR wsave;
	struct Message *msg;

	// Allocate data
	if (!(data = AllocVec(sizeof(icon_data), MEMF_CLEAR)))
		return 0;

	data->timer = AllocTimer(UNIT_VBLANK, 0);

	// Create message ports
	if ((data->app_port = CreateMsgPort()) && (data->notify_port = CreateMsgPort()))
	{
		// Add notify request
		if ((data->notify_req = AddNotifyRequest(DN_APP_WINDOW_LIST, 0, data->notify_port)))
		{
			// Store IPC pointer
			data->ipc = ipc;
			data->main_ipc = main_ipc;
			data->screen = screen;

			// Get decimal separator
			if (locale->li_Locale)
				data->decimal_sep = locale->li_Locale->loc_GroupSeparator[0];
			else
				data->decimal_sep = ',';

			// Get process, save error pointer
			proc = (struct Process *)FindTask(0);
			wsave = proc->pr_WindowPtr;

			// Initialise popup menus
			NewList((struct List *)&data->menu);
			data->menu.locale = locale;

			data->dropmenu.locale = locale;
			data->dropmenu.flags = POPUPMF_STICKY;

			// Want to remap?  Test only the low bit so additional flags
			// (e.g. ICON_USE_WBINFO_FLAG) don't disturb the existing logic.
			if (!(mod_data & ICON_NO_REMAP))
				data->remap = 1;

			// Initialise menu items
			data->menu_items[IIM_EDIT].item_name = (IPTR)MSG_EDIT;
			data->menu_items[IIM_EDIT].id = MENU_ICON_EDIT;
			data->menu_items[IIM_EDIT].flags = POPUPF_LOCALE;
			data->menu_items[IIM_PICK_EDITOR].item_name = (IPTR)MSG_PICK_EDITOR;
			data->menu_items[IIM_PICK_EDITOR].id = MENU_ICON_PICK_EDITOR;
			data->menu_items[IIM_PICK_EDITOR].flags = POPUPF_LOCALE;
			data->menu_items[IIM_BARN1].item_name = POPUP_BARLABEL;
			data->menu_items[IIM_DISK].item_name = (IPTR)MSG_ICON_DEVICE;
			data->menu_items[IIM_DISK].id = MENU_DISK;
			data->menu_items[IIM_DISK].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_DRAWER].item_name = (IPTR)MSG_ICON_DRAWER;
			data->menu_items[IIM_DRAWER].id = MENU_DRAWER;
			data->menu_items[IIM_DRAWER].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_TOOL].item_name = (IPTR)MSG_ICON_TOOL;
			data->menu_items[IIM_TOOL].id = MENU_TOOL;
			data->menu_items[IIM_TOOL].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_PROJECT].item_name = (IPTR)MSG_ICON_PROJECT;
			data->menu_items[IIM_PROJECT].id = MENU_PROJECT;
			data->menu_items[IIM_PROJECT].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_GARBAGE].item_name = (IPTR)MSG_ICON_GARBAGE;
			data->menu_items[IIM_GARBAGE].id = MENU_GARBAGE;
			data->menu_items[IIM_GARBAGE].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_BAR0].item_name = POPUP_BARLABEL;
			data->menu_items[IIM_BORDERLESS].item_name = (IPTR)MSG_BORDER_MENU;
			data->menu_items[IIM_BORDERLESS].id = MENU_BORDERLESS;
			data->menu_items[IIM_BORDERLESS].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_LABEL].item_name = (IPTR)MSG_LABEL_MENU;
			data->menu_items[IIM_LABEL].id = MENU_NO_LABEL;
			data->menu_items[IIM_LABEL].flags = POPUPF_LOCALE | POPUPF_CHECKIT;
			data->menu_items[IIM_BAR1].item_name = POPUP_BARLABEL;

			data->menu_items[IIM_STRIP_NEWICONS].item_name = (IPTR)MSG_STRIP_NEWICONS;
			data->menu_items[IIM_STRIP_NEWICONS].id = MENU_STRIP_NEWICONS;
			data->menu_items[IIM_STRIP_NEWICONS].flags = POPUPF_LOCALE | POPUPF_DISABLED;

			data->menu_items[IIM_STRIP_OLD].item_name = (IPTR)MSG_STRIP_OLD;
			data->menu_items[IIM_STRIP_OLD].id = MENU_STRIP_OLD;
			data->menu_items[IIM_STRIP_OLD].flags = POPUPF_LOCALE | POPUPF_DISABLED;
			data->menu_items[IIM_BAR2].item_name = POPUP_BARLABEL;
			data->menu_items[IIM_NEWICONS].item_name = (IPTR)MSG_NEWICONS;
			data->menu_items[IIM_NEWICONS].id = MENU_NEWICONS;
			data->menu_items[IIM_NEWICONS].flags = POPUPF_LOCALE | POPUPF_CHECKIT | POPUPF_CHECKED | POPUPF_DISABLED;
			data->menu_items[IIM_OLDICONS].item_name = (IPTR)MSG_OLDICONS;
			data->menu_items[IIM_OLDICONS].id = MENU_OLDICONS;
			data->menu_items[IIM_OLDICONS].flags = POPUPF_LOCALE | POPUPF_CHECKIT | POPUPF_DISABLED;

			// Add items to menu
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_EDIT]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_PICK_EDITOR]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_BARN1]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_DISK]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_DRAWER]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_TOOL]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_PROJECT]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_GARBAGE]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_BAR0]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_BORDERLESS]);
			AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_LABEL]);

			if (NewIconBase)
			{
				// Add 'show' items to menu
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_BAR2]);
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_NEWICONS]);
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_OLDICONS]);

				// Add 'strip' items to menu
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_BAR1]);
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_STRIP_NEWICONS]);
				AddTail((struct List *)&data->menu, (struct Node *)&data->menu_items[IIM_STRIP_OLD]);
			}

			// Initialise dropmenu items
			data->dropmenu_items[IDM_OLDICONS].item_name = (IPTR)MSG_COPY_OLDICON;
			data->dropmenu_items[IDM_OLDICONS].id = MENU_COPY_OLDICON;
			data->dropmenu_items[IDM_OLDICONS].flags = POPUPF_LOCALE;
			data->dropmenu_items[IDM_NEWICONS].item_name = (IPTR)MSG_COPY_NEWICON;
			data->dropmenu_items[IDM_NEWICONS].id = MENU_COPY_NEWICON;
			data->dropmenu_items[IDM_NEWICONS].flags = POPUPF_LOCALE;
			data->dropmenu_items[IDM_BOTHICONS].item_name = (IPTR)MSG_COPY_BOTHICONS;
			data->dropmenu_items[IDM_BOTHICONS].id = MENU_COPY_BOTHICONS;
			data->dropmenu_items[IDM_BOTHICONS].flags = POPUPF_LOCALE;
			data->dropmenu_items[IDM_BAR].item_name = POPUP_BARLABEL;
			data->dropmenu_items[IDM_TOOLTYPES].item_name = (IPTR)MSG_COPY_TOOLTYPES;
			data->dropmenu_items[IDM_TOOLTYPES].id = MENU_COPY_TOOLTYPES;
			data->dropmenu_items[IDM_TOOLTYPES].flags = POPUPF_LOCALE;

			// Use Workbench.library info routine?  The 0x96604497 magic comes
			// from wb.c's WBInfo() patch and explicitly opts out so we don't
			// recurse.  The user's preference is now passed in via the caller
			// (DISPOPTF_USE_WBINFO -> ICON_USE_WBINFO_FLAG bit on mod_data).
			if (mod_data != 0x96604497 && WorkbenchBase && WorkbenchBase->lib_Version >= 39 &&
				(mod_data & ICON_USE_WBINFO_FLAG))
				data->wb_info = 1;

			// Set up editor
			if (GetVar("dopus/Icon Editor", data->edit_command, 256, GVF_GLOBAL_ONLY) > 0)
			{
				char *p;

				// Starts with number?
				if (isdigit(*data->edit_command))
				{
					data->use_iconedit = atoi(data->edit_command);
					for (p = data->edit_command; isdigit(*p); ++p)
						;

					// Edit command follows?
					if (*p && *(p + 1))
						memmove(data->edit_command, p + 1, strlen(p));

					else
						*data->edit_command = 0;
				}
				else
					*data->edit_command = 0;
			}
			else
				*data->edit_command = 0;

			// Default editor settings if none saved
			if (!*data->edit_command)
			{
				strcpy(data->edit_command, "Sys:Tools/IconEdit");
				data->use_iconedit = 1;
			}

			// Go through files
			for (node = files->lh_Head; node->ln_Succ; node = node->ln_Succ)
			{
				// Do info on this file
				if (!(node->ln_Type = icon_info(data, node->ln_Name, node->ln_Succ->ln_Succ)))
					break;
			}

			// Restore error pointer
			proc->pr_WindowPtr = wsave;

			// Clean up
			icon_free(data);

			// Close window
			closewindow(data);

			RemoveNotifyRequest(data->notify_req);
		}
	}

	// Free and flush notify port
	if (data->notify_port)
	{
		while ((msg = GetMsg(data->notify_port)))
			ReplyFreeMsg(msg);

		DeleteMsgPort(data->notify_port);
	}

	// Free and flush app port
	if (data->app_port)
	{
		while ((msg = GetMsg(data->app_port)))
			ReplyFreeMsg(msg);

		DeleteMsgPort(data->app_port);
	}

	FreeTimer(data->timer);

	// Free data
	FreeVec(data);

	return 0;
}

// close window
void closewindow(icon_data *data)
{
	if (data)
	{
		// Remove AppWindow
		if (data->app_window)
		{
			RemoveAppWindow(data->app_window);
			data->app_window = 0;
		}

		// Close window
		CloseConfigWindow(data->window);
		data->window = 0;

		// Free lists
		Att_RemList(data->prot_list, 0);
		Att_RemList(data->tool_list, 0);
		data->prot_list = 0;
		data->tool_list = 0;
	}
}

// Free icon data
void icon_free(icon_data *data)
{
	if (data)
	{
		// Free icon
		if (data->icon)
		{
			// Free remapping
			RemapIcon(data->icon, (data->window) ? data->window->WScreen : 0, 1);

			// Free icon
			FreeCachedDiskObject(data->icon);
			data->icon = 0;
		}

		// Free new oldicon
		if (data->new_oldicon)
		{
			if (data->new_oldicon == data->new_newicon)
				data->new_newicon = 0;

			// Free remapping
			RemapIcon(data->new_oldicon, (data->window) ? data->window->WScreen : 0, 1);

			// Free icon
			FreeCachedDiskObject(data->new_oldicon);
			data->new_oldicon = 0;
		}

		// Free new newicon
		if (data->new_newicon)
		{
			// Free remapping
			RemapIcon(data->new_newicon, (data->window) ? data->window->WScreen : 0, 1);

			// Free icon
			FreeCachedDiskObject(data->new_newicon);
			data->new_newicon = 0;
		}
	}
}

// build window title
void build_title(icon_data *data)
{
	char *tmp;

	data->title[0] = 0;
	if (!(tmp = AllocVec(1024, MEMF_CLEAR)))
		return;

	// Build title
	lsprintf(tmp,
			 GetString(locale, MSG_ICON_TITLE),
			 (IPTR)(GetString(locale, data->icon_mode ? MSG_ICON_NEWICON : MSG_ICON_OLDICON)),
			 (IPTR)data->object_name,
			 (IPTR)GetString(locale, icon_type_labels[data->label + 1]));

	bounded_copy(data->title, sizeof(data->title), tmp);

	// Got an author?
	if (*data->author)
	{
		// Add to title buffer
		lsprintf(tmp, GetString(locale, MSG_AUTHOR), (IPTR)data->author);
		bounded_append(data->title, sizeof(data->title), tmp);
	}

	FreeVec(tmp);
}

// The euro quotes around the author of an icon: Latin-1 bytes, or UTF-8 on
// Linux, where tooltypes are UTF-8 text
#ifdef DOPUS_AXRT
	#define TOOLTYPE_QUOTE_LEN 2
static BOOL tooltype_quote(const char *text)
{
	return text[0] == '\xc2' && (text[1] == '\xab' || text[1] == '\xbb');
}
#else
	#define TOOLTYPE_QUOTE_LEN 1
static BOOL tooltype_quote(const char *text)
{
	return text[0] == '\xab' || text[0] == '\xbb';
}
#endif

static char *tooltype_skip_quotes(char *text)
{
	while (tooltype_quote(text))
		text += TOOLTYPE_QUOTE_LEN;
	return text;
}

// The author's name without the quotes and spaces at its end
static void tooltype_trim_author(char *author)
{
	size_t len = strlen(author);

	for (;;)
	{
		if (len > 0 && author[len - 1] == ' ')
			--len;
		else if (len >= TOOLTYPE_QUOTE_LEN && tooltype_quote(author + len - TOOLTYPE_QUOTE_LEN))
			len -= TOOLTYPE_QUOTE_LEN;
		else
			break;
	}
	author[len] = 0;
}

// Build tooltype list
void icon_build_tooltypes(icon_data *data)
{
	if ((data->tool_list = Att_NewList(LISTF_POOL)))
	{
		short num;
		Att_List *list_ptr = data->tool_list;

		// Any tooltypes?
		if (data->icon->do_ToolTypes)
		{
			// Go through tooltypes
			for (num = 0; data->icon->do_ToolTypes[num]; ++num)
			{
				// No author?
				if (!*data->author)
				{
					// Author string?
					if (tooltype_quote((char *)data->icon->do_ToolTypes[num]))
					{
						char *ptr;

						// Skip through
						ptr = tooltype_skip_quotes((char *)data->icon->do_ToolTypes[num]);

						// Find 'Icon by' string
						while (*ptr && strncmp(ptr, "Icon by ", 8) != 0)
							++ptr;

						// Found it?
						if (*ptr)
						{
							// Copy to buffer
							strncpy(data->author, ptr + 8, 127);
							data->author[127] = 0;

							// Strip trailing characters
							tooltype_trim_author(data->author);

							// Get next tooltype
							// continue;
						}
					}
				}

				// Add to list
				tooltype_newnode(list_ptr, data->icon->do_ToolTypes[num], 0, 0);
			}
		}
	}
}

// Build protection list
void icon_build_protlist(icon_data *data)
{
	short a;
	Att_Node *node;

	if ((data->prot_list = Att_NewList(0)))
	{
		// Go through 6 bits
		for (a = 0; a < 6; ++a)
		{
			// Create node
			if ((node = Att_NewNode(data->prot_list, GetString(locale, MSG_ICON_SCRIPT + a), a, 0)))
			{
				// Set selection flag
				if (data->fib.fib_Protection & protect_lookup[a])
				{
					if (a < 2)
						node->node.lve_Flags |= LVEF_SELECTED;
				}
				else if (a > 1)
					node->node.lve_Flags |= LVEF_SELECTED;
			}
		}

		// Add list to listview
		SetGadgetChoices(data->list, GAD_ICON_PROTECTION, data->prot_list);
	}
}

// Remap icon
void icon_remap(icon_data *data)
{
	// Remap icon
	if (RemapIcon(data->icon, data->window->WScreen, 0))
	{
		struct DiskObject *icon;
		// Has to be a valid old image too
		if ((icon = GetOriginalIcon(data->icon)) && icon->do_Gadget.Width > 1 && icon->do_Gadget.Height > 1)
		{
			// Both images available
			data->which_images = 1;

			// Enable old and new icon menu entries
			data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_NEWICONS].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_STRIP_OLD].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_STRIP_NEWICONS].flags &= ~POPUPF_DISABLED;
		}
		else
		{
			// Only newicon image available
			data->which_images = 2;
			data->icon_mode = 1;
		}
	}
	else
	{
		// Only original image available
		data->which_images = 0;

		// No newicon image present
		data->icon_mode = 0;
	}
}

// Disk icons show the volume or mount point containing Disk.info.
static void icon_object_path(icon_data *data, char *path)
{
	char *ptr;

	if (data->icon_type == WBDEVICE || data->icon_type == WBKICK)
		data->icon_type = WBDISK;

	// If this is a disk icon, strip away everything after the colon
	if (data->icon_type == WBDISK && (ptr = strchr(path, ':')) && !(strchr(ptr, '/')))
	{
		*(ptr + 1) = 0;
	}

#ifdef DOPUS_AXRT
	// Mounted media can be directories below an AxRT volume root.
	else if (data->icon_type == WBDISK && !stricmp((ptr = FilePart(path)), "Disk"))
		*ptr = 0;
#endif
}

BOOL icon_read_object(icon_data *data, char *path)
{
	BPTR lock;
	icon_object_path(data, path);

	// Get file information
#ifdef DOPUS_AXRT
	data->linux_fstype[0] = 0;
	data->linux_created[0] = 0;
#endif
	if ((lock = Lock(path, ACCESS_READ)))
	{
#ifdef USE_64BIT
		ExamineLock64(lock, (FileInfoBlock64 *)&data->fib);
#else
		Examine(lock, &data->fib);
#endif
		memset(&data->info, 0, sizeof(data->info));
		Info(lock, &data->info);
		data->disktype = data->info.id_VolumeNode
							 ? ((struct DosList *)BADDR(data->info.id_VolumeNode))->dol_misc.dol_volume.dol_DiskType
							 : data->info.id_DiskType;

		// Build object name
		strcpy(data->object_name, data->fib.fib_FileName);
		if (data->icon_type == WBDISK)
			strcat(data->object_name, ":");

		// Get object date
		if (data->icon_type == WBDISK)
		{
#ifdef DOPUS_AXRT
			char name[512], host[512], device[512], mountpoint[512];

			if (NameFromLock(lock, name, sizeof(name)) && linux_mount_host_path(name, host, sizeof(host)) &&
				linux_mount_of(host,
							   device,
							   sizeof(device),
							   data->linux_fstype,
							   sizeof(data->linux_fstype),
							   mountpoint,
							   sizeof(mountpoint)))
				icon_linux_disk_date(
					mountpoint, device, data->linux_fstype, data->linux_created, sizeof(data->linux_created));
#else
	#ifdef __AROS__
			if (((struct Library *)DOSBase)->lib_Version < 50)
			{
				struct DosList *dl;

				if ((dl = LockDosList(LDF_VOLUMES | LDF_READ)))
				{
					if ((dl = FindDosEntry(dl, data->object_name, LDF_VOLUMES)))
					{
						data->datetime.dat_Stamp = dl->dol_misc.dol_volume.dol_VolumeDate;
						// CopyMem(&dl->dol_misc.dol_volume.dol_VolumeDate, &data->datetime.dat_Stamp,
						// sizeof(data->datetime.dat_Stamp));
					}
					UnLockDosList(LDF_VOLUMES | LDF_READ);
				}
			}
			else
	#endif
				if (((struct FileLock *)BADDR(lock))->fl_Volume)
				data->datetime.dat_Stamp =
					((struct DeviceList *)BADDR(((struct FileLock *)BADDR(lock))->fl_Volume))->dl_VolumeDate;
#endif
		}
		else
			data->datetime.dat_Stamp = data->fib.fib_Date;

		data->datetime.dat_Format = FORMAT_DOS;
		data->datetime.dat_StrDate = data->datebuf;
		data->datetime.dat_StrTime = data->timebuf;

#ifdef DOPUS_AXRT
		if (data->icon_type != WBDISK)
#endif
			DateToStr(&data->datetime);

		UnLock(lock);
	}

	// Can't lock object
	else
	{
		stccpy(data->object_name, FilePart(path), sizeof(data->object_name));
		strcpy(data->datebuf, "???");
		data->timebuf[0] = 0;
	}

	return lock != 0;
}

int openwindow(icon_data *data, int next)
{
	char buf[80];
	short a;
	BOOL show_created = TRUE;
	BOOL found = icon_read_object(data, data->prog_name);

	// Clear author buffer
	data->author[0] = 0;

	// Build tooltype list
	icon_build_tooltypes(data);

	// Find type label
	for (data->label = 0; icon_type_labels[data->label]; data->label += 2)
		if (icon_type_labels[data->label] == data->icon_type)
			break;

	// Not matched?
	if (!icon_type_labels[data->label])
		data->label = 0;

	// Fill out new window
	data->new_win.parent = data->screen;
	data->new_win.dims = icon_windows[data->icon_type - 1];
#ifdef DOPUS_AXRT
	if (data->icon_type == WBDISK && !data->linux_created[0])
	{
		show_created = FALSE;
		data->new_win.dims = &icon_disk_compact_window;
	}
#endif
	data->new_win.locale = locale;
	data->new_win.port = 0;
	data->new_win.flags = WINDOW_SCREEN_PARENT | WINDOW_VISITOR | WINDOW_AUTO_KEYS | WINDOW_REQ_FILL;  //|WINDOW_SIMPLE;
	data->new_win.font = 0;

	if (data->icon_type != WBDISK)
		data->new_win.flags |= WINDOW_SIZE_BOTTOM;

	// Open icon window
	if (!(data->window = OpenConfigWindow(&data->new_win)))
		return 0;

	// limit to vertical sizing only
	WindowLimits(data->window, data->window->Width, data->window->Height, data->window->Width, -1);

	// Set window ID
	SetWindowID(data->window, 0, WINDOW_ICONINFO, (struct MsgPort *)data->ipc);

	// Done initial remap yet?
	if (!data->first_remap)
	{
		icon_remap(data);

		data->first_remap = 1;
	}

	build_title(data);
	SetWindowTitles(data->window, data->title, (STRPTR)-1);

	// Set error pointer
	((struct Process *)FindTask(0))->pr_WindowPtr = data->window;

	// Add AppWindow
	if (data->app_port)
		data->app_window = AddAppWindowA(0, 0, data->window, data->app_port, 0);

	// Add common objects
	data->list = AddObjectList(data->window, icon_info_objects);

	// Need next?
	if (next)
		AddObjectList(data->window, icon_info_next_object);

	// Popup menu type
	data->menu_items[IIM_DISK].flags &= ~POPUPF_CHECKED;
	data->menu_items[IIM_DRAWER].flags &= ~POPUPF_CHECKED;
	data->menu_items[IIM_TOOL].flags &= ~POPUPF_CHECKED;
	data->menu_items[IIM_PROJECT].flags &= ~POPUPF_CHECKED;
	data->menu_items[IIM_GARBAGE].flags &= ~POPUPF_CHECKED;

	// Tool/project objects
	if (data->icon_type == WBTOOL)
	{
		AddObjectList(data->window, icon_file_info_objects);
		AddObjectList(data->window, icon_toolproj_objects);
		AddObjectList(data->window, icon_tool_objects);
		data->menu_items[IIM_TOOL].flags |= POPUPF_CHECKED;
	}

	// Project objects
	if (data->icon_type == WBPROJECT)
	{
		AddObjectList(data->window, icon_file_info_objects);
		AddObjectList(data->window, icon_toolproj_objects);
		AddObjectList(data->window, icon_project_objects);
		data->menu_items[IIM_PROJECT].flags |= POPUPF_CHECKED;
	}

	// Drawer objects
	else if (data->icon_type == WBDRAWER)
	{
		AddObjectList(data->window, icon_toolproj_objects);
		AddObjectList(data->window, icon_tool_objects);
		data->menu_items[IIM_DRAWER].flags |= POPUPF_CHECKED;
	}

	// Garbage objects
	else if (data->icon_type == WBGARBAGE)
	{
		AddObjectList(data->window, icon_toolproj_objects);
		AddObjectList(data->window, icon_tool_objects);
		data->menu_items[IIM_GARBAGE].flags |= POPUPF_CHECKED;
	}

	// Disk objects
	else if (data->icon_type == WBDISK)
	{
		AddObjectList(data->window, icon_disk_objects);
		if (show_created)
		{
			AddObjectList(data->window, icon_disk_created_objects);
			AddObjectList(data->window, icon_disk_tool_objects);
		}
#ifdef DOPUS_AXRT
		else
			AddObjectList(data->window, icon_disk_compact_tool_objects);
#endif
		data->menu_items[IIM_DISK].flags |= POPUPF_CHECKED;
	}

	// Get icon image pointers
	data->image[0] = (struct Image *)data->icon->do_Gadget.GadgetRender;
	data->image[1] = (struct Image *)data->icon->do_Gadget.SelectRender;

	// Get icon display area
	GetObjectRect(data->list, GAD_ICON_IMAGE, &data->icon_area);
	data->icon_area.MinX += 2;
	data->icon_area.MinY++;
	data->icon_area.MaxX -= 2;
	data->icon_area.MaxY--;

	// Display icon
	data->image_num = 0;
	icon_switch_image(data, data->icon_mode);

	// Build protection list
	icon_build_protlist(data);

	// Blocks
	if (found)
		Itoa(data->fib.fib_NumBlocks, buf, data->decimal_sep);
	else
		strcpy(buf, "---");
	SetGadgetValue(data->list, GAD_ICON_BLOCKS, (IPTR)buf);

	// Bytes
	if (found)
#ifdef USE_64BIT
	{
		UQUAD size = GETFIBSIZE(&data->fib);
		ItoaU64(&size, buf, sizeof(buf), data->decimal_sep);
	}
#else
		Itoa(data->fib.fib_Size, buf, data->decimal_sep);
#endif
	SetGadgetValue(data->list, GAD_ICON_BYTES, (IPTR)buf);

	// Stack
	SetGadgetValue(
		data->list, GAD_ICON_STACK, (data->icon->do_StackSize == 0) ? STACK_DEFAULT : data->icon->do_StackSize);

	// Date
#ifdef DOPUS_AXRT
	if (data->icon_type == WBDISK)
	{
		if (show_created)
			SetGadgetValue(data->list, GAD_ICON_LAST_CHANGED, (IPTR)data->linux_created);
	}
	else
#endif
	{
		lsprintf(buf, "%s %s", (IPTR)data->datebuf, (IPTR)data->timebuf);
		SetGadgetValue(data->list, GAD_ICON_LAST_CHANGED, (IPTR)buf);
	}

	// Comment
	if (found)
		SetGadgetValue(data->list, GAD_ICON_COMMENT, (IPTR)data->fib.fib_Comment);
	else
		DisableObject(data->list, GAD_ICON_COMMENT, TRUE);

	// Location
	SetGadgetValue(data->list, GAD_ICON_LOCATION, (IPTR)data->path);

	// Default tool
	SetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL, (IPTR)data->icon->do_DefaultTool);

// Disk size
#ifdef USE_64BIT
	{
		UQUAD tmp = (UQUAD)data->info.id_NumBlocks * (UQUAD)data->info.id_BytesPerBlock;
		BytesToString64(&tmp, buf, sizeof(buf), 1, data->decimal_sep);
	}
#else
	BytesToString(data->info.id_NumBlocks * data->info.id_BytesPerBlock, buf, 1, data->decimal_sep);
#endif
	SetGadgetValue(data->list, GAD_ICON_SIZE, (IPTR)buf);

// Disk used
#ifdef USE_64BIT
	{
		UQUAD tmp = (UQUAD)data->info.id_NumBlocksUsed * (UQUAD)data->info.id_BytesPerBlock;
		BytesToString64(&tmp, buf, sizeof(buf), 1, data->decimal_sep);
	}
#else
	BytesToString(data->info.id_NumBlocksUsed * data->info.id_BytesPerBlock, buf, 1, data->decimal_sep);
#endif
	SetGadgetValue(data->list, GAD_ICON_USED, (IPTR)buf);

// Disk free
#ifdef USE_64BIT
	{
		UQUAD tmp =
			((UQUAD)data->info.id_NumBlocks - (UQUAD)data->info.id_NumBlocksUsed) * (UQUAD)data->info.id_BytesPerBlock;
		BytesToString64(&tmp, buf, sizeof(buf), 1, data->decimal_sep);
	}
#else
	BytesToString((data->info.id_NumBlocks - data->info.id_NumBlocksUsed) * data->info.id_BytesPerBlock,
				  buf,
				  1,
				  data->decimal_sep);
#endif
	SetGadgetValue(data->list, GAD_ICON_FREE, (IPTR)buf);

	// Disk type
#ifdef DOPUS_AXRT
	if (data->icon_type == WBDISK)
		SetGadgetValue(data->list, GAD_ICON_FILE_SYSTEM, (IPTR)(data->linux_fstype[0] ? data->linux_fstype : "---"));
	else
#endif
	{
		for (a = 0; filesystem_table[a]; a += 2)
		{
#warning on some os3 setup info.id_DiskType show OFS always, so we use doslists ones first.
			// Some OS3 setups report OFS in id_DiskType, so also check the DosList type.
			if (data->disktype == filesystem_table[a] || data->info.id_DiskType == filesystem_table[a])
				break;
		}
		SetGadgetValue(data->list, GAD_ICON_FILE_SYSTEM, (IPTR)GetString(locale, filesystem_table[a + 1]));
	}

	// Disk state
	switch (data->info.id_DiskState)
	{
	case ID_VALIDATING:
		SetGadgetValue(data->list, GAD_ICON_STATUS, (IPTR)GetString(locale, MSG_VALIDATING));
		break;

	case ID_WRITE_PROTECTED:
		SetGadgetValue(data->list, GAD_ICON_STATUS, (IPTR)GetString(locale, MSG_WRITE_PROTECTED));
		break;

	default:
		SetGadgetValue(data->list, GAD_ICON_STATUS, (IPTR)GetString(locale, MSG_READ_WRITE));
		break;
	}

	// Set tooltype list
	SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);

	// Fix tooltype gadgets
	icon_fix_toolgads(data, 0);

	// If invalid, disable save gadget
	if (!data->icon_name[0])
		DisableObject(data->list, GAD_ICON_SAVE, TRUE);

	// Borderless?
	if (GetIconFlags(data->icon) & ICONF_BORDER_OFF)
		data->menu_items[IIM_BORDERLESS].flags &= ~POPUPF_CHECKED;
	else if (GetIconFlags(data->icon) & ICONF_BORDER_ON)
		data->menu_items[IIM_BORDERLESS].flags |= POPUPF_CHECKED;
	else if (GetLibraryFlags() & LIBDF_BORDERS_OFF)
		data->menu_items[IIM_BORDERLESS].flags &= ~POPUPF_CHECKED;
	else
		data->menu_items[IIM_BORDERLESS].flags |= POPUPF_CHECKED;

	// No label?
	if (GetIconFlags(data->icon) & ICONF_NO_LABEL)
		data->menu_items[IIM_LABEL].flags &= ~POPUPF_CHECKED;
	else
		data->menu_items[IIM_LABEL].flags |= POPUPF_CHECKED;

	return 1;
}

// Start dragging the icon image
static DragInfo *drag_start_window(icon_data *data, int xoff, int yoff)
{
	struct Image *image;
	short x, y;
	DragInfo *draginf;
#ifndef USE_DRAWICONSTATE
	struct BitMap bitmap;
#endif

	data->drag_item = -1;

	image = data->image[data->image_num];

	// In case we pointed to invalid second image
	if (!image)
		image = data->image[0];

	x = (1 + data->icon_area.MaxX - data->icon_area.MinX - image->Width) >> 1;
	y = (1 + data->icon_area.MaxY - data->icon_area.MinY - image->Height) >> 1;

	if ((draginf = GetDragInfo(data->window,
							   0,
							   image->Width,
							   image->Height,
							   DRAGF_NEED_GELS | DRAGF_CUSTOM)))  // need_gels
	{
		draginf->flags |= (DRAGF_OPAQUE | DRAGF_TRANSPARENT);

#ifdef USE_DRAWICONSTATE
		DrawIconState(&draginf->drag_rp,
					  data->icon,
					  NULL,
					  0,
					  0,
					  data->image_num ? IDS_SELECTED : IDS_NORMAL,
					  ICONDRAWA_Frameless,
					  TRUE,
					  ICONDRAWA_Borderless,
					  TRUE,
					  ICONDRAWA_EraseBackground,
					  FALSE,
					  TAG_DONE);
#else
	#if defined(__MORPHOS__)
		if (ISOWN(data->icon))
		{
			IPTR tags[] = {BLTBMA_USESOURCEALPHA, TRUE, TAG_DONE};
			struct OwnDiskObject *o = (APTR)data->icon;
			BltBitMapRastPortAlpha(data->image_num ? o->pngimage2 : o->pngimage,
								   0,
								   0,
								   &draginf->drag_rp,
								   0,
								   0,
								   o->pngimage_width,
								   o->pngimage_height,
								   (struct TagItem *)&tags);
		}
		else
	#endif
		{
			// Get icon as bitmap
			image_to_bitmap(data, image, &bitmap, data->window->RPort->BitMap->Depth);

			// Draw icon into drag info
			BltBitMapRastPort(&bitmap, 0, 0, &draginf->drag_rp, 0, 0, image->Width, image->Height, 0xc0);
		}
#endif

		// Make mask
		GetDragMask(draginf);

		// Get drag offset
		data->drag_x = xoff + x;
		data->drag_y = yoff + y;

		// Set pointer to draginfo so we know we're dragging
		data->draginfo = draginf;

		// Show initial drag image
		ShowDragImage(
			draginf, data->window->WScreen->MouseX + data->drag_x, data->window->WScreen->MouseY + data->drag_y);

		// Save old flags
		data->old_winflags = DOPUS_ATOMIC_LOAD(data->window->Flags);
		data->old_idcmp = data->window->IDCMPFlags;

		// Set mousemove reporting and ticks
		DOPUS_ATOMIC_OR(data->window->Flags, WFLG_REPORTMOUSE | WFLG_RMBTRAP);
		DOPUS_ATOMIC_AND(data->window->Flags, ~WFLG_WINDOWTICKED);
		ModifyIDCMP(data->window, data->window->IDCMPFlags | IDCMP_INTUITICKS | IDCMP_MOUSEBUTTONS);

		// Start deadlock timer
		StartTimer(data->timer, 0, 500000);

		// Initialise tick count
		data->tick_count = 1;
		data->last_tick = 0;
	}

	return draginf;
}

// Start dragging a tooltype
static DragInfo *drag_start(icon_data *data, int item, int width, int height, int xoff, int yoff)
{
	DragInfo *draginf;
	short len;
	struct TextExtent extent;
	Att_Node *drag_node;

	data->drag_item = item;

	// Find drag node

	if (!(drag_node = Att_FindNode(data->tool_list, item)))
		return 0;

	// We want to drag outside the window.
	// Docs say pass NULL for window, RastPort * for rastport.
	// In fact, we still pass our window, and NULL for rastport.

	if ((draginf = GetDragInfo(data->window,  // window,
							   0,			  // rastport
							   width,
							   height,
							   DRAGF_NEED_GELS | DRAGF_CUSTOM)))  // need_gels
	{
		// Set pens and font
		SetAPen(&draginf->drag_rp, DRAWINFO(data->window)->dri_Pens[FILLTEXTPEN]);
		SetDrMd(&draginf->drag_rp, JAM1);
		SetRast(&draginf->drag_rp, DRAWINFO(data->window)->dri_Pens[FILLPEN]);
		SetFont(&draginf->drag_rp, data->window->RPort->Font);

		// Get length that will fit
		len = TextFit(data->window->RPort,
					  drag_node->node.ln_Name,
					  strlen(drag_node->node.ln_Name),
					  &extent,
					  0,
					  1,
					  draginf->width - 2,
					  draginf->height);

		// Draw text
		Move(&draginf->drag_rp, 2, draginf->drag_rp.TxBaseline);
		Text(&draginf->drag_rp, drag_node->node.ln_Name, len);

		// Build the drag shadow mask
		// Don't just overwrite the flags.  They already contain DRAGF_TRANSPARENT.
		// And the system will barf without it.

		draginf->flags |= DRAGF_OPAQUE;

		// Create mask
		GetDragMask(draginf);

		// Get drag offset
		data->drag_x = xoff;
		data->drag_y = yoff;

		// Set pointer to draginfo so we know we're dragging
		data->draginfo = draginf;

		// Show initial drag image
		ShowDragImage(draginf, data->window->WScreen->MouseX + xoff, data->window->WScreen->MouseY + yoff);

		// Save old flags
		data->old_winflags = DOPUS_ATOMIC_LOAD(data->window->Flags);
		data->old_idcmp = data->window->IDCMPFlags;

		// Set mousemove reporting and ticks
		DOPUS_ATOMIC_OR(data->window->Flags, WFLG_REPORTMOUSE | WFLG_RMBTRAP);
		DOPUS_ATOMIC_AND(data->window->Flags, ~WFLG_WINDOWTICKED);
		ModifyIDCMP(data->window, data->window->IDCMPFlags | IDCMP_INTUITICKS | IDCMP_MOUSEBUTTONS);

		// Start deadlock timer
		StartTimer(data->timer, 0, 500000);

		// Initialise tick count
		data->tick_count = 1;
		data->last_tick = 0;
	}

	return draginf;
}

static void drag_arrange(icon_data *data, int swap)
{
	GL_Object *obj;
	int x, y;
	ULONG drop_item;
	IPTR line;
	Att_Node *drag_node, *drop_node;

	if ((obj = GetObject(data->list, GAD_ICON_TOOLTYPES)))
	{
		x = data->screen->MouseX - data->window->LeftEdge;
		y = data->screen->MouseY - data->window->TopEdge;

		// Dropped on listview?
		if (CheckObjectArea(obj, x, y))
		{
			line = (x << 16) | y;

			// DLV_GetLine stores an IPTR
			GetAttr(DLV_GetLine, (Object *)GADGET(obj), &line);
			drop_item = (ULONG)line;

			// Item dragged onto itself?
			if (data->drag_item == drop_item)
				return;

			// Find drag node
			drag_node = Att_FindNode(data->tool_list, data->drag_item);

			if (drag_node)
			{
				// Detach item list using SetGadgetChoices
				SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)-1);

				if (!swap)
					Remove((struct Node *)drag_node);

				// Find drop node
				if (drop_item != -1)
					drop_node = Att_FindNode(data->tool_list, drop_item);
				else
					drop_node = 0;

				if (drop_node)
				{
					if (swap)
					{
						// Swap two entries?
						SwapListNodes(
							(struct List *)data->tool_list, (struct Node *)drag_node, (struct Node *)drop_node);
					}
					else
						Insert((struct List *)data->list,
							   (struct Node *)drag_node,
							   (struct Node *)drop_node->node.ln_Pred);
				}
				// Otherwise drag entry to end of list
				else
					AddTail((struct List *)data->tool_list, (struct Node *)drag_node);

				// Reattach item list using SetGadgetChoices
				SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);
			}
		}
	}
}

static int drag_to_iconinfo(icon_data *data, IPCData *ipc, int x, int y)
{
	Att_Node *node;
	Point *pos;
	int ok = 0;

	if ((pos = AllocVec(sizeof(Point), MEMF_CLEAR)))
	{
		pos->x = x;
		pos->y = y;

		if (data->drag_item == -1)
		{
			IPC_Command(ipc, ICONINFO_ICON, 0, data->name, pos, 0);
			ok = 1;
		}
		else if ((node = Att_FindNode(data->tool_list, data->drag_item)))
		{
			IPC_Command(ipc, ICONINFO_TOOLTYPE, 0, node->node.ln_Name, pos, 0);
			ok = 1;
		}

		if (!ok)
			FreeVec(pos);
	}

	return ok;
}

// Set the WBArg for the icon editor
BOOL icon_set_wbarg(DOpusAppMessage *msg, char *name)
{
	BPTR lock;
	BOOL success = FALSE;
	char *buf, *file;

	if (name[0])
	{
		if ((buf = AllocVec(strlen(name) + 2, MEMF_ANY)))
		{
			strcpy(buf, name);

			file = FilePart(buf);

			memmove(file + 1, file, strlen(file) + 1);

			*file++ = 0;

			if ((lock = Lock(buf, ACCESS_READ)))
			{
				if (SetWBArg(msg, 0, lock, file, 0))
					success = TRUE;

				UnLock(lock);
			}
			FreeVec(buf);
		}
	}

	return success;
}

// Open a temporary file (taken from Jon's code somewhere)
BPTR open_temp_file(char *filename, IPCData *ipc)
{
	unsigned short a;
	ULONG micros, secs;
	IPTR temp_key;
	BPTR file = 0;

	// Get temporary key
	temp_key = (IPTR)ipc;
	CurrentTime(&secs, &micros);
	if (micros)
		temp_key *= micros;
	temp_key += secs;

	// Create a temporary icon file; try up to 99 times
	for (a = 0; a < 99; a++)
	{
		// Build icon name
		lsprintf(filename, "T:dopus-%lx-tmp.info", temp_key + a);

		// Try to open file
		if ((file = Open(filename, MODE_NEWFILE)))
			break;
	}

	return file;
}

// Save a temporary copy of the icon
BOOL icon_save_temp(icon_data *data, char *name)
{
	BPTR tempfile;
	BOOL ok = FALSE;

	if ((tempfile = open_temp_file(data->tempname, data->ipc)))
	{
		Close(tempfile);

		// Strip .info from name
		data->tempname[strlen(data->tempname) - 5] = 0;

		ok = icon_save(data, data->tempname, FALSE);
	}

	return ok;
}

// Send an app message
BOOL icon_send_appmsg(icon_data *data, struct Window *window, char *name)
{
	struct AppWindow *appwin;
	struct MsgPort *replyport, *port;
	DOpusAppMessage *msg;
	BOOL ok = FALSE;

	if (!(replyport = CreateMsgPort()))
		return FALSE;
	if ((msg = AllocAppMessage(0, replyport, 1)))
	{
		// Set up the lock before WB_FindAppWindow returns with Forbid held.
		if (icon_set_wbarg(msg, name) && (appwin = WB_FindAppWindow(window)))
		{
			port = WB_AppWindowData(appwin, &msg->da_Msg.am_ID, &msg->da_Msg.am_UserData);
			msg->da_Msg.am_Type = MTYPE_APPWINDOW;
			msg->da_Msg.am_MouseX = 30;
			msg->da_Msg.am_MouseY = 30;
			PutMsg(port, (struct Message *)msg);
			Permit();

			WaitPort(replyport);
			GetMsg(replyport);
			ok = TRUE;
		}
		FreeAppMessage(msg);
	}
	DeleteMsgPort(replyport);
	return ok;
}

// The icon dropped on a window of another program: asks to save a modified
// icon (over the editor, as the other window may close meanwhile), then sends
// the window an AppMessage; 0 when that fails
static int drag_to_foreign_window(icon_data *data, struct Window *win)
{
	short res = 2;

	if (data->modified)
	{
		data->busy = TRUE;
		SetWindowBusy(data->window);

		res = AsyncRequestTags(data->ipc,
							   REQTYPE_SIMPLE,
							   data->window,
							   0,
							   0,
							   AR_Window,
							   (IPTR)data->window,
							   AR_Message,
							   (IPTR)GetString(locale, MSG_ICON_MODIFIED),
							   AR_Button,
							   (IPTR)GetString(locale, MSG_ICON_SAVE),
							   AR_Button,
							   (IPTR)GetString(locale, MSG_ICON_DONT_SAVE),
							   AR_Button,
							   (IPTR)GetString(locale, MSG_ICON_CANCEL),
							   TAG_DONE);

		ClearWindowBusy(data->window);
		data->busy = FALSE;
	}

	switch (res)
	{
	case 1:
		if (!icon_save(data, data->icon_name, TRUE))
			return 0;
	case 2:
		return icon_send_appmsg(data, win, data->name);
	default:
		return 1;
	}
}

static void drag_end(icon_data *data, int option)
{
	int x, y;
	int ok = 0;

	x = data->screen->MouseX;
	y = data->screen->MouseY;

	// Free drag stuff
	FreeDragInfo(data->draginfo);
	data->draginfo = 0;

	// Restore window flags & IDCMP
	DOPUS_WINDOW_RESTORE_FLAGS(data->window, data->old_winflags, WFLG_REPORTMOUSE | WFLG_RMBTRAP);
	ModifyIDCMP(data->window, data->old_idcmp);

	// Abort timer
	StopTimer(data->timer);

	// Drag dropped?
	if (option)
	{
		struct Window *win = 0;
		struct Layer *layer;

		LockLayerInfo(&data->screen->LayerInfo);

		if ((layer = WhichLayer(&data->screen->LayerInfo, x, y)))
			win = layer->Window;

		UnlockLayerInfo(&data->screen->LayerInfo);

		if (win)
		{
			// Tooltype dropped same window?
			if (win == data->window)
			{
				if (data->drag_item != -1)
					drag_arrange(data, option == 2 ? 1 : 0);

				ok = 1;
			}

			// Icon or tooltype dropped on some other window
			else
			{
				IPCData *win_ipc;
				ULONG win_id;

				// Get window ID
				win_id = GetWindowID(win);

				Forbid();

				// Got IPC? The command goes without waiting
				if ((win_ipc = (IPCData *)GetWindowAppPort(win)))
				{
					if (win_id == WINDOW_ICONINFO)
						ok = drag_to_iconinfo(data, win_ipc, x, y);
					Permit();
				}

				// Icon dropped on non-Opus window? The requester and the save
				// wait, which would end a Forbid(), and icon_send_appmsg()
				// finds the window again under Forbid()
				else
				{
					Permit();
					if (data->drag_item == -1)
						ok = drag_to_foreign_window(data, win);
				}
			}
		}
	}

	// Drag aborted?
	else
		ok = 1;

	if (!ok)
		DisplayBeep(data->screen);
}

// Drop icon on our window
void icon_drop(icon_data *data, int x, int y)
{
	struct IntuiMessage *msg;
	struct DiskObject *icon;
	short len;
	int failed = 0;

	if (IconBase->lib_Version >= 44)
	{
		icon_drop_44(data, x, y);
		return;
	}

	// Disk icon?
	if (data->name[strlen(data->name) - 1] == ':')
		strcat(data->name, "Disk");

	// Already have a .info suffix? Strip it if so
	if ((len = strlen(data->name)) > 5 && stricmp(data->name + len - 5, ".info") == 0)
		data->name[len - 5] = 0;

	// Try and get icon
	if ((icon = GetCachedDiskObject(data->name, GCDOF_NOCACHE)))
	{
		int area = 0;
		ULONG old_idcmp = data->window->IDCMPFlags;
		int image_changed = 0;
		short res = -1;

		// Dropped in icon area?
		if (CheckObjectArea(GetObject(data->list, GAD_ICON_IMAGE), x, y))
			area = AREA_TYPE_ICON_IMAGE;

		// Dropped in tooltypes area?
		else if (CheckObjectArea(GetObject(data->list, GAD_ICON_TOOLTYPES), x, y))
			area = AREA_TYPE_ICON_TOOLTYPES;

		// Initialize poup menu options
		NewList((struct List *)&data->dropmenu);

		// Add icon options if not in tooltypes area
		if (area != AREA_TYPE_ICON_TOOLTYPES)
		{
			data->dropmenu_items[IDM_OLDICONS].flags |= POPUPF_DISABLED;
			data->dropmenu_items[IDM_NEWICONS].flags |= POPUPF_DISABLED;
			data->dropmenu_items[IDM_BOTHICONS].flags |= POPUPF_DISABLED;
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_OLDICONS]);
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_NEWICONS]);
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_BOTHICONS]);
		}

		// Remap icon
		if (RemapIcon(icon, data->window->WScreen, 0))
		{
			struct DiskObject *old;

			// Add 'copy new' to drop menu
			if (area != AREA_TYPE_ICON_TOOLTYPES)
				data->dropmenu_items[IDM_NEWICONS].flags &= ~POPUPF_DISABLED;

			// Does it have a valid old image?
			if ((old = GetOriginalIcon(icon)) && old->do_Gadget.Width > 1 && old->do_Gadget.Height > 1)
			{
				// Add 'copy both' to drop menu
				if (area != AREA_TYPE_ICON_TOOLTYPES)
					data->dropmenu_items[IDM_BOTHICONS].flags &= ~POPUPF_DISABLED;

				// Enable 'copy old' in drop menu
				if (area != AREA_TYPE_ICON_TOOLTYPES)
					data->dropmenu_items[IDM_OLDICONS].flags &= ~POPUPF_DISABLED;

				// Fix selection
				data->menu_items[IIM_NEWICONS].flags |= POPUPF_CHECKED;
				data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_CHECKED;
			}
		}

		// Otherwise clear NewIcon path
		else
		{
			// add 'copy old' to drop menu
			if (area != AREA_TYPE_ICON_TOOLTYPES)
				data->dropmenu_items[IDM_OLDICONS].flags &= ~POPUPF_DISABLED;
		}

		// Add 'copy tooltypes' to dropmenu
		if (area == 0 && data->icon_type != WBDISK && icon->do_ToolTypes && icon->do_ToolTypes[0])
		{
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_BAR]);
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_TOOLTYPES]);
		}

		// Dropped in tooltypes area?
		if (area == AREA_TYPE_ICON_TOOLTYPES)
		{
			if (icon->do_ToolTypes && icon->do_ToolTypes[0])
				res = MENU_COPY_TOOLTYPES;
			else
				failed = 1;
		}

		// Else show popup
		else
		{
			ActivateWindow(data->window);

			// Disable intuiticks
			ModifyIDCMP(data->window, data->window->IDCMPFlags & ~IDCMP_INTUITICKS);

			// Flush port
			while ((msg = GetWindowMsg(data->window->UserPort)))
				ReplyWindowMsg(msg);

			// Re-enable intuiticks
			ModifyIDCMP(data->window, old_idcmp);

			// Popup menu
			res = DoPopUpMenu(data->window, &data->dropmenu, 0, SELECTDOWN);
		}

		switch (res)
		{
		// Popup aborted
		case -1:

			break;

		case MENU_COPY_OLDICON:

			image_changed = 1;

			data->icon_mode = 0;

			// The old image is no longer stripped
			data->strip_oldicon = 0;

			if (data->which_images == 2)
				data->which_images = 1;

			// Free old oldicon
			if (data->new_oldicon && data->new_oldicon != data->new_newicon)
			{
				// Free remapping
				RemapIcon(data->new_oldicon, (data->window) ? data->window->WScreen : 0, 1);

				// Free icon
				FreeCachedDiskObject(data->new_oldicon);
			}

			// Store custom icon
			data->new_oldicon = icon;

			// Enable oldicon menu entries
			if (data->which_images == 1)
			{
				data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_OLD].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_NEWICONS].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_NEWICONS].flags &= ~POPUPF_DISABLED;
			}

			break;

		case MENU_COPY_NEWICON:

			image_changed = 1;

			data->icon_mode = 1;

			// The new image is no longer stripped
			data->strip_newicon = 0;

			if (data->which_images == 0)
				data->which_images = 1;

			// Free old newicon
			if (data->new_newicon && data->new_newicon != data->new_oldicon)
			{
				// Free remapping
				RemapIcon(data->new_newicon, (data->window) ? data->window->WScreen : 0, 1);

				// Free icon
				FreeCachedDiskObject(data->new_newicon);
			}

			// Store custom icon
			data->new_newicon = icon;

			// Enable newicon menu entries
			if (data->which_images == 1)
			{
				data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_OLD].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_NEWICONS].flags &= ~POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_NEWICONS].flags &= ~POPUPF_DISABLED;
			}

			// Save path
			strcpy(data->newicon_path, data->name);

			break;

		case MENU_COPY_BOTHICONS:

			image_changed = 1;

			// The old and new images are no longer stripped
			data->strip_oldicon = 0;
			data->strip_newicon = 0;

			data->which_images = 1;

			// Free old oldicon
			if (data->new_oldicon)
			{
				if (data->new_oldicon == data->new_newicon)
					data->new_newicon = 0;

				// Free remapping
				RemapIcon(data->new_oldicon, (data->window) ? data->window->WScreen : 0, 1);

				// Free icon
				FreeCachedDiskObject(data->new_oldicon);
			}

			// Free old newicon
			if (data->new_newicon)
			{
				// Free remapping
				RemapIcon(data->new_newicon, (data->window) ? data->window->WScreen : 0, 1);

				// Free icon
				FreeCachedDiskObject(data->new_newicon);
			}

			// Store custom icon
			data->new_oldicon = icon;
			data->new_newicon = icon;

			// Enable both old and new icon menu entries
			data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_STRIP_OLD].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_NEWICONS].flags &= ~POPUPF_DISABLED;
			data->menu_items[IIM_STRIP_NEWICONS].flags &= ~POPUPF_DISABLED;

			break;

		case MENU_COPY_TOOLTYPES: {
			int num;

			data->modified = TRUE;

			// Remove list from lister
			SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

			// Add tooltypes
			for (num = 0; icon->do_ToolTypes[num]; ++num)
				tooltype_newnode(data->tool_list, icon->do_ToolTypes[num], 0, 0);

			// Attach list to lister
			SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);
		}
		break;
		}

		// Did we get a new icon image?
		if (image_changed)
		{
			data->modified = TRUE;

			// Report whether new icon or not
			build_title(data);
			SetWindowTitles(data->window, data->title, (STRPTR)-1);

			// Get icon image pointers
			icon_switch_image(data, data->icon_mode);
		}

		// Free icon if we're not using it
		if (icon && icon != data->new_oldicon && icon != data->new_newicon)
		{
			// Free remapping
			RemapIcon(icon, (data->window) ? data->window->WScreen : 0, 1);

			// Free icon
			FreeCachedDiskObject(icon);
		}
	}
	else
		failed = 1;

	// Failed
	if (failed)
		DisplayBeep(data->window->WScreen);
}

// Get an icon from Opus; NULL if it has none, or did not answer because it
// is quitting this process (IPC_ABORT)
static struct DiskObject *icon_get_from_opus(icon_data *data, char *name)
{
	IPTR res = IPC_Command(data->main_ipc, MAINCMD_GET_ICON, GCDOF_NOCACHE, name, 0, REPLY_NO_PORT);

	return (res == IPC_ABORT) ? NULL : (struct DiskObject *)res;
}

// Reload icon after editing
BOOL icon_edit_reload(icon_data *data)
{
	BOOL result = FALSE;
	struct DiskObject *obj;
	long old_type = data->icon_type;

	// Temporary name set?
	if (*data->tempname)
	{
		// Get icon from Opus
		if ((obj = icon_get_from_opus(data, data->tempname)))
		{
			data->modified = 0;

			// Free old icon data
			icon_free(data);

			data->icon = obj;

			// Store type
			data->icon_type = data->icon->do_Type;

			if (data->icon_type == WBDEVICE || data->icon_type == WBKICK)
				data->icon_type = WBDISK;

			// Need to reopen window?
			if (data->icon_type != old_type)
			{
				closewindow(data);

				openwindow(data, /*next ? 1 :*/ 0);
			}
			else
			{
				// Clear author buffer
				data->author[0] = 0;

				// Remove old tooltypes
				Att_RemList(data->tool_list, 0);

				// Build new tooltype list
				icon_build_tooltypes(data);

				// Disable old and new icon menu entries by default
				data->menu_items[IIM_OLDICONS].flags |= POPUPF_DISABLED;
				data->menu_items[IIM_NEWICONS].flags |= POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_OLD].flags |= POPUPF_DISABLED;
				data->menu_items[IIM_STRIP_NEWICONS].flags |= POPUPF_DISABLED;

				// Remap icon
				icon_remap(data);

				// Get icon image pointers
				data->image[0] = (struct Image *)data->icon->do_Gadget.GadgetRender;
				data->image[1] = (struct Image *)data->icon->do_Gadget.SelectRender;

				// Get icon display area
				GetObjectRect(data->list, GAD_ICON_IMAGE, &data->icon_area);
				data->icon_area.MinX += 2;
				data->icon_area.MinY++;
				data->icon_area.MaxX -= 2;
				data->icon_area.MaxY--;

				// Display icon
				icon_switch_image(data, data->icon_mode);

				// Remove old protections
				Att_RemList(data->prot_list, 0);

				// Build protection list
				icon_build_protlist(data);

				// Stack
				SetGadgetValue(data->list,
							   GAD_ICON_STACK,
							   (data->icon->do_StackSize == 0) ? STACK_DEFAULT : data->icon->do_StackSize);

				// Default tool
				SetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL, (IPTR)data->icon->do_DefaultTool);

				// Set tooltype list
				SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);

				// Fix tooltype gadgets
				icon_fix_toolgads(data, 0);

				// Borderless?
				if (GetIconFlags(data->icon) & ICONF_BORDER_OFF)
					data->menu_items[IIM_BORDERLESS].flags &= ~POPUPF_CHECKED;
				else if (GetIconFlags(data->icon) & ICONF_BORDER_ON)
					data->menu_items[IIM_BORDERLESS].flags |= POPUPF_CHECKED;
				else if (GetLibraryFlags() & LIBDF_BORDERS_OFF)
					data->menu_items[IIM_BORDERLESS].flags &= ~POPUPF_CHECKED;
				else
					data->menu_items[IIM_BORDERLESS].flags |= POPUPF_CHECKED;

				// No label?
				if (GetIconFlags(data->icon) & ICONF_NO_LABEL)
					data->menu_items[IIM_LABEL].flags &= ~POPUPF_CHECKED;
				else
					data->menu_items[IIM_LABEL].flags |= POPUPF_CHECKED;
			}

			// Clear 'strip' flags
			data->strip_newicon = 0;
			data->strip_oldicon = 0;
		}

		// Delete temporary file
		DeleteDiskObject(data->tempname);

		data->tempname[0] = 0;
	}

	return result;
}

// Edit icon with custom editor
BOOL icon_edit_external(icon_data *data)
{
	char *command;
	size_t cmd_size;
	BOOL ok = FALSE;

	if (icon_save_temp(data, data->name))
	{
		cmd_size = strlen(data->edit_command) + strlen(data->tempname) + 2;
		if ((command = AllocVec(cmd_size, MEMF_ANY)))
		{
			snprintf(command, cmd_size, "%s %s", data->edit_command, data->tempname);

			if (WB_LaunchNotify(command,
								data->screen,
								1,			// wait,
								4096,		// stack,
								0,			// default_tool,
								0,			// process
								data->ipc,	// notify_ipc,
								0))			// flags
			{
				ok = TRUE;
				data->busy = TRUE;
				SetWindowBusy(data->window);
			}

			FreeVec(command);
		}
	}

	if (!ok)
		DisplayBeep(data->screen);

	return ok;
}

// Find a window which reports to a process
static struct Window *window_of_process(struct Screen *screen, APTR process)
{
	struct Window *window;

	for (window = screen->FirstWindow; window; window = window->NextWindow)
	{
		if (window->UserPort && window->UserPort->mp_SigTask == process)
			break;
	}

	return window;
}

// Edit icon image
BOOL icon_edit(icon_data *data)
{
	ULONG sigs;
	DOpusNotify *nmsg;
	struct Screen *screen;
	struct Window *window;
	struct Process *process = 0;
	BOOL ok = FALSE;

	if (!data->use_iconedit)
		return icon_edit_external(data);

	// Flush notify port
	while ((nmsg = (DOpusNotify *)GetMsg(data->notify_port)))
		ReplyFreeMsg(nmsg);

	// Launch IconEdit
	if (WB_LaunchNotify(data->edit_command,
						data->screen,
						1,	   // wait,
						4096,  // stack,
						0,	   // default_tool,
						&process,
						data->ipc,					// notify_ipc,
						LAUNCHF_OPEN_UNDER_MOUSE))	// flags
	{
		data->busy = TRUE;
		SetWindowBusy(data->window);

		// Wait for 5 seconds for appwindow to be added
		StartTimer(data->timer, 5, 0);

		while (1)
		{
			sigs = Wait((1 << data->notify_port->mp_SigBit) | (1 << data->timer->port->mp_SigBit));

			// Notify messages?
			if (sigs & (1 << data->notify_port->mp_SigBit))
			{
				while ((nmsg = (DOpusNotify *)GetMsg(data->notify_port)))
				{
					// AppWindow added?
					if (nmsg->dn_Type == DN_APP_WINDOW_LIST)
					{
						if (!nmsg->dn_Flags)
							if ((window = WB_AppWindowWindow((struct AppWindow *)nmsg->dn_Data)))
								if (window->UserPort && window->UserPort->mp_SigTask == process)
									goto breakout;
					}
					else
						D(bug("** Icon module: Unexpected notify %lx\n", (unsigned long)nmsg->dn_Type));

					ReplyFreeMsg(nmsg);
				}
			}

			// Timer signal?
			if (sigs & (1 << data->timer->port->mp_SigBit))
				if (CheckTimer(data->timer))
					break;
		}

	breakout:

		StopTimer(data->timer);

		if ((screen = LockPubScreen(0)))
		{
			Forbid();

			if ((window = window_of_process(screen, process)))
				if (icon_save_temp(data, data->name))
					if (icon_send_appmsg(data, window, data->tempname))
						ok = TRUE;

			Permit();

			UnlockPubScreen(0, screen);
		}
	}

	if (!ok)
		DisplayBeep(data->screen);

	return ok;
}

// Pick icon editor
void icon_pick_editor(icon_data *data)
{
	char buffer[256];
	short use_iconedit = data->use_iconedit;
	long res;

	stccpy(buffer, data->edit_command, 256);

	data->busy = TRUE;
	SetWindowBusy(data->window);

	res = AsyncRequestTags(data->ipc,
						   REQTYPE_SIMPLE,
						   data->window,
						   0,
						   0,
						   AR_Window,
						   (IPTR)data->window,
						   AR_Title,
						   (IPTR)GetString(locale, MSG_PICK_EDITOR),
						   AR_Message,
						   (IPTR)GetString(locale, MSG_ENTER_FUNCTION),
						   AR_Button,
						   (IPTR)GetString(locale, MSG_ICON_SAVE),
						   AR_Button,
						   (IPTR)GetString(locale, MSG_USE),
						   AR_Button,
						   (IPTR)GetString(locale, MSG_ICON_CANCEL),
						   AR_Buffer,
						   (IPTR)buffer,
						   AR_BufLen,
						   256,
						   AR_CheckMark,
						   (IPTR)GetString(locale, MSG_USE_ICONEDIT),
						   AR_CheckPtr,
						   (IPTR)&use_iconedit,
						   AR_Flags,
						   SRF_CHECKMARK,
						   AR_Requester,
						   (IPTR)WINREQUESTER(data->window),
						   TAG_DONE);

	ClearWindowBusy(data->window);
	data->busy = FALSE;

	if (res)
	{
		stccpy(data->edit_command, buffer, 256);
		data->use_iconedit = use_iconedit;

		// Save?
		if (res == 1 || res == 65535)
		{
			// A command too long for the buffer is not saved truncated
			if (snprintf(buffer, sizeof(buffer), "%d/%s", data->use_iconedit, data->edit_command) < (int)sizeof(buffer))
				SetEnv("dopus/Icon Editor", buffer, TRUE);
		}
	}
}

// Icon information
#ifdef DOPUS_AXRT
// The Information window of the Linux desktop counts the contents of a
// directory for at most this long before it shows (milliseconds)
	#define NATIVE_COUNT_MS 1500

// Choices of access for a class of users: the position is its read (4),
// write (2) and execute (1) bits
static const char *const native_access[] = {"No access",
											"Execute",
											"Write",
											"Write and execute",
											"Read",
											"Read and execute",
											"Read and write",
											"Read, write and execute"};

// Files with Amiga icons open in the icon editor.
static BOOL native_keeps_icon(const char *name, char *buf, short len)
{
	size_t n = strlen(name);
	BPTR lock;

	if (!n || !stricmp(name, "disk") || (n >= 5 && !stricmp(name + n - 5, ".info")))
		return TRUE;
	if (n + 6 > (size_t)len)
		return FALSE;
	memcpy(buf, name, n);
	strcpy(buf + n, ".info");
	if (!(lock = Lock(buf, ACCESS_READ)))
		return FALSE;
	UnLock(lock);
	return TRUE;
}

void native_text(struct DialogField *field, const char *label, const char *text)
{
	*field = (struct DialogField){.page = "",
								  .label = label,
								  .text = text,
								  .kind = DIALOG_FIELD_TEXT,
								  .maximum = ICONHOST_PATH - 1,
								  .text_options = DIALOG_TEXT_READ_ONLY};
}

// Close the native window when DOpus quits, hides or aborts.
int native_ipc(DialogHost *dialog, void *context)
{
	icon_data *data = context;
	IPCMessage *message;
	BOOL stay = TRUE;

	while (data->ipc && (message = (IPCMessage *)GetMsg(data->ipc->command_port)))
	{
		if (message->command == IPC_QUIT || message->command == IPC_HIDE || message->command == IPC_ABORT)
			stay = FALSE;
		else if (message->command == IPC_ACTIVATE)
			dialoghost_activate(dialog);
		IPC_Reply(message);
	}
	return stay ? LINUX_DIALOG_CONTINUE : LINUX_DIALOG_INTERRUPTED;
}

// A volume of the desktop on Linux: its AmigaDOS and Linux paths, the name
// to show, and when it is on a Linux mount (mounted) the device, file system
// and mount point of that mount
struct VolumeInfo
{
	char dos_path[ICONHOST_PATH], host_path[ICONHOST_PATH], device[ICONHOST_PATH], mount[ICONHOST_PATH];
	char type[64], created[64], title[ICONHOST_PATH + 16];
	char used_key[128], free_key[128];
	const char *display;
	struct IconHostSpace space;
	BOOL mounted;
	// The icon editor (icon_volume_edit()): Disk.info, an error of saving it
	// and the dialog helper that tells it
	char file[ICONHOST_PATH + 16], message[ICONHOST_PATH + 128], program[ICONHOST_PATH];
};

// The volume of name (with its colon). Desktop icons pass ":" with the
// selected disk as the current directory; for Linux mounts that directory
// can lie below the root of an AxRT volume
static BOOL icon_volume_find(const char *name, struct VolumeInfo *v)
{
	const BOOL current = !strcmp(name, ":");
	if (!linux_mount_object_path(current ? "" : name,
								 v->dos_path,
								 sizeof(v->dos_path),
								 v->host_path,
								 sizeof(v->host_path),
								 linux_mount_to_host))
		return FALSE;
	v->display = current ? v->dos_path : name;
	if (current && *FilePart(v->dos_path))
		v->display = FilePart(v->dos_path);
	v->mounted = linux_mount_of(
		v->host_path, v->device, sizeof(v->device), v->type, sizeof(v->type), v->mount, sizeof(v->mount));
	return TRUE;
}

	// What icon_volume_native() gives for Edit icon...
	#define ICON_VOLUME_EDIT 3

static short icon_volume_native(icon_data *data, const char *name, struct Node *next)
{
	struct VolumeInfo *v = AllocVec(sizeof(*v), MEMF_CLEAR);
	short result = -1;
	if (v && icon_volume_find(name, v) && iconhost_disk_space(v->host_path, data->decimal_sep, &v->space))
	{
		const char *display = v->display;
		snprintf(v->title, sizeof(v->title), "Information: %s", display);
		struct DialogField fields[9];
		int count = 0;
		native_text(&fields[count++], "Volume", display);
		native_text(&fields[count++], "Location", v->host_path);
		if (v->mounted)
		{
			// A medium of the desktop: its name may change through UDisks2
			if (iconhost_media_label(v->host_path, v->device, v->mount, v->space.read_only, NULL))
			{
				fields[0].text_options |= DIALOG_TEXT_DISK_LABEL;
				fields[0].device = v->device;
			}
			native_text(&fields[count++], "Device", v->device);
			native_text(&fields[count++], "File system", v->type);
			icon_linux_disk_date(v->mount, v->device, v->type, v->created, sizeof(v->created));
			if (v->created[0])
				native_text(&fields[count++], GetString(locale, MSG_CREATED), v->created);
		}
		native_text(
			&fields[count++], "Access", GetString(locale, v->space.read_only ? MSG_WRITE_PROTECTED : MSG_READ_WRITE));
		native_text(&fields[count++], "Capacity", v->space.capacity);
		// The used and the available space as a pie with its key; as text
		// when the file system has no space at all
		const char *parts[] = {v->used_key, v->free_key};
		if (v->space.used_permille >= 0)
		{
			snprintf(
				v->used_key, sizeof(v->used_key), "Used (%d%%)\t%s", (v->space.used_permille + 9) / 10, v->space.used);
			snprintf(v->free_key, sizeof(v->free_key), "Available\t%s", v->space.available);
			fields[count++] = (struct DialogField){.page = "",
												   .label = "",
												   .kind = DIALOG_FIELD_PIE,
												   .minimum = 0,
												   .maximum = 1,
												   .number = v->space.used_permille,
												   .choices = parts};
		}
		else
		{
			native_text(&fields[count++], "Used", v->space.used);
			native_text(&fields[count++], "Available", v->space.available);
		}

		// Escape is OK when there is nothing to cancel: no next disk and no
		// name that may change. With such a name Cancel keeps the old one,
		// and OK answers the fields (the helper sets the new name first).
		const BOOL cancel = next || (fields[0].text_options & DIALOG_TEXT_DISK_LABEL);
		const char *buttons[] = {next ? (const char *)GetString(locale, MSG_ICON_NEXT) : "_OK",
								 "_Edit icon...",
								 GetString(locale, MSG_ICON_CANCEL)};
		struct DialogForm form = {.title = v->title,
								  .buttons = buttons,
								  .fields = fields,
								  .field_count = count,
								  .button_count = cancel ? 3 : 2,
								  .default_button = 0,
								  .cancel_button = cancel ? 2 : 0,
								  .changes_only = TRUE};
		int button = linux_dialog_form_loop(&form, NULL, NULL, native_ipc, data);
		if (button == 1)
			result = ICON_VOLUME_EDIT;
		else if (button != -1)
			result = button == 0 ? 1 : 0;
	}
	FreeVec(v);
	return result;
}

// A message of the Linux desktop with an OK button; returns when answered
// (TRUE) or when DOpus asks the window to go (FALSE)
BOOL native_message(icon_data *data, const char *program, const char *title, const char *message)
{
	const char *const ok[] = {"_OK"};
	DialogHost *dialog;
	int value, event;
	BOOL stay = TRUE;

	if (!(dialog = dialoghost_start(program, title, message, ok, 1, 0, 0, 0)))
		return TRUE;
	do
		event = dialoghost_read(dialog, 100, &value, NULL, 0);
	while ((event == DIALOGHOST_NONE || event == DIALOGHOST_SHOWN) &&
		   (stay = native_ipc(dialog, data) == LINUX_DIALOG_CONTINUE));
	dialoghost_stop(dialog);
	return stay;
}

// The Information window of the Linux desktop (dopus-dialog) for an object
// of the Linux file system: what Linux tells of it, and the access of its
// owner, group and others, which OK sets. -1 when the icon information
// shows instead (an icon of its own, no helper, no host path, the
// helper shows nothing); otherwise as icon_info(): 0 to stop, 1 for the
// next file, 2 when the permissions changed (the lister reads the entry
// again)
static short icon_info_native(icon_data *data, char *name, struct Node *next)
{
	enum { BUTTON_OK, BUTTON_SKIP, BUTTON_CANCEL };
	const char *buttons[] = {"_OK", "_Skip", "_Cancel"};
	char program[512], *host, *buf, *title;
	struct DialogField fields[16];
	struct IconHostInfo *info;
	int count = 0, access, idle;
	unsigned int mode;
	BOOL shown = FALSE;
	DialogHost *dialog;
	short ret = -1;

	if (!linux_dialog_program(program, sizeof(program)) || !(info = AllocVec(sizeof(*info), MEMF_CLEAR)))
		return -1;
	if (!(host = AllocVec(3 * ICONHOST_PATH, MEMF_CLEAR)))
	{
		FreeVec(info);
		return -1;
	}
	buf = host + ICONHOST_PATH;
	title = buf + ICONHOST_PATH;
	if (!linux_mount_object_path(name, buf, ICONHOST_PATH, host, ICONHOST_PATH, linux_mount_to_host) ||
		!iconhost_info(host, data->decimal_sep, NATIVE_COUNT_MS, info))
	{
		FreeVec(host);
		FreeVec(info);
		return -1;
	}

	native_text(&fields[count++], "Name", info->name);
	native_text(&fields[count++], "Type", info->type);
	if (info->target[0])
		native_text(&fields[count++], "Link target", info->target);
	if (info->location[0])
		native_text(&fields[count++], "Location", info->location);
	if (info->size[0])
		native_text(&fields[count++], info->directory ? "Contents" : "Size", info->size);
	native_text(&fields[count++], "Modified", info->modified);
	native_text(&fields[count++], "Accessed", info->accessed);
	native_text(&fields[count++], "Owner", info->owner);
	native_text(&fields[count++], "Group", info->group);
	if (info->volume[0])
		native_text(&fields[count++], "File system", info->volume);
	if (info->free_space[0])
		native_text(&fields[count++], "Free space", info->free_space);
	native_text(&fields[count++], "Permissions", info->permissions);
	access = count;
	for (int i = 0; i < 3; i++)
		fields[count++] = (struct DialogField){
			.page = "",
			.label = (const char *[]){"Access by o_wner", "Access by g_roup", "Access by o_thers"}[i],
			.kind = DIALOG_FIELD_COMBO,
			.minimum = 0,
			.maximum = 7,
			.number = (info->mode >> (6 - 3 * i)) & 7,
			.choices = native_access};

	snprintf(title, ICONHOST_PATH, "Information: %s", info->name);
	{
		// Skip only when another file follows; Cancel then stops them all
		const char *shown_buttons[] = {buttons[BUTTON_OK], buttons[BUTTON_SKIP], buttons[BUTTON_CANCEL]};
		const char *single_buttons[] = {buttons[BUTTON_OK], buttons[BUTTON_CANCEL]};
		const struct DialogForm form = {.title = title,
										.buttons = next ? shown_buttons : single_buttons,
										.fields = fields,
										.button_count = next ? 3 : 2,
										.field_count = count,
										.default_button = 0,
										.cancel_button = next ? 2 : 1,
										.changes_only = TRUE};

		dialog = dialoghost_form(program, &form);
	}

	mode = info->mode;
	for (idle = 0; dialog && (shown || idle < 100);)
	{
		int value, event;

		if (native_ipc(dialog, data) != LINUX_DIALOG_CONTINUE)
		{
			shown = TRUE;
			ret = 0;
			break;
		}

		event = dialoghost_read(dialog, 50, &value, buf, ICONHOST_PATH);
		// An answer comes from a window on the screen
		if (event == DIALOGHOST_BUTTON || event == DIALOGHOST_CODE)
			shown = TRUE;
		if (event == DIALOGHOST_NONE)
			++idle;
		else if (event == DIALOGHOST_SHOWN)
			shown = TRUE;
		else if (event == DIALOGHOST_FIELD && value >= access && value < access + 3)
		{
			int shift = 6 - 3 * (value - access), bits = atoi(buf);

			if (bits >= 0 && bits <= 7)
				mode = (mode & ~(7U << shift)) | ((unsigned int)bits << shift);
		}
		else if (event == DIALOGHOST_BUTTON)
		{
			// The positions of the buttons: Skip is there only with a next file
			if (!next && value == 1)
				value = BUTTON_CANCEL;
			ret = value == BUTTON_CANCEL ? 0 : 1;
			if (value == BUTTON_OK && mode != info->mode)
			{
				char error[200];

				dialoghost_stop(dialog);
				dialog = 0;
				if (iconhost_set_mode(host, mode, error, sizeof(error)))
					ret = 2;
				else
				{
					snprintf(buf, ICONHOST_PATH, "The permissions of %s could not be changed:\n%s", info->name, error);
					if (!native_message(data, program, title, buf))
						ret = 0;
				}
			}
			break;
		}
		else if (event != DIALOGHOST_FIELD)
		{
			// Escape, the close button of the window: on to the next file
			ret = shown ? 1 : -1;
			break;
		}
	}
	dialoghost_stop(dialog);
	if (!shown)
		ret = -1;
	FreeVec(host);
	FreeVec(info);
	return ret;
}
#endif

// Strip a .info suffix from the name of an object, and add the icon name of a disk
static void icon_object_name(char *name, size_t size)
{
	size_t length = strlen(name);

	if (length > 5 && stricmp(name + length - 5, ".info") == 0)
	{
		length -= 5;
		name[length] = 0;
	}

	if (length > 0 && name[length - 1] == ':')
		bounded_append(name, size, "Disk");
}

// Resolve an ordinary object, including its Workbench information preference.
static void icon_load_object(icon_data *data, char *name)
{
	short a;
	BPTR lock;

	// Copy name
	strcpy(data->name, name);

	// Try to lock file
	if ((lock = Lock(name, ACCESS_READ)))
	{
		// Use WB info?
		if (data->wb_info)
		{
			BPTR parent;

			// Get parent dir
			if (!(parent = ParentDir(lock)))
			{
				// No parent; use main lock
				parent = lock;

				// Disk, presumably
				strcpy(data->name, "Disk");
			}

			// Unlock main lock
			else
				UnLock(lock);

			// Strip .info suffix if applicable
			if ((a = strlen(data->name)) > 5 && stricmp(data->name + a - 5, ".info") == 0)
				data->name[a - 5] = 0;

			// Show info
			WBInfo(parent, FilePart(data->name), data->screen);

			// Unlock dirs
			UnLock(parent);
			return;
		}

		// Examine file
#ifdef USE_64BIT
		ExamineLock64(lock, (FileInfoBlock64 *)&data->fib);
#else
		Examine(lock, &data->fib);
#endif

		// Get full path
		DevNameFromLockDopus(lock, data->name, 256);

		// Get path for location field
		NameFromLock(lock, data->path, 256);

		// Unlock lock
		UnLock(lock);
	}

	// Special case for disk icons
	else if (stricmp(name, "disk") == 0)
	{
		// Get current dir
		if ((lock = Lock("", ACCESS_READ)))
		{
			// Get path of current dir
			DevNameFromLockDopus(lock, data->name, 256);
			UnLock(lock);

			// Add on "disk"
			AddPart(data->name, "Disk", 256);
		}
	}

	// Otherwise, no file
	else
	{
		// Copy name and add .info
		strcpy(data->path, name);
		strcat(data->path, ".info");

		// Try to lock file
		if ((lock = Lock(data->path, ACCESS_READ)))
		{
			// Get path for location field
			NameFromLock(lock, data->path, 256);

			// Store as full name
			DevNameFromLockDopus(lock, data->name, 256);

			// Unlock lock
			UnLock(lock);
		}
		else
			strcpy(data->path, "???");
	}

	icon_object_name(data->name, sizeof(data->name));

#ifdef __AROS__
	// maybe it's the Ram Disk?
	if (!stricmp(data->name, "RAM Disk:Disk"))
	{
		if ((data->icon = icon_get_from_opus(data, "envarc:sys/def_ram")))
			data->icon->do_Type = WBDISK;
	}
	else
#endif
		// Get icon from Opus
		data->icon = icon_get_from_opus(data, data->name);
}

#ifdef DOPUS_AXRT
static short icon_object_native(icon_data *data, char *name, struct Node *next)
{
	char path[ICONHOST_PATH];
	if (native_keeps_icon(name, path, sizeof(path)))
		return icon_info_amiga(data, name, next != NULL);
	return icon_info_native(data, name, next);
}

// A volume has two separate names: its root for information (data->path)
// and Disk.info for icon I/O (data->name, without .info). A file or drawer
// named Disk must never supply a default icon.
static BOOL icon_volume_names(icon_data *data, const char *name)
{
	BPTR root = Lock(!strcmp(name, ":") ? "" : name, ACCESS_READ);
	if (!root)
		return FALSE;
	BOOL resolved = NameFromLock(root, data->path, sizeof(data->path)) &&
					DevNameFromLockDopus(root, data->name, sizeof(data->name)) &&
					AddPart(data->name, "Disk", sizeof(data->name));
	UnLock(root);
	return resolved;
}

static void icon_load_volume(icon_data *data, const char *name)
{
	if (!icon_volume_names(data, name))
		return;
	data->icon = GetCachedDiskObject(data->name, GCDOF_NOCACHE);
	if (!data->icon && !stricmp(data->name, "RAM Disk:Disk"))
		data->icon = GetCachedDiskObject("envarc:sys/def_ram", GCDOF_NOCACHE);
	if (!data->icon)
		data->icon = GetCachedDefDiskObject(WBDISK | GCDOF_NOCACHE);
	if (data->icon)
		data->icon->do_Type = WBDISK;
}
#endif

#ifdef DOPUS_AXRT
// The image of the icon theme the desktop shows for a volume without an icon
// of its own (backdrop_linux_volume_icon() in Program/backdrop.c), as an
// icon; NULL when the theme has none
static struct DiskObject *icon_volume_theme(const struct VolumeInfo *v)
{
	const char *const *names;
	const int kind = v->mounted && places_media_dir(v->host_path) ? placeshost_media_kind(v->device) : PLACESHOST_DISK;
	const int count = placeshost_volume_icon_names(kind, &names);
	struct DiskObject *icon = NULL;
	struct
	{
		char host[ICONHOST_PATH], name[ICONHOST_PATH + 8];
	} *path = AllocVec(sizeof(*path), MEMF_ANY);

	if (!path)
		return NULL;
	// Icons the theme has only as SVG: the dialog helper draws them, as for
	// the desktop (mime_icons_init() in Program/linux_mime.c)
	if (linux_dialog_program(path->host, sizeof(path->host)))
		mimehost_set_renderer(path->host);
	// A PNG named .info, which icon.library reads as an icon
	if (mimehost_named_icon_file(names, count, path->host, sizeof(path->host)) &&
		linux_root_path(path->name, sizeof(path->name), path->host))
	{
		size_t length = strlen(path->name);
		if (length > 5 && !stricmp(path->name + length - 5, ".info"))
		{
			path->name[length - 5] = 0;
			icon = GetDiskObject(path->name);
		}
	}
	FreeVec(path);
	return icon;
}

static void icon_palette_pixels(UBYTE *pixels,
								ULONG count,
								const UBYTE *chunky,
								const struct ColorRegister *palette,
								ULONG pens,
								LONG transparent)
{
	for (ULONG i = 0; i < count; ++i)
		if (chunky[i] != transparent && chunky[i] < pens)
		{
			UBYTE *pixel = pixels + i * 4;
			pixel[0] = 255;
			pixel[1] = palette[chunky[i]].red;
			pixel[2] = palette[chunky[i]].green;
			pixel[3] = palette[chunky[i]].blue;
		}
}

// The image of an icon for a form (DIALOG_FIELD_IMAGE), four bytes A, R, G,
// B for each pixel in *pixels (to free): its ARGB image, else its image with
// a palette; FALSE without either. *argb: the ARGB image of the icon
BOOL icon_form_image(struct DiskObject *icon, BOOL selected, struct DialogField *field, UBYTE **pixels, ULONG **argb)
{
	ULONG width = 0, height = 0, pens = 0;
	LONG transparent = -1;
	UBYTE *chunky = NULL;
	const struct ColorRegister *palette = NULL;

	*argb = NULL;
	*pixels = NULL;
	IconControl(icon,
				ICONCTRLA_GetWidth,
				(IPTR)&width,
				ICONCTRLA_GetHeight,
				(IPTR)&height,
				selected ? ICONCTRLA_GetARGBImageData2 : ICONCTRLA_GetARGBImageData1,
				(IPTR)argb,
				TAG_DONE);
	if (!*argb)
		IconControl(icon,
					selected ? ICONCTRLA_GetImageData2 : ICONCTRLA_GetImageData1,
					(IPTR)&chunky,
					selected ? ICONCTRLA_GetPalette2 : ICONCTRLA_GetPalette1,
					(IPTR)&palette,
					selected ? ICONCTRLA_GetPaletteSize2 : ICONCTRLA_GetPaletteSize1,
					(IPTR)&pens,
					selected ? ICONCTRLA_GetTransparentColor2 : ICONCTRLA_GetTransparentColor1,
					(IPTR)&transparent,
					TAG_DONE);
	if (!width || !height || width > DIALOG_IMAGE_MAX || height > DIALOG_IMAGE_MAX ||
		(!*argb && (!chunky || !palette)) || !(*pixels = AllocVec(width * height * 4, MEMF_CLEAR)))
		return FALSE;
	if (*argb)
		CopyMem(*argb, *pixels, width * height * 4);
	else
		icon_palette_pixels(*pixels, width * height, chunky, palette, pens, transparent);
	*field = (struct DialogField){.page = "",
								  .label = "Image",
								  .kind = DIALOG_FIELD_IMAGE,
								  .image = *pixels,
								  .image_width = width,
								  .image_height = height};
	return TRUE;
}

// Disk.info of the volume (data->name) with the image of shown (argb, else
// its own images) and flags. The AOS form of icon.library keeps the border
// and the label (its PNG form has no place for them): a new icon or one in
// PNG form takes it, with the same image
static BOOL icon_volume_save(icon_data *data, struct DiskObject *shown, BOOL own, ULONG *argb, ULONG flags)
{
	struct DiskObject *base = own ? shown : GetDefDiskObject(WBDISK), *icon;
	ULONG width = 0, height = 0;
	BOOL ok = FALSE;

	if (!base || !(icon = DupDiskObject(base, TAG_END)))
	{
		if (base != shown)
			FreeDiskObject(base);
		return FALSE;
	}
	if (base != shown)
		FreeDiskObject(base);
	if (argb && IconControl(shown, ICONCTRLA_GetWidth, (IPTR)&width, ICONCTRLA_GetHeight, (IPTR)&height, TAG_DONE) &&
		width && height)
	{
		IconControl(icon,
					ICONCTRLA_SetImageData1,
					(IPTR)NULL,
					ICONCTRLA_SetImageData2,
					(IPTR)NULL,
					ICONCTRLA_SetWidth,
					width,
					ICONCTRLA_SetHeight,
					height,
					ICONCTRLA_SetARGBImageData1,
					(IPTR)argb,
					ICONCTRLA_SetARGBImageData2,
					(IPTR)argb,
					TAG_DONE);
		icon->do_Gadget.Width = width;
		icon->do_Gadget.Height = height;
	}
	icon->do_Type = WBDISK;
	SetIconFlags(icon, flags);
	ok = PutDiskObject(data->name, icon);
	FreeDiskObject(icon);
	return ok;
}

// Edit icon... of the Information window of a volume: its icon in GTK, with
// the image the desktop shows (its Disk.info, else the image of the icon
// theme), its border and its label. Save writes Disk.info, with the image
// it shows. 1 saved, 0 cancelled, -1 when it cannot show
static short icon_volume_edit(icon_data *data, const char *name)
{
	enum { IMAGE, BORDER, LABEL, FILE_NAME, FIELDS };
	enum { SAVE, CANCEL };
	struct VolumeInfo *v = AllocVec(sizeof(*v), MEMF_CLEAR);
	struct DiskObject *own = NULL, *shown = NULL;
	UBYTE *pixels = NULL;
	ULONG *argb = NULL;
	short result = -1;

	if (v && icon_volume_find(name, v) && icon_volume_names(data, name) &&
		(shown = (own = GetDiskObject(data->name)) ? own : icon_volume_theme(v)))
	{
		const char *buttons[] = {GetString(locale, MSG_ICON_SAVE), GetString(locale, MSG_ICON_CANCEL)};
		char numbers[3][12], *values[FIELDS] = {numbers[0], numbers[1], numbers[2], v->file};
		const size_t capacities[FIELDS] = {sizeof(numbers[0]), sizeof(numbers[1]), sizeof(numbers[2]), sizeof(v->file)};
		struct DialogField fields[FIELDS];
		ULONG flags = GetIconFlags(shown);
		const BOOL border = (flags & ICONF_BORDER_OFF)	? FALSE
							: (flags & ICONF_BORDER_ON) ? TRUE
														: !(GetLibraryFlags() & LIBDF_BORDERS_OFF);
		const BOOL label = !(flags & ICONF_NO_LABEL);
		int count = 0;

		if (icon_form_image(shown, FALSE, &fields[IMAGE], &pixels, &argb))
			++count;
		fields[count++] = (struct DialogField){
			.page = "", .label = "Icon _border", .kind = DIALOG_FIELD_CHECK, .maximum = 1, .number = border};
		fields[count++] = (struct DialogField){
			.page = "", .label = "Icon _label", .kind = DIALOG_FIELD_CHECK, .maximum = 1, .number = label};
		snprintf(v->file, sizeof(v->file), "%s%sDisk.info", v->host_path, *FilePart(v->host_path) ? "/" : "");
		native_text(&fields[count++], "Saved as", v->file);
		snprintf(v->title, sizeof(v->title), "Icon: %s", v->display);
		struct DialogForm form = {.title = v->title,
								  .buttons = buttons,
								  .fields = fields,
								  .field_count = count,
								  .button_count = 2,
								  .default_button = SAVE,
								  .cancel_button = CANCEL};
		// Without an image (images 0) the answers start at the border
		const int images = count - (FIELDS - 1);
		int button = linux_dialog_form_loop(&form, values + 1 - images, capacities + 1 - images, native_ipc, data);
		result = button == SAVE ? 1 : button == -1 ? -1 : 0;
		if (button == SAVE)
		{
			flags &= ~(ICONF_BORDER_OFF | ICONF_BORDER_ON | ICONF_NO_LABEL);
			if (atoi(numbers[1]) != border)
				flags |= atoi(numbers[1]) ? ((GetLibraryFlags() & LIBDF_BORDERS_OFF) ? ICONF_BORDER_ON : 0)
										  : ICONF_BORDER_OFF;
			else
				flags |= GetIconFlags(shown) & (ICONF_BORDER_OFF | ICONF_BORDER_ON);
			if (!atoi(numbers[2]))
				flags |= ICONF_NO_LABEL;
			if (!icon_volume_save(data, shown, own != NULL, argb, flags))
			{
				Fault(IoErr(), (STRPTR)v->file, v->message, sizeof(v->message));
				if (linux_dialog_program(v->program, sizeof(v->program)))
					native_message(data, v->program, v->title, v->message);
				result = 0;
			}
		}
	}
	if (shown)
		FreeDiskObject(shown);
	FreeVec(pixels);
	FreeVec(v);
	return result;
}
#endif

short icon_info(icon_data *data, char *name, struct Node *next)
{
	short ret = 1;

#ifdef DOPUS_AXRT
	size_t len = strlen(name);
	if (len && name[len - 1] == ':')
	{
		ret = icon_volume_native(data, name, next);
		// Edit icon...: the icon in GTK too
		if (ret == ICON_VOLUME_EDIT)
			ret = icon_volume_edit(data, name);
		if (ret >= 0)
			return ret;
		icon_load_volume(data, name);
	}
	else
	{
		ret = icon_object_native(data, name, next);
		if (ret >= 0)
			return ret;
		icon_load_object(data, name);
	}
	ret = 1;
#else
	icon_load_object(data, name);
#endif

	// Store icon name
	strcpy(data->icon_name, data->name);

	// Invalid icon?
	if (!data->icon)
	{
		icon_free(data);
		return 1;
	}

	// Store type
	data->icon_type = data->icon->do_Type;

	// Store program name
	strcpy(data->prog_name, data->name);

	// Default to newicon image
	data->icon_mode = 1;

	if (!openwindow(data, next ? 1 : 0))
	{
		icon_free(data);
		return 1;
	}

	// Clear 'strip' flags
	data->strip_newicon = 0;
	data->strip_oldicon = 0;

	// Event loop
	FOREVER
	{
		struct IntuiMessage *msg;
		struct AppMessage *amsg;
		DOpusNotify *nmsg;
		IPCMessage *imsg;
		BOOL quit_flag = 0;

		// AppMessages?
		if (data->app_window)
		{
			// Get messages
			while ((amsg = (struct AppMessage *)GetMsg(data->app_port)))
			{
				// Valid argument?
				if (amsg->am_NumArgs > 0 && !data->busy)
				{
					// Get icon name
					GetWBArgPath(&amsg->am_ArgList[0], data->name, 256);

					icon_drop(data, amsg->am_MouseX, amsg->am_MouseY);
				}

				// Reply message
				ReplyMsg((struct Message *)amsg);
			}
		}

		// Notify messages?
		if (data->notify_port)
		{
			while ((nmsg = (DOpusNotify *)GetMsg(data->notify_port)))
			{
				if (nmsg->dn_Type != DN_APP_WINDOW_LIST)
					D(bug("** Icon module: Ignoring notify %lx\n", (unsigned long)nmsg->dn_Type));

				ReplyFreeMsg(nmsg);
			}
		}

		// IPC messages?
		if (data->ipc)
		{
			while ((imsg = (IPCMessage *)GetMsg(data->ipc->command_port)))
			{
				Point *p;

				// Abort?
				if ((imsg->command == IPC_ABORT || imsg->command == IPC_QUIT) && !data->busy)
				{
					quit_flag = 1;
					ret = 0;
				}

				else if (imsg->command == ICONINFO_TOOLTYPE && !data->busy)
				{
					Att_Node *node;
					GL_Object *obj;
					ULONG drop_item;
					IPTR line;
					Att_Node *drop_node;

					data->modified = TRUE;

					// Remove list from lister
					SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

					// Create a new node
					node = tooltype_newnode(data->tool_list, imsg->data, 0, 0);

					obj = GetObject(data->list, GAD_ICON_TOOLTYPES);
					p = imsg->data_free;

					p->x -= data->window->LeftEdge;
					p->y -= data->window->TopEdge;

					// Dropped on listview?
					if (CheckObjectArea(obj, p->x, p->y))
					{
						line = (p->x << 16) | p->y;

						// DLV_GetLine stores an IPTR
						GetAttr(DLV_GetLine, (Object *)GADGET(obj), &line);
						drop_item = (ULONG)line;

						// Find drop node
						if (drop_item != -1)
						{
							drop_node = Att_FindNode(data->tool_list, drop_item);

							Att_PosNode(data->tool_list, node, drop_node);
						}
					}

					// Attach list to lister
					SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);

					// Edit node
					icon_fix_toolgads(data, node);

					// Set new flag
					data->tool_new = 1;
				}

				else if (imsg->command == ICONINFO_ICON && !data->busy)
				{
					p = imsg->data_free;

					strcpy(data->name, imsg->data);

					icon_drop(data, p->x - data->window->LeftEdge, p->y - data->window->TopEdge);
				}

				else if (imsg->command == IPC_GOT_GOODBYE)
				{
					icon_edit_reload(data);

					ClearWindowBusy(data->window);
					data->busy = FALSE;
				}
				else
					D(bug("** Icon module unknown IPC msg %lx\n", imsg->command));

				IPC_Reply(imsg);
			}
		}

		// Intuition messages
		while ((msg = GetWindowMsg(data->window->UserPort)))
		{
			struct IntuiMessage msg_copy;

			// Copy message and reply
			msg_copy = *msg;
			ReplyWindowMsg(msg);

			switch (msg_copy.Class)
			{
			case IDCMP_NEWSIZE:
				icon_draw_icon(data);
				break;

			case IDCMP_INTUITICKS:
				++data->tick_count;
				break;

			case IDCMP_MOUSEMOVE:
				if (data->draginfo)
				{
					ShowDragImage(
						data->draginfo, data->screen->MouseX + data->drag_x, data->screen->MouseY + data->drag_y);
				}
				break;

			// Close window
			case IDCMP_CLOSEWINDOW:
				quit_flag = 1;
				break;

			// Gadget
			case IDCMP_GADGETUP:
				switch (((struct Gadget *)msg_copy.IAddress)->GadgetID)
				{
				// Skip/Cancel
				case GAD_ICON_CANCEL:
					ret = 0;
				case GAD_ICON_NEXT:
					quit_flag = 1;
					icon_fix_toolgads(data, 0);
					break;

				// Save
				case GAD_ICON_SAVE:
					SetWindowBusy(data->window);
					icon_fix_toolgads(data, 0);
					if (!icon_save(data, data->icon_name, TRUE))
					{
						ClearWindowBusy(data->window);
						break;
					}
					quit_flag = 1;
					ret = 2;
					break;

				// Tooltype selected
				case GAD_ICON_TOOLTYPES: {
					Att_Node *node;

					// Get selected node
					if ((node = Att_FindNode(data->tool_list, msg_copy.Code)))
					{
						// Edit this node
						icon_fix_toolgads(data, node);
					}
				}
				break;

				// New
				case GAD_ICON_TOOLTYPES_NEW: {
					Att_Node *node;

					// Remove list from lister
					SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

					// Create a new node
					node = tooltype_newnode(data->tool_list, 0, 0, 0);

					// If there's a currently selected node, position before that
					if (data->edit_tool && !data->tool_new)
						Att_PosNode(data->tool_list, node, data->edit_tool);

					// Attach list to lister
					SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);

					// Edit node
					icon_fix_toolgads(data, node);

					// Set new flag
					data->tool_new = 1;
				}
				break;

				// Delete tooltype
				case GAD_ICON_TOOLTYPES_DELETE:

					data->modified = TRUE;

					// Clear edit field
					SetGadgetValue(data->list, GAD_ICON_TOOLTYPES_EDIT, 0);

					// End editing
					icon_fix_toolgads(data,
									  (data->edit_tool && data->edit_tool->node.ln_Succ->ln_Succ)
										  ? (Att_Node *)data->edit_tool->node.ln_Succ
										  : 0);
					break;

				// Sort tooltypes
				case GAD_ICON_TOOLTYPES_SORT: {
					Att_List *newlist;
					Att_Node *oldnode, *newnode;
					ULONG sort_flags = ADDNODE_SORT;
					BOOL ok = TRUE;

					// Shift key used?  Seperate enabled and disabled toolltypes
					if (msg_copy.Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
						sort_flags |= SORT_TOOLTYPE_SEPERATED;

					if ((newlist = Att_NewList(LISTF_POOL)))
					{
						data->modified = TRUE;

						data->edit_tool = 0;

						SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

						for (oldnode = (Att_Node *)data->tool_list->list.lh_Head; ok && oldnode->node.ln_Succ;
							 oldnode = (Att_Node *)oldnode->node.ln_Succ)
						{
							if (!(newnode =
									  tooltype_newnode(newlist, oldnode->node.ln_Name, oldnode->data, sort_flags)))
								ok = FALSE;
						}

						if (ok)
						{
							Att_RemList(data->tool_list, 0);

							data->tool_list = newlist;
						}
						else
						{
							Att_RemList(newlist, 0);
						}

						SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);

						// End editing
						icon_fix_toolgads(data, 0);
					}
				}
				break;

				// Return pressed on edit field
				case GAD_ICON_TOOLTYPES_EDIT:

					data->modified = TRUE;

					// End editing
					icon_fix_toolgads(data, 0);
					break;

				// Default tool glass
				case GAD_ICON_DEFAULT_TOOL_GLASS:
					if (WINREQUESTER(data->window))
					{
						// Make window busy
						SetWindowBusy(data->window);

						strcpy(data->buffer, (char *)GetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL));
						*PathPart(data->buffer) = 0;

						// Put up file requester
						if (!(AslRequestTags(WINREQUESTER(data->window),
											 ASLFR_Window,
											 data->window,
											 ASLFR_InitialDrawer,
											 data->buffer,
											 ASLFR_InitialFile,
											 FilePart((char *)GetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL)),
											 ASLFR_Flags1,
											 FRF_PRIVATEIDCMP,
											 TAG_END)))
						{
							ClearWindowBusy(data->window);
							break;
						}

						data->modified = TRUE;

						// Build filename
						strcpy(data->buffer, WINREQUESTER(data->window)->fr_Drawer);
						AddPart(data->buffer, WINREQUESTER(data->window)->fr_File, 256);

						// Update gadgets
						SetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL, (IPTR)data->buffer);

						ClearWindowBusy(data->window);
					}
					break;
				}
				break;

			// Mouse buttons
			case IDCMP_MOUSEBUTTONS:

				if (data->draginfo)
				{
					// Dropped?
					if (msg_copy.Code == SELECTUP)
					{
						if (msg_copy.Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
							drag_end(data, 2);
						else
							drag_end(data, 1);
					}

					// Aborted?
					else if (msg_copy.Code == MENUDOWN)
						drag_end(data, 0);

					break;
				}

				// Click within icon area?
				if (msg_copy.Code == SELECTDOWN && msg_copy.MouseX >= data->icon_area.MinX &&
					msg_copy.MouseX <= data->icon_area.MaxX && msg_copy.MouseY >= data->icon_area.MinY &&
					msg_copy.MouseY <= data->icon_area.MaxY)
				{
					// Switch to other image?
					if (data->image[1])
						data->image_num = 1 - data->image_num;

					// Show icon
					icon_draw_icon(data);

					drag_start_window(
						data, data->icon_area.MinX - msg_copy.MouseX, data->icon_area.MinY - msg_copy.MouseY);
				}

				// Menu?
				else if (msg_copy.Code == MENUDOWN)
				{
					short res;

					// Do pop-up menu
					if ((res = DoPopUpMenu(data->window, &data->menu, 0, MENUDOWN)) > -1)
					{
						ULONG flags;

						// Get flags
						flags = GetIconFlags(data->icon);

						// Look at result
						switch (res)
						{
						// Borderless?
						case MENU_BORDERLESS:

							data->modified = TRUE;

							// Set flag?
							if (data->menu_items[IIM_BORDERLESS].flags & POPUPF_CHECKED)
							{
								flags &= ~ICONF_BORDER_OFF;
								if (GetLibraryFlags() & LIBDF_BORDERS_OFF)
									flags |= ICONF_BORDER_ON;
								else
									flags &= ~ICONF_BORDER_ON;
							}
							else
							{
								flags |= ICONF_BORDER_OFF;
								flags &= ~ICONF_BORDER_ON;
							}
							break;

						// No label
						case MENU_NO_LABEL:

							data->modified = TRUE;

							// Set flag?
							if (data->menu_items[IIM_LABEL].flags & POPUPF_CHECKED)
								flags &= ~ICONF_NO_LABEL;
							else
								flags |= ICONF_NO_LABEL;
							break;

						// Strip NewIcons/OldIcons
						case MENU_STRIP_NEWICONS:
						case MENU_STRIP_OLD:

							// Show warning
							SetWindowBusy(data->window);

							if (SimpleRequestTags(data->window,
												  data->title,
												  GetString(locale, MSG_OK_CANCEL),
												  GetString(locale,
															(res == MENU_STRIP_NEWICONS) ? MSG_STRIP_WARNING
																						 : MSG_STRIP_WARNING_OLD)))
							{
								data->modified = TRUE;

								// Disable 'strip' items in menu
								data->menu_items[IIM_STRIP_NEWICONS].flags |= POPUPF_DISABLED;
								data->menu_items[IIM_STRIP_OLD].flags |= POPUPF_DISABLED;
								data->menu_items[IIM_NEWICONS].flags |= POPUPF_DISABLED;
								data->menu_items[IIM_OLDICONS].flags |= POPUPF_DISABLED;

								// Strip original?
								if (res == MENU_STRIP_OLD)
								{
									// Only newicon image left
									data->which_images = 2;

									// Set flag to strip original
									data->strip_oldicon = 1;

									// Switch to show NewIcon
									icon_switch_image(data, 1);

									// Report whether new icon or not
									build_title(data);
									SetWindowTitles(data->window, data->title, (STRPTR)-1);
								}

								// Strip NewIcons
								else if (icon_switch_image(data, 0))
								{
									// Only original image left
									data->which_images = 0;

									// Set flag to strip NewIcons
									data->strip_newicon = 1;

									// Report whether new icon or not
									build_title(data);
									SetWindowTitles(data->window, data->title, (STRPTR)-1);

									data->newicon_path[0] = 0;
								}
							}
							ClearWindowBusy(data->window);
							break;

						// Show NewIcons image
						case MENU_NEWICONS:

							// Show image
							icon_switch_image(data, 1);
							break;

						// Show original image
						case MENU_OLDICONS:

							// Show image
							icon_switch_image(data, 0);
							break;

						// Edit
						case MENU_ICON_EDIT:

							icon_edit(data);
							break;

						// Pick editor
						case MENU_ICON_PICK_EDITOR:

							icon_pick_editor(data);
							break;

						// Type
						case MENU_DISK:
						case MENU_DRAWER:
						case MENU_TOOL:
						case MENU_PROJECT:
						case MENU_GARBAGE:

						{
							int new_type = WBPROJECT;

							switch (res)
							{
							case MENU_DISK:
								new_type = WBDISK;
								break;

							case MENU_DRAWER:
								new_type = WBDRAWER;
								break;

							case MENU_TOOL:
								new_type = WBTOOL;
								break;

							case MENU_PROJECT:
								new_type = WBPROJECT;
								break;

							case MENU_GARBAGE:
								new_type = WBGARBAGE;
								break;
							}

							if (new_type != data->icon_type)
							{
								data->modified = TRUE;

								data->icon_type = new_type;
								data->icon->do_Type = data->icon_type;

								closewindow(data);

								openwindow(data, next ? 1 : 0);
							}
						}
						break;
						}

						// Set flags
						SetIconFlags(data->icon, flags);
					}
				}
				break;

			// Key press
			case IDCMP_RAWKEY:

				// Help?
				if (msg_copy.Code == 0x5f && !(msg_copy.Qualifier & VALID_QUALIFIERS))
				{
					// Valid main IPC?
					if (data->main_ipc)
					{
						// Set busy pointer
						SetWindowBusy(data->window);

						// Send help request
						IPC_Command(data->main_ipc, IPC_HELP, (1 << 31), "IconInfo", 0, (struct MsgPort *)-1);

						// Clear busy pointer
						ClearWindowBusy(data->window);
					}
				}
				break;

			// IDCMP update
			case IDCMP_IDCMPUPDATE: {
				struct TagItem *tags = (struct TagItem *)msg_copy.IAddress;
				short item;

				// Check ID
				if (GetTagData(GA_ID, 0, tags) != GAD_ICON_TOOLTYPES)
					break;

				// Get item
				if ((item = GetTagData(DLV_DragNotify, -1, tags)) != -1)
				{
					// Start the drag
					drag_start(data,
							   item,
							   GetTagData(GA_Width, 0, tags),
							   GetTagData(GA_Height, 0, tags),
							   -GetTagData(GA_RelRight, 0, tags),
							   -GetTagData(GA_RelBottom, 0, tags));
				}
			}
			break;
			}
		}

		if (quit_flag)
			break;

		// Check for drag and drop deadlock
		if (data->draginfo && CheckTimer(data->timer))
		{
			// Deadlocked?
			if (data->tick_count == data->last_tick)
			{
				//	D(bug( "** drag and drop deadlock!\n" ));
				drag_end(data, 0);
			}

			// Not deadlock, restart timer
			else
			{
				StartTimer(data->timer, 0, 500000);
				data->last_tick = data->tick_count;
			}
		}

		Wait(1 << data->window->UserPort->mp_SigBit | ((data->app_port) ? 1 << data->app_port->mp_SigBit : 0) |
			 ((data->notify_port) ? 1 << data->notify_port->mp_SigBit : 0) |
			 ((data->ipc) ? 1 << data->ipc->command_port->mp_SigBit : 0));
	}

	// Free stuff
	icon_free(data);

	// Close window
	closewindow(data);

	return ret;
}

// Display icon image
void icon_draw_icon(icon_data *data)
{
	struct Region *region, *old_region = 0;
	struct Image *image;
#ifndef USE_DRAWICONSTATE
	struct BitMap bitmap;
#endif
	short x, y;

	// Get image to display
	if (!(image = data->image[data->image_num]))
		return;

	// Create clip region
	if ((region = NewRegion()))
	{
		OrRectRegion(region, &data->icon_area);
		old_region = InstallClipRegion(data->window->WLayer, region);
	}

#ifdef USE_DRAWICONSTATE
	{
		struct Rectangle rect;
		if (GetIconRectangle(data->window->RPort, data->icon, NULL, &rect, ICONDRAWA_Borderless, TRUE, TAG_DONE))
		{
			image->Width = rect.MaxX - rect.MinX + 1;
			image->Height = rect.MaxY - rect.MinY + 1;
		}
	}
#elif defined(__MORPHOS__)
	if (ISOWN(data->icon))
	{
		struct OwnDiskObject *o = (APTR)data->icon;
		image->Width = o->pngimage_width;
		image->Height = o->pngimage_height;
	}
#endif

	// Get coordinates to display icon
	x = (1 + data->icon_area.MaxX - data->icon_area.MinX - image->Width) >> 1;
	y = (1 + data->icon_area.MaxY - data->icon_area.MinY - image->Height) >> 1;

	// Erase region
	SetGadgetValue(data->list, GAD_ICON_IMAGE, 0);

#ifdef USE_DRAWICONSTATE
	DrawIconState(data->window->RPort,
				  data->icon,
				  NULL,
				  x + data->icon_area.MinX,
				  y + data->icon_area.MinY,
				  data->image_num ? IDS_SELECTED : IDS_NORMAL,
				  ICONDRAWA_Frameless,
				  TRUE,
				  ICONDRAWA_Borderless,
				  TRUE,
				  ICONDRAWA_EraseBackground,
				  TRUE,
				  TAG_DONE);
#else
	#if defined(__MORPHOS__)
	if (ISOWN(data->icon))
	{
		IPTR tags[] = {BLTBMA_USESOURCEALPHA, TRUE, TAG_DONE};
		struct OwnDiskObject *o = (APTR)data->icon;
		BltBitMapRastPortAlpha(data->image_num ? o->pngimage2 : o->pngimage,
							   0,
							   0,
							   data->window->RPort,
							   x + data->icon_area.MinX,
							   y + data->icon_area.MinY,
							   o->pngimage_width,
							   o->pngimage_height,
							   (struct TagItem *)&tags);
	}
	else
	#endif
	{
		// Get icon as bitmap
		image_to_bitmap(data, image, &bitmap, data->window->RPort->BitMap->Depth);

		// Draw icon
		BltBitMapRastPort(&bitmap,
						  0,
						  0,
						  data->window->RPort,
						  x + data->icon_area.MinX,
						  y + data->icon_area.MinY,
						  image->Width,
						  image->Height,
						  0xc0);
	}
#endif

	// Free region
	if (region)
	{
		InstallClipRegion(data->window->WLayer, old_region);
		DisposeRegion(region);
	}
}

// Fix tooltype gadgets
void icon_fix_toolgads(icon_data *data, Att_Node *sel)
{
	ULONG seconds, micros;

	// Get double-click time
	CurrentTime(&seconds, &micros);

	// Tooltype selected currently?
	if (data->edit_tool)
	{
		// Get edited tooltype
		strcpy(data->buffer, (char *)GetGadgetValue(data->list, GAD_ICON_TOOLTYPES_EDIT));

		// Same as new selection?
		if (sel == data->edit_tool)
		{
			// Test double click
			if (DoubleClick(data->seconds, data->micros, seconds, micros))
			{
				// Is tooltype currently disabled?
				if (data->buffer[0] == '(' && data->buffer[strlen(data->buffer) - 1] == ')')
				{
					// Enable it
					strcpy(data->buffer, data->buffer + 1);
					data->buffer[strlen(data->buffer) - 1] = 0;
				}

				// It's enabled
				else
				{
					// Disable it
					data->buffer[0] = '(';
					strcpy(data->buffer + 1, (char *)GetGadgetValue(data->list, GAD_ICON_TOOLTYPES_EDIT));
					strcat(data->buffer, ")");
				}

				// Clear double-click time
				seconds = 0;
			}
		}

		// Remove list from lister
		SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

		// Null string?
		if (!data->buffer[0])
		{
			// Remove selected node
			Att_RemNode(data->edit_tool);

			// Was it the selected one?
			if (sel == data->edit_tool)
				sel = 0;
		}

		// Otherwise, replace node name
		else
		{
			data->modified = TRUE;
			Att_ChangeNodeName(data->edit_tool, data->buffer);
		}

		// Attach list to lister
		SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);
	}

	// Store double-click time
	data->seconds = seconds;
	data->micros = micros;

	// New tooltype selected?
	if (sel)
	{
		GL_Object *object;

		// Fill out edit field
		SetGadgetValue(data->list, GAD_ICON_TOOLTYPES_EDIT, (IPTR)sel->node.ln_Name);

		// Different to last selection?
		if (sel != data->edit_tool)
		{
			// Enable gadgets
			DisableObject(data->list, GAD_ICON_TOOLTYPES_EDIT, FALSE);
			DisableObject(data->list, GAD_ICON_TOOLTYPES_DELETE, FALSE);

			// Set selection
			SetGadgetValue(data->list, GAD_ICON_TOOLTYPES, Att_FindNodeNumber(data->tool_list, sel));
		}

		// Activate edit field
		if ((object = GetObject(data->list, GAD_ICON_TOOLTYPES_EDIT)))
			ActivateStrGad(GADGET(object), data->window);
	}

	// Otherwise
	else
	{
		// Clear edit field
		SetGadgetValue(data->list, GAD_ICON_TOOLTYPES_EDIT, 0);

		// Disable gadgets
		DisableObject(data->list, GAD_ICON_TOOLTYPES_EDIT, TRUE);
		DisableObject(data->list, GAD_ICON_TOOLTYPES_DELETE, TRUE);

		// No selection
		SetGadgetValue(data->list, GAD_ICON_TOOLTYPES, (ULONG)-1);
	}

	// Store edit node
	data->edit_tool = sel;

	// Clear new flag
	data->tool_new = 0;
}

// Convert an image to a bitmap
void image_to_bitmap(icon_data *data, struct Image *image, struct BitMap *bitmap, short depth)
{
	short plane = 1;
	long planesize;

	// Initialise bitmap
	InitBitMap(bitmap, depth, image->Width, image->Height);

	// Get plane size
	planesize = ((image->Width + 15) >> 4) * image->Height;

	// First plane pointer
	bitmap->Planes[0] = (PLANEPTR)image->ImageData;

	// More than 1 plane?
	if (image->Depth > 1)
	{
		// Get second plane pointer
		bitmap->Planes[plane++] = (PLANEPTR)(image->ImageData + planesize);

		// If it's 3 planes, under 39, we can remap it
		if (image->Depth == 3 && ((struct Library *)GfxBase)->lib_Version >= 39 && data->remap)
		{
			for (plane = 2; plane < depth; plane++)
				bitmap->Planes[plane] = (PLANEPTR)(image->ImageData + (planesize << 1));
		}

		// More than 2 planes?
		else if (image->Depth > 2)
		{
			for (plane = 2; plane < image->Depth; plane++)
				bitmap->Planes[plane] = (PLANEPTR)(image->ImageData + planesize * plane);
		}
	}

	// Clear extra planes
	for (; plane < depth; ++plane)
		bitmap->Planes[plane] = 0;
}

// Switch image
BOOL icon_switch_image(icon_data *data, short new)
{
	struct DiskObject *icon;
	BOOL ok = 0;

	// Get icon to use
	if (new)
		icon = data->new_newicon;
	else
		icon = data->new_oldicon;

	if (!icon)
		icon = data->icon;

	// Show new?
	if (new)
		ok = 1;

	// Stripped old image?
	else if (data->strip_oldicon)
		ok = 0;

	// Get pointer to original icon
	else if ((icon = GetOriginalIcon(icon)))
		ok = 1;

	// Ok?
	if (ok)
	{
		// Get original image pointers
		data->image[0] = (struct Image *)icon->do_Gadget.GadgetRender;
		data->image[1] = (struct Image *)icon->do_Gadget.SelectRender;

		data->icon_mode = new;
		data->image_num = 0;

		icon_draw_icon(data);

		// Fix flag
		if (new)
		{
			data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_CHECKED;
			data->menu_items[IIM_NEWICONS].flags |= POPUPF_CHECKED;
		}
		else
		{
			data->menu_items[IIM_OLDICONS].flags |= POPUPF_CHECKED;
			data->menu_items[IIM_NEWICONS].flags &= ~POPUPF_CHECKED;
		}
	}
	else
		data->menu_items[IIM_OLDICONS].flags &= ~POPUPF_CHECKED;

	return ok;
}

// Save icon
BOOL icon_save(icon_data *data, char *save_name, BOOL err)
{
	BOOL ok = FALSE;
	char **types = 0;
	short count = 0;
	struct DiskObject *icon_pointer;

	if (IconBase->lib_Version >= 44)
		return (icon_save_44(data, save_name, err));

	// Backup icon information
	CopyMem((char *)data->icon, (char *)&data->icon_copy, sizeof(struct DiskObject));

	// If we're stripping a NewIcon, use copy
	icon_pointer = (data->strip_newicon) ? &data->icon_copy : data->icon;

	// Get stack
	icon_pointer->do_StackSize = GetGadgetValue(data->list, GAD_ICON_STACK);

	// Get default tool
	icon_pointer->do_DefaultTool = (char *)GetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL);

	// Any tooltypes?
	if ((count += Att_NodeCount(data->tool_list)) > 0)
	{
		// Allocate tooltype array
		if ((types = AllocVec(sizeof(char *) * (count + 1), MEMF_CLEAR)))
		{
			short num = 0;
			Att_Node *node;

			// Fill in tooltype pointers
			for (node = (Att_Node *)data->tool_list->list.lh_Head; node->node.ln_Succ;
				 node = (Att_Node *)node->node.ln_Succ)
			{
				types[num++] = node->node.ln_Name;
			}
		}
	}
	icon_pointer->do_ToolTypes = (STRPTR *)types;

	if (NewIconBase)
	{
		struct NewDiskObject *dest;
		struct DiskObject *oldobj;
		struct NewDiskObject *newobj = 0;

		// Try to get destination icon
		if (!(dest = GetNewDiskObject((APTR)data->icon_name)))
			dest = GetDefNewDiskObject(data->icon_type);

		if (dest)
		{
			char *old_DefaultTool;
			char **old_ToolTypes;
			APTR old_Render, old_Select;
			struct ChunkyImage *old_Normal, *old_Selected;

			// Save icon pointers
			old_DefaultTool = dest->ndo_StdObject->do_DefaultTool;
			old_ToolTypes = (char **)dest->ndo_StdObject->do_ToolTypes;
			old_Render = dest->ndo_StdObject->do_Gadget.GadgetRender;
			old_Select = dest->ndo_StdObject->do_Gadget.SelectRender;
			old_Normal = dest->ndo_NormalImage;
			old_Selected = dest->ndo_SelectedImage;

			// Set new icon pointers
			dest->ndo_StdObject->do_StackSize = icon_pointer->do_StackSize;
			dest->ndo_StdObject->do_DefaultTool = icon_pointer->do_DefaultTool;
			dest->ndo_StdObject->do_ToolTypes = icon_pointer->do_ToolTypes;

			// Standard images
			if (data->strip_oldicon)
			{
				dest->ndo_StdObject->do_Gadget.GadgetRender = &oldicon_image;
				dest->ndo_StdObject->do_Gadget.SelectRender = 0;
				dest->ndo_StdObject->do_Gadget.Width = 1;
				dest->ndo_StdObject->do_Gadget.Height = 1;
				dest->ndo_StdObject->do_Gadget.Flags = GFLG_GADGHCOMP | GFLG_GADGIMAGE;
			}
			else
			{
				if (data->new_oldicon)
					oldobj = GetOriginalIcon(data->new_oldicon);
				else
					oldobj = GetOriginalIcon(data->icon);

				if (oldobj)
				{
					dest->ndo_StdObject->do_Gadget.GadgetRender = oldobj->do_Gadget.GadgetRender;
					dest->ndo_StdObject->do_Gadget.SelectRender = oldobj->do_Gadget.SelectRender;
					dest->ndo_StdObject->do_Gadget.Width = oldobj->do_Gadget.Width;
					dest->ndo_StdObject->do_Gadget.Height = oldobj->do_Gadget.Height;
					dest->ndo_StdObject->do_Gadget.Flags = oldobj->do_Gadget.Flags;
				}
			}

			// Newicon images
			if (data->strip_newicon)
			{
				dest->ndo_NormalImage = 0;
				dest->ndo_SelectedImage = 0;
			}
			else
			{
				if (data->new_newicon)
					newobj = ((struct NewIconDiskObject *)data->new_newicon)->nido_NewDiskObject;
				else if (GetIconType(data->icon) == ICON_NEWICON)
					newobj = ((struct NewIconDiskObject *)data->icon)->nido_NewDiskObject;

				if (newobj)
				{
					dest->ndo_NormalImage = newobj->ndo_NormalImage;
					dest->ndo_SelectedImage = newobj->ndo_SelectedImage;
				}
			}

			dest->ndo_StdObject->do_Type = data->icon_type;

			// Set border / label flags
			SetIconFlags(dest->ndo_StdObject, GetIconFlags(data->icon));

			// Save icon with new image
			if (PutNewDiskObject((APTR)save_name, dest))
			{
				data->modified = FALSE;
				ok = TRUE;
			}
			else if (err)
			{
				char buf[200], name[115];
				lsprintf(name, "%s.info", (IPTR)FilePart(save_name));
				Fault(IoErr(), name, buf, sizeof(buf));
				AsyncRequestTags(data->ipc,
								 REQTYPE_SIMPLE,
								 data->window,
								 0,
								 0,
								 AR_Window,
								 (IPTR)data->window,
								 AR_Message,
								 (IPTR)buf,
								 AR_Button,
								 (IPTR)GetString(locale, MSG_OK),
								 TAG_DONE);
			}

			// Restore icon pointers
			dest->ndo_StdObject->do_DefaultTool = old_DefaultTool;
			dest->ndo_StdObject->do_ToolTypes = (STRPTR *)old_ToolTypes;
			dest->ndo_StdObject->do_Gadget.GadgetRender = old_Render;
			dest->ndo_StdObject->do_Gadget.SelectRender = old_Select;
			dest->ndo_NormalImage = old_Normal;
			dest->ndo_SelectedImage = old_Selected;

			// Free icon
			FreeNewDiskObject(dest);
		}
	}
	else
	{
		struct DiskObject *obj;

		obj = data->new_oldicon ? data->new_oldicon : data->icon;

		// Set image pointers
		icon_pointer->do_Gadget.GadgetRender = (struct Image *)obj->do_Gadget.GadgetRender;
		icon_pointer->do_Gadget.SelectRender = (struct Image *)obj->do_Gadget.SelectRender;

		icon_pointer->do_Gadget.Flags = obj->do_Gadget.Flags;
		icon_pointer->do_Gadget.Width = obj->do_Gadget.Width;
		icon_pointer->do_Gadget.Height = obj->do_Gadget.Height;

		icon_pointer->do_Type = data->icon_type;

		// Set border / label flags
		SetIconFlags(icon_pointer, GetIconFlags(data->icon));

		// Save icon
		if (PutDiskObject(save_name, icon_pointer))
		{
			data->modified = FALSE;
			ok = TRUE;
		}
		else if (err)
		{
			char buf[200], name[115];
			lsprintf(name, "%s.info", (IPTR)FilePart(save_name));
			Fault(IoErr(), name, buf, sizeof(buf));
			AsyncRequestTags(data->ipc,
							 REQTYPE_SIMPLE,
							 data->window,
							 0,
							 0,
							 AR_Window,
							 (IPTR)data->window,
							 AR_Message,
							 (IPTR)buf,
							 AR_Button,
							 (IPTR)GetString(locale, MSG_OK),
							 TAG_DONE);
		}
	}

	// Restore icon information
	if (!data->strip_newicon)
		CopyMem((char *)&data->icon_copy, (char *)data->icon, sizeof(struct DiskObject));

	// Comment field?
	if (GetObject(data->list, GAD_ICON_COMMENT))
		SetComment(save_name, (char *)GetGadgetValue(data->list, GAD_ICON_COMMENT));

	// Protection bits?
	if (GetObject(data->list, GAD_ICON_PROTECTION) && data->prot_list)
	{
		Att_Node *node;
		ULONG prot;

		// Get all bits we don't change
		prot = data->fib.fib_Protection;
		prot &= ~(FIBF_SCRIPT | FIBF_ARCHIVE | FIBF_READ | FIBF_WRITE | FIBF_EXECUTE | FIBF_DELETE);

		// Go through protection nodes
		for (node = (Att_Node *)data->prot_list->list.lh_Head; node->node.ln_Succ;
			 node = (Att_Node *)node->node.ln_Succ)
		{
			// Is this bit set?
			if (node->node.lve_Flags & LVEF_SELECTED)
			{
				if (node->data < 2)
					prot |= protect_lookup[node->data];
			}
			else if (node->data > 1)
				prot |= protect_lookup[node->data];
		}

		// Set protection
		SetProtection(save_name, prot);
	}

	// Free tooltype array
	if (types)
		FreeVec(types);

	return ok;
}

// Special compare routine for tooltype strings
int tooltype_strcmp(char *name1, char *name2, ULONG flags)
{
	// Ignore euro quotes if both are authors
	if (tooltype_quote(name1) && tooltype_quote(name2))
	{
		name1 = tooltype_skip_quotes(name1);
		name2 = tooltype_skip_quotes(name2);
	}

	// Author comes before all else
	else if (tooltype_quote(name1))
		return -1;

	else if (tooltype_quote(name2))
		return 1;

	// Enabled tooltypes at top when seperated
	else if (flags & SORT_TOOLTYPE_SEPERATED)
	{
		if (name1[0] == '(')
			return 1;

		else if (name2[0] == '(')
			return -1;
	}

	// Ignore brackets when not seperated
	else
	{
		if (name1[0] == '(')
			++name1;

		if (name2[0] == '(')
			++name2;
	}

	return stricmp(name1, name2);
}

// Modified Att_NewNode for tooltype sorting
Att_Node *tooltype_newnode(Att_List *list, char *name, ULONG data, ULONG flags)
{
	Att_Node *node;
	BOOL added = 0;

	// Valid list?
	if (!list)
		return 0;

	// Lock list
	LockAttList(list, TRUE);

	// Allocate node
	if (!(node = AllocMemH(list->memory, sizeof(Att_Node))))
	{
		UnlockAttList(list);
		return 0;
	}

	// If name supplied, create a copy of it
	if (name)
	{
		if (!(node->node.ln_Name = AllocMemH(list->memory, strlen(name) + 1)))
		{
			FreeMemH(node);
			UnlockAttList(list);
			return 0;
		}
		strcpy(node->node.ln_Name, name);
	}

	// Store data and list pointer
	node->data = data;
	node->list = list;

	// Alphabetical sort?
	if ((flags & ADDNODE_SORT) && name)
	{
		Att_Node *posnode, *lastnode = 0;
		short match;

		// Go through existing nodes
		posnode = (Att_Node *)list->list.lh_Head;
		while (posnode->node.ln_Succ)
		{
			// Compare new node name against existing name
			if ((match = tooltype_strcmp(name, posnode->node.ln_Name, flags & SORT_TOOLTYPE_SEPERATED)) <= 0)
			{
				// If exclusive flag is set and we matched exactly, reject this node
				if ((flags & ADDNODE_EXCLUSIVE) && match == 0)
				{
					FreeMemH(node->node.ln_Name);
					FreeMemH(node);
					UnlockAttList(list);
					return 0;
				}

				// Insert into list
				Insert((struct List *)list, (struct Node *)node, (struct Node *)lastnode);
				added = 1;
				break;
			}
			lastnode = posnode;
			posnode = (Att_Node *)posnode->node.ln_Succ;
		}
	}

	// If not added by a sort, add to end
	if (!added)
		AddTail((struct List *)list, (struct Node *)node);

	// Unlock the list
	UnlockAttList(list);

	return node;
}

// Icon drop for V44

void icon_drop_44(icon_data *data, int x, int y)
{
	struct IntuiMessage *msg;
	struct DiskObject *icon;
	short len;
	int failed = 0;

	// Disk icon?
	if (data->name[strlen(data->name) - 1] == ':')
		strcat(data->name, "Disk");

	// Already have a .info suffix? Strip it if so
	if ((len = strlen(data->name)) > 5 && stricmp(data->name + len - 5, ".info") == 0)
		data->name[len - 5] = 0;

#ifdef __AROS__
	// maybe it's the Ram Disk?
	if (!stricmp(data->name, "RAM Disk:Disk"))
	{
		icon = GetIconTags(
			"envarc:sys/def_ram", ICONGETA_FailIfUnavailable, TRUE, ICONGETA_Screen, data->window->WScreen, TAG_DONE);
		data->icon->do_Type = WBDISK;
	}
	else
#endif
		icon = GetIconTags(
			data->name, ICONGETA_FailIfUnavailable, TRUE, ICONGETA_Screen, (IPTR)data->window->WScreen, TAG_DONE);

	// Try and get icon
	if (icon)
	{
		int area = 0;
		ULONG old_idcmp = data->window->IDCMPFlags;
		int image_changed = 0;
		short res = -1;

		// Dropped in icon area?
		if (CheckObjectArea(GetObject(data->list, GAD_ICON_IMAGE), x, y))
			area = AREA_TYPE_ICON_IMAGE;

		// Dropped in tooltypes area?
		else if (CheckObjectArea(GetObject(data->list, GAD_ICON_TOOLTYPES), x, y))
			area = AREA_TYPE_ICON_TOOLTYPES;

		// Initialize poup menu options
		NewList((struct List *)&data->dropmenu);

		// Add icon options if not in tooltypes area
		if (area != AREA_TYPE_ICON_TOOLTYPES)
		{
			data->dropmenu_items[IDM_OLDICONS].flags &= ~POPUPF_DISABLED;
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_OLDICONS]);
		}

		// Add 'copy tooltypes' to dropmenu
		if (area == 0 && data->icon_type != WBDISK && icon->do_ToolTypes && icon->do_ToolTypes[0])
		{
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_BAR]);
			AddTail((struct List *)&data->dropmenu, (struct Node *)&data->dropmenu_items[IDM_TOOLTYPES]);
		}

		// make our window active again
		ActivateWindow(data->window);

		// Dropped in tooltypes area?
		if (area == AREA_TYPE_ICON_TOOLTYPES)
		{
			if (icon->do_ToolTypes && icon->do_ToolTypes[0])
				res = MENU_COPY_TOOLTYPES;
			else
				failed = 1;
		}

		else if (area == AREA_TYPE_ICON_IMAGE)
		{
			res = MENU_COPY_OLDICON;
		}
		// Else show popup
		else
		{
			// Disable intuiticks
			ModifyIDCMP(data->window, data->window->IDCMPFlags & ~IDCMP_INTUITICKS);

			// Flush port
			while ((msg = GetWindowMsg(data->window->UserPort)))
				ReplyWindowMsg(msg);

			// Re-enable intuiticks
			ModifyIDCMP(data->window, old_idcmp);

			// Popup menu
			res = DoPopUpMenu(data->window, &data->dropmenu, 0, SELECTDOWN);
		}

		switch (res)
		{
		// Popup aborted
		case -1:

			break;

		case MENU_COPY_OLDICON: {
			struct DiskObject *new;

			// create a new icon for V44 and and swap fields

			if ((new = DupDiskObject(icon, TAG_DONE)))
			{
				struct DrawerData *do_DrawerData;
				char *do_ToolWindow;

				// preserve old pointer data

				do_DrawerData = new->do_DrawerData;
				do_ToolWindow = new->do_ToolWindow;

				/* copy the relevant data from the original data into
				 * the copy; this will preserve the imagery associated
				 * with the copy
				 */

				new->do_CurrentX = icon->do_CurrentX;
				new->do_CurrentY = icon->do_CurrentY;
				new->do_DrawerData = icon->do_DrawerData;
				new->do_ToolWindow = icon->do_ToolWindow;

				// make sure new icon has type we are editing
				new->do_Type = data->icon_type;

				// Set border / label flags
				SetIconFlags(new, GetIconFlags(data->icon));

				image_changed = 1;

				// The old and new images are no longer stripped
				// these are unused now

				data->strip_oldicon = 0;
				data->strip_newicon = 0;

				// update image count and type
				data->which_images = 1;

				if (data->icon)
					FreeDiskObject(data->icon);

				data->icon = new;

				// recover old data
				icon->do_DrawerData = do_DrawerData;
				icon->do_ToolWindow = do_ToolWindow;
			}
		}

		break;

		case MENU_COPY_TOOLTYPES: {
			int num;

			data->modified = TRUE;

			// Remove list from lister
			SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, (APTR)~0);

			// Add tooltypes
			for (num = 0; icon->do_ToolTypes[num]; ++num)
				tooltype_newnode(data->tool_list, icon->do_ToolTypes[num], 0, 0);

			// Attach list to lister
			SetGadgetChoices(data->list, GAD_ICON_TOOLTYPES, data->tool_list);
		}
		break;
		}

		// Did we get a new icon image?
		if (image_changed)
		{
			data->modified = TRUE;

			// Report whether new icon or not
			build_title(data);
			SetWindowTitles(data->window, data->title, (STRPTR)-1);

			// Get icon image pointers
			icon_switch_image(data, data->icon_mode);
		}

		// Free icon
		FreeDiskObject(icon);
	}
	else
		failed = 1;

	// Failed
	if (failed)
		DisplayBeep(data->window->WScreen);
}

// Get icon full name
char *icon_fullname(char *name)
{
	char *full_name, *ptr;
	BPTR lock;
	short len;

	// Allocate buffer for full name
	if (!(full_name = AllocVec(300, 0)))
		return 0;

	// Copy name
	strcpy(full_name, name);
	ptr = full_name + strlen(full_name);
	strcat(full_name, ".info");

	// Lock icon
	if (!(lock = Lock(full_name, ACCESS_READ)))
	{
		// Strip .info
		*ptr = 0;
		if ((lock = Lock(full_name, ACCESS_READ)))
		{
			// Add .info back
			strcpy(ptr, ".info");
		}
	}

	// Got lock?
	if (lock)
	{
		// Expand path
		DevNameFromLockDopus(lock, full_name, 256);

		// Disk?
		if ((ptr = strchr(full_name, ':')) && stricmp(ptr + 1, "disk.info") == 0)
		{
			// Get real full name
			NameFromLock(lock, full_name, 256);

			// Strip after colon
			if ((ptr = strchr(full_name, ':')))
				*(ptr + 1) = 0;
		}

		// Unlock lock
		UnLock(lock);
	}

	// Strip .info from name
	if ((len = strlen(full_name)) > 5 && stricmp(full_name + len - 5, ".info") == 0)
	{
		// Strip it
		*(full_name + len - 5) = 0;
	}

	return full_name;
}

// Send icon notification
void icon_notify(char *name, ULONG flags, short delete)
{
	char *full_name;

	if (!(full_name = icon_fullname(name)))
		return;

	// Send notify message
	SendNotifyMsg(DN_WRITE_ICON, 0, delete, FALSE, full_name, 0);

	FreeVec(full_name);
}

// Save icon
BOOL icon_save_44(icon_data *data, char *save_name, BOOL err)
{
	BOOL ok = FALSE;
	char **types = 0;
	short count = 0;

	if (data->icon)
	{
		// set icon type
		data->icon->do_Type = data->icon_type;

		// Get stack
		data->icon->do_StackSize = GetGadgetValue(data->list, GAD_ICON_STACK);

		// Get default tool
		data->icon->do_DefaultTool = (char *)GetGadgetValue(data->list, GAD_ICON_DEFAULT_TOOL);

		// Any tooltypes?
		if ((count += Att_NodeCount(data->tool_list)) > 0)
		{
			// Allocate tooltype array
			if ((types = AllocVec(sizeof(char *) * (count + 1), MEMF_CLEAR)))
			{
				short num = 0;
				Att_Node *node;

				// Fill in tooltype pointers
				for (node = (Att_Node *)data->tool_list->list.lh_Head; node->node.ln_Succ;
					 node = (Att_Node *)node->node.ln_Succ)
				{
					types[num++] = node->node.ln_Name;
				}
			}
		}

		data->icon->do_ToolTypes = (STRPTR *)types;

		if (PutDiskObject(save_name, data->icon))
		{
			data->modified = FALSE;
			ok = TRUE;
		}
		else if (err)
		{
			char buf[200], name[115];
			lsprintf(name, "%s.info", (IPTR)FilePart(save_name));
			Fault(IoErr(), name, buf, sizeof(buf));
			AsyncRequestTags(data->ipc,
							 REQTYPE_SIMPLE,
							 data->window,
							 0,
							 0,
							 AR_Window,
							 (IPTR)data->window,
							 AR_Message,
							 (IPTR)buf,
							 AR_Button,
							 (IPTR)GetString(locale, MSG_OK),
							 TAG_DONE);
		}

		// Comment field?
		if (GetObject(data->list, GAD_ICON_COMMENT))
			SetComment(save_name, (char *)GetGadgetValue(data->list, GAD_ICON_COMMENT));

		// Protection bits?
		if (GetObject(data->list, GAD_ICON_PROTECTION) && data->prot_list)
		{
			Att_Node *node;
			ULONG prot;

			// Get all bits we don't change
			prot = data->fib.fib_Protection;
			prot &= ~(FIBF_SCRIPT | FIBF_ARCHIVE | FIBF_READ | FIBF_WRITE | FIBF_EXECUTE | FIBF_DELETE);

			// Go through protection nodes
			for (node = (Att_Node *)data->prot_list->list.lh_Head; node->node.ln_Succ;
				 node = (Att_Node *)node->node.ln_Succ)
			{
				// Is this bit set?
				if (node->node.lve_Flags & LVEF_SELECTED)
				{
					if (node->data < 2)
						prot |= protect_lookup[node->data];
				}
				else if (node->data > 1)
					prot |= protect_lookup[node->data];
			}

			// Set protection
			SetProtection(save_name, prot);
		}

		// Free tooltype array
		if (types)
			FreeVec(types);
	}

	return ok;
}
