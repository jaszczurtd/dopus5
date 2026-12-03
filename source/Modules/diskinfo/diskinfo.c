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

#include "diskinfo.h"
#include "math_replace.h"
#ifdef DOPUS_AXRT
	#include <string.h>
	#include <dopus/linux_mounts.h>
	#include "../../Library/linux_dialog.h"
	#include "../../Library/linux_dialog_host.h"
#endif

#ifdef DOPUS_AXRT
static BOOL diskinfo_native(diskinfo_data *data, IPCData *ipc, IPCData *main_ipc)
{
	char program[512];
	if (!linux_dialog_program(program, sizeof(program)))
		return FALSE;
	data->native_values = AllocVec(GAD_GRAPH * sizeof(*data->native_values), MEMF_CLEAR);
	if (!data->native_values)
		return FALSE;
	if (!diskinfo_info(data))
	{
		FreeVec(data->native_values);
		data->native_values = NULL;
		return FALSE;
	}
	const short rows[] = {GAD_NAME, GAD_TYPE, GAD_HANDLER, GAD_STATE, GAD_USED, GAD_FREE, GAD_CAPACITY, GAD_ERRORS};
	const ULONG labels[] = {MSG_NAME, MSG_TYPE, MSG_HANDLER, MSG_STATE, MSG_USED, MSG_FREE, MSG_CAPACITY, 0};
	struct DialogField fields[sizeof(rows) / sizeof(rows[0]) + 1];
	int count = 0;
	for (unsigned int i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
	{
		int id = rows[i];
		if (id == GAD_ERRORS && !data->native_values[id][0])
			continue;
		fields[count++] = (struct DialogField){
			.page = "",
			.label = labels[i] ? (const char *)GetString(locale, labels[i]) : "",
			.text = data->native_values[id],
			.kind = DIALOG_FIELD_TEXT,
			.maximum = id == GAD_NAME ? (int)sizeof(data->volume) - 1 : (int)sizeof(data->native_values[id]) - 1,
			.text_options =
				id == GAD_NAME && data->info.id_DiskState != ID_WRITE_PROTECTED ? 0 : DIALOG_TEXT_READ_ONLY};
	}
	fields[count++] = (struct DialogField){.page = "",
										   .label = GetString(locale, MSG_USED),
										   .kind = DIALOG_FIELD_METER,
										   .maximum = 100,
										   .number = data->native_used_percent};
	const char *buttons[] = {GetString(locale, MSG_OK), GetString(locale, MSG_CANCEL), "_Help"};
	char fonts[4];
	const struct DialogForm form = {
		.title = data->title,
		.buttons = buttons,
		.fields = fields,
		.button_count = main_ipc ? 3 : 2,
		.field_count = count,
		.default_button = 0,
		.cancel_button = 1,
		.changes_only = TRUE,
		.latin2 = GetVar("dopus/LinuxFonts", fonts, sizeof(fonts), GVF_GLOBAL_ONLY) > 0 && fonts[0] == '1'};
	BOOL handled = FALSE, reopen;
	do
	{
		reopen = FALSE;
		DialogHost *dialog = dialoghost_form(program, &form);
		if (!dialog)
			break;
		char name[sizeof(data->volume)];
		stccpy(name, data->volume, sizeof(name));
		BOOL shown = FALSE, done = FALSE;
		for (int idle = 0; shown || idle < 100;)
		{
			IPCMessage *message;
			while ((message = (IPCMessage *)GetMsg(ipc->command_port)))
			{
				if (message->command == IPC_QUIT || message->command == IPC_HIDE || message->command == IPC_ABORT)
					done = shown = TRUE;
				else if (message->command == IPC_ACTIVATE)
					dialoghost_activate(dialog);
				IPC_Reply(message);
			}
			if (done)
				break;
			int value;
			int event = dialoghost_read(dialog, 50, &value, data->buffer, sizeof(data->buffer));
			if (event == DIALOGHOST_SHOWN)
				shown = TRUE;
			else if (event == DIALOGHOST_FIELD && value == 0)
				stccpy(name, data->buffer, sizeof(name));
			else if (event == DIALOGHOST_BUTTON)
			{
				reopen = value == 2 && main_ipc;
				if (reopen)
					IPC_Command(main_ipc, IPC_HELP, 1UL << 31, "DiskInfo", 0, REPLY_NO_PORT);
				else if (value == 0 && data->info.id_DiskState != ID_WRITE_PROTECTED && strcmp(name, data->volume) &&
						 !Relabel(data->path, name))
					DisplayBeep(NULL);
				break;
			}
			else if (event == DIALOGHOST_NONE)
				++idle;
			else
				break;
		}
		dialoghost_stop(dialog);
		handled |= shown;
	} while (reopen);
	FreeVec(data->native_values);
	data->native_values = NULL;
	return handled;
}
#endif

// Show disk information
int LIBFUNC L_Module_Entry(REG(a0, struct List *files),
						   REG(a1, struct Screen *screen),
						   REG(a2, IPCData *ipc),
						   REG(a3, IPCData *main_ipc),
						   REG(d0, IPTR mod_id),
						   REG(d1, EXT_FUNC(func_callback)))
{
	diskinfo_data *data;

	// Allocate data
	if (!(data = AllocVec(sizeof(diskinfo_data), MEMF_CLEAR)))
		return 0;

	// Path supplied?
	if (files && !(IsListEmpty(files)))
	{
		// Copy path
		stccpy(data->path, files->lh_Head->ln_Name, sizeof(data->path));
	}

	// Otherwise
	else
	{
		// Get path
		if (!(func_callback(EXTCMD_GET_SOURCE, IPCDATA(ipc), data->path)))
		{
			FreeVec(data);
			return 0;
		}

		// Unlock listers
		func_callback(EXTCMD_UNLOCK_SOURCE, IPCDATA(ipc), 0);
	}

	// Get decimal separator
	data->decimal_sep = (locale->li_Locale) ? locale->li_Locale->loc_GroupSeparator[0] : ',';

#ifdef DOPUS_AXRT
	if (diskinfo_native(data, ipc, main_ipc))
	{
		FreeVec(data);
		return 1;
	}
#endif

	// Fill out new window
	data->new_win.parent = screen;
	data->new_win.dims = &diskinfo_win;
	data->new_win.title = 0;
	data->new_win.locale = locale;
	data->new_win.flags = WINDOW_SCREEN_PARENT | WINDOW_REQ_FILL | WINDOW_AUTO_KEYS | WINDOW_VISITOR;

	// Open window
	if (!(data->window = OpenConfigWindow(&data->new_win)) ||
		!(data->objlist = AddObjectList(data->window, diskinfo_objects)))
	{
		// Failed
		CloseConfigWindow(data->window);
		FreeVec(data);
		return 0;
	}

	// Initialise Area
	InitArea(&data->areainfo, data->areabuf, AREAVERTEX);
	data->window->RPort->AreaInfo = &data->areainfo;

	// OS 39?
	if (((struct Library *)GfxBase)->lib_Version >= 39)
	{
		short a, fail = 0;
		struct TagItem tags[2];

		// Set tags
		tags[0].ti_Tag = OBP_FailIfBad;
		tags[0].ti_Data = TRUE;
		tags[1].ti_Tag = TAG_END;

		// Try to allocate pens
		for (a = 0; a < 4; a++)
		{
			// Allocate it
			if ((a >= 2 && fail) || (data->pen_alloc[a] = ObtainBestPenA(data->window->WScreen->ViewPort.ColorMap,
																		 diskinfo_colours[a][0] << 24,
																		 diskinfo_colours[a][1] << 24,
																		 diskinfo_colours[a][2] << 24,
																		 tags)) == -1)
			{
				// Couldn't allocate; is this a shadow pen?
				if (a >= 2)
				{
					// Use main pen
					data->pens[a] = data->pens[a - 2];
				}

				// Otherwise, find best pen
				else
					data->pens[a] = FindColor(data->window->WScreen->ViewPort.ColorMap,
											  diskinfo_colours[a][0] << 24,
											  diskinfo_colours[a][1] << 24,
											  diskinfo_colours[a][2] << 24,
											  -1);

				// Clear allocation
				data->pen_alloc[a] = -1;

				// Set 'fail' flag
				fail = 1;
			}

			// Use it
			else
				data->pens[a] = data->pen_alloc[a];
		}
	}

	// Otherwise
	else
	{
		// Get default pens
		data->pens[USEDPEN] = PEN_C2;
		data->pens[FREEPEN] = PEN_C3;
		data->pens[USEDSHADOWPEN] = PEN_C2;
		data->pens[FREESHADOWPEN] = PEN_C3;
	}

	// Fill the key areas
	DisplayObject(data->window, GetObject(data->objlist, GAD_USED_KEY), 0, data->pens[USEDPEN], 0);
	DisplayObject(data->window, GetObject(data->objlist, GAD_FREE_KEY), 0, data->pens[FREEPEN], 0);

	// Show disk information
	diskinfo_info(data);

	// Loop for messages
	FOREVER
	{
		struct IntuiMessage *msg;
		IPCMessage *imsg;
		BOOL break_flag = 0;

		// IPC messages?
		while ((imsg = (IPCMessage *)GetMsg(ipc->command_port)))
		{
			// Quit?
			if (imsg->command == IPC_QUIT || imsg->command == IPC_HIDE || imsg->command == IPC_ABORT)
				break_flag = 1;
			IPC_Reply(imsg);
		}

		// Any messages?
		while ((msg = GetWindowMsg(data->window->UserPort)))
		{
			struct IntuiMessage msg_copy;

			// Copy message and reply
			msg_copy = *msg;
			ReplyWindowMsg(msg);

			// Look at message
			switch (msg_copy.Class)
			{
			case IDCMP_GADGETUP:

				// Ok?
				if (((struct Gadget *)msg_copy.IAddress)->GadgetID == GAD_OK)
				{
					// Get name
					strcpy(data->buffer, (char *)GetGadgetValue(data->objlist, GAD_NAME));

					// Has name changed?
					if (strcmp(data->buffer, data->volume))
					{
						// Try to relabel
						if (!(Relabel(data->path, data->buffer)))
							DisplayBeep(data->window->WScreen);
					}
				}

				// Not cancel?
				else if (((struct Gadget *)msg_copy.IAddress)->GadgetID != GAD_CANCEL)
					break;

			case IDCMP_CLOSEWINDOW:

				// Break out
				break_flag = 1;
				break;

			// Key press
			case IDCMP_RAWKEY:

				// Help?
				if (msg_copy.Code == 0x5f && !(msg_copy.Qualifier & VALID_QUALIFIERS))
				{
					// Valid main IPC?
					if (main_ipc)
					{
						// Set busy pointer
						SetWindowBusy(data->window);

						// Send help request
						IPC_Command(main_ipc, IPC_HELP, (1 << 31), "DiskInfo", 0, (struct MsgPort *)-1);

						// Clear busy pointer
						ClearWindowBusy(data->window);
					}
				}
				break;
			}
		}

		// Look at break flag
		if (break_flag)
			break;

		// Wait for messages
		Wait(1 << data->window->UserPort->mp_SigBit | 1 << ipc->command_port->mp_SigBit);
	}

	// Under 39?
	if (((struct Library *)GfxBase)->lib_Version >= 39)
	{
		short a;

		// Free pens
		for (a = 0; a < 4; a++)
			if (data->pen_alloc[a] > -1)
				ReleasePen(data->window->WScreen->ViewPort.ColorMap, data->pen_alloc[a]);
	}

	// Close window
	CloseConfigWindow(data->window);

	// Free data
	FreeVec(data);
	return 1;
}

static void diskinfo_text(diskinfo_data *data, short id, const char *text)
{
#ifdef DOPUS_AXRT
	if (data->native_values)
	{
		stccpy(data->native_values[id], text, sizeof(data->native_values[id]));
		return;
	}
#endif
	SetGadgetValue(data->objlist, id, (IPTR)text);
}

// Show disk information
BOOL diskinfo_info(diskinfo_data *data)
{
	BPTR lock;
	struct DosList *doslist, *device;
	ULONG disktype, size;
#ifdef USE_64BIT
	UQUAD capacity, used;
#else
	ULONG capacity, used;
#endif
	struct Rectangle rect;
	short id;
#ifdef DOPUS_AXRT
	char linux_type[32], linux_dev[96];
#endif

	// Lock disk
	if (!(lock = Lock(data->path, ACCESS_READ)))
		return 0;

	// Get disk info
	if (!Info(lock, &data->info) || !data->info.id_VolumeNode)
	{
		UnLock(lock);
		return FALSE;
	}

	// Get volume node pointer
	doslist = (struct DosList *)BADDR(data->info.id_VolumeNode);

	// Get disk type from DOS list if it's set, otherwise get it from Info

#warning on some os3 setup info.id_DiskType show OFS always, so we use doslists ones first.
	// on some OS3 setup, data->info.id_DiskType always wrong and show that partitions are OFS (while the same code fine
	// on OS4)
	// TODO: investigate why.
	if (!(disktype = doslist->dol_misc.dol_volume.dol_DiskType))
	{
		disktype = data->info.id_DiskType;
	}

	// Get device name
	device = DeviceFromLock(lock, data->path);

	// Build title and set it
	char title_path[256];
	stccpy(title_path, data->path, sizeof(title_path));
	lsprintf(data->buffer, GetString(locale, MSG_DISKINFO_TITLE), (IPTR)doslist->dol_Name, (IPTR)title_path);
	stccpy(data->title, data->buffer, sizeof(data->title));
	if (data->window)
		SetWindowTitles(data->window, data->title, (char *)-1);

	// Fill out name field
	BtoCStr(doslist->dol_Name, data->volume, sizeof(data->volume));
	diskinfo_text(data, GAD_NAME, data->volume);

	// Display type
	get_dostype_string(disktype, data->buffer);
#ifdef DOPUS_AXRT
	// Linux: the type of the file system and the device of the mount the
	// disk is on (the runtime calls every volume an old DOS file system)
	linux_dev[0] = 0;
	{
		char name[256], host[256];

		if (NameFromLock(lock, name, sizeof(name)) && linux_mount_host_path(name, host, sizeof(host)) &&
			linux_mount_of(host, linux_dev, sizeof(linux_dev), linux_type, sizeof(linux_type), 0, 0))
			strcpy(data->buffer, linux_type);
	}
#endif
	diskinfo_text(data, GAD_TYPE, data->buffer);

	// Clear buffer
	*data->buffer = 0;
#ifdef DOPUS_AXRT
	strcpy(data->buffer, linux_dev);
#endif

	// Got device?
	if (device && !*data->buffer)
	{
		struct FileSysStartupMsg *startup;

		// Got startup message?
		if ((startup = (struct FileSysStartupMsg *)BADDR(device->dol_misc.dol_handler.dol_Startup)))
		{
			// Get device name
			lsprintf(data->buffer + 128, "%b", (IPTR)startup->fssm_Device);
			lsprintf(data->buffer,
					 "%s, %s %ld",
					 (IPTR)data->buffer + 128,
					 (IPTR)GetString(locale, MSG_UNIT),
					 startup->fssm_Unit);
		}
	}

	// Didn't get anything?
	if (!*data->buffer)
	{
		// Get name of task
		if (device && ((struct Task *)device->dol_Task->mp_SigTask)->tc_Node.ln_Name)
			strcpy(data->buffer, ((struct Task *)device->dol_Task->mp_SigTask)->tc_Node.ln_Name);

		// Unknown handler
		else
			strcpy(data->buffer, GetString(locale, MSG_UNKNOWN));
	}

	// Display handler
	diskinfo_text(data, GAD_HANDLER, data->buffer);

	// Get state
	switch (data->info.id_DiskState)
	{
	// Validating
	case ID_VALIDATING:
		id = MSG_VALIDATING;
		break;

	// Write protected
	case ID_WRITE_PROTECTED:
		id = MSG_READ_ONLY;

		// Disable name field
		if (data->objlist)
			DisableObject(data->objlist, GAD_NAME, TRUE);
		break;

	// Read/write
	default:
		id = MSG_READ_WRITE;
		break;
	}

	// Display state
	diskinfo_text(data, GAD_STATE, GetString(locale, id));

	// Show used space
#ifdef USE_64BIT
	used = (UQUAD)data->info.id_NumBlocksUsed * (UQUAD)data->info.id_BytesPerBlock;
#else
	used = data->info.id_NumBlocksUsed * data->info.id_BytesPerBlock;
#endif
	diskinfo_show_space(data, used, GAD_USED, GAD_USED_MB);

	// Get capacity; for RAM we use available memory
	if (stricmp(data->path, "RAM:") == 0)
	{
		// Get total memory
		capacity = AvailMem(0);

		// Add on what we've already used
		capacity += used;
	}

	// Otherwise, use real data
	else
	{
		// Get total size
#ifdef USE_64BIT
		capacity = (UQUAD)data->info.id_NumBlocks * (UQUAD)data->info.id_BytesPerBlock;
#else
		capacity = data->info.id_NumBlocks * data->info.id_BytesPerBlock;
#endif
	}

	// Show free space
	diskinfo_show_space(data, capacity - used, GAD_FREE, GAD_FREE_MB);

	// Show capacity
	diskinfo_show_space(data, capacity, GAD_CAPACITY, GAD_CAPACITY_MB);
#ifdef DOPUS_AXRT
	data->native_used_percent = capacity ? (used >= capacity ? 100 : (int)(100.0 * used / capacity)) : 0;
#endif

	// Get graph rectangle
	if (data->objlist)
	{
		GetObjectRect(data->objlist, GAD_GRAPH, &rect);
		size = RASSIZE((RECTWIDTH(&rect) + 16), (RECTHEIGHT(&rect) + 1));
		if ((data->rasbuf = AllocVec(size, MEMF_CHIP)))
		{
			InitTmpRas(&data->tmpras, data->rasbuf, size);
			data->window->RPort->TmpRas = &data->tmpras;
			diskinfo_show_graph(data, &rect, used, capacity);
			data->window->RPort->TmpRas = 0;
			FreeVec(data->rasbuf);
		}
	}

	// Any errors?
	if (data->info.id_NumSoftErrors > 0)
	{
		// Show error string
		lsprintf(data->buffer,
				 GetString(locale, (data->info.id_NumSoftErrors > 1) ? MSG_ERRORS : MSG_ERROR),
				 data->info.id_NumSoftErrors);
		diskinfo_text(data, GAD_ERRORS, data->buffer);
	}

	// Release lock
	UnLock(lock);
	return 1;
}

// Get DOS type as a string
void get_dostype_string(ULONG disktype, char *buffer)
{
	short a;
	char c;

	D(bug("disktype : %lx (%lx %lx %lx %lx)\n",
		  (unsigned long)disktype,
		  (unsigned long)((disktype >> 24) & 0xff),
		  (unsigned long)((disktype >> 16) & 0xff),
		  (unsigned long)((disktype >> 8) & 0xff),
		  (unsigned long)(disktype & 0xff)));
	// Go through lookup table
	for (a = 0; disktype_lookup[a]; a += 2)
	{
		// Match ID
		if (disktype == disktype_lookup[a])
		{
			// Get string
			strcpy(buffer, GetString(locale, disktype_lookup[a + 1]));
			return;
		}
	}

	// Get filesystem string
	buffer[0] = (char)((disktype >> 24) & 0xff);
	buffer[1] = (char)((disktype >> 16) & 0xff);
	buffer[2] = (char)((disktype >> 8) & 0xff);

	// Last character might be either a number or a letter
	c = (char)(disktype & 0xff);
	if (c < 10)
		c += '0';
	buffer[3] = c;
	buffer[4] = 0;
}

// Show space
#ifdef USE_64BIT
void diskinfo_show_space(diskinfo_data *data, UQUAD bytes, short id_bytes, short id_mb)
#else
void diskinfo_show_space(diskinfo_data *data, unsigned long bytes, short id_bytes, short id_mb)
#endif
{
	// Get bytes string
#ifdef USE_64BIT
	ItoaU64(&bytes, data->buffer, sizeof(data->buffer), data->decimal_sep);
#else
	ItoaU(bytes, data->buffer, data->decimal_sep);
#endif
	strcat(data->buffer, GetString(locale, MSG_BYTES));
	diskinfo_text(data, id_bytes, data->buffer);

	// More than a kilobyte?
	if (bytes > 1023 || bytes == 0)
	{
		// Get mb string
#ifdef USE_64BIT
		if (bytes <= 1023)
			bytes = 0;
		BytesToString64(&bytes, data->buffer, sizeof(data->buffer), 1, data->decimal_sep);
#else
		BytesToString((bytes > 1023) ? bytes : 0, data->buffer, 1, data->decimal_sep);
#endif
	}

	// Use default 1K string
	else
		strcpy(data->buffer, "1K");
	diskinfo_text(data, id_mb, data->buffer);
}

// Show graph
#ifdef USE_64BIT
void diskinfo_show_graph(diskinfo_data *data, struct Rectangle *rect, UQUAD size, UQUAD total)
#else
void diskinfo_show_graph(diskinfo_data *data, struct Rectangle *rect, ULONG size, ULONG total)
#endif
{
	long p, xp, yp, height, a, b, cx, cy, pc, y, chunkx = 0, chunky = 0;
	FLOAT rads, rsin, rcos, rx, ry, pcent;
	struct RastPort *rp;
	short step, stop;

	// Reduce values if more than 2gb to fix rounding problems
#ifdef USE_64BIT
	// while (total&(UQUAD)/*-2147483648*/0xffffffff80000000)
	while ((total >> 32) & 0xffffffff || total & (1 << 31))
#else
	if (total & (1 << 31))
#endif
	{
		total >>= 1;
		size >>= 1;
	}

	// Set pen
	rp = data->window->RPort;
	SetAPen(rp, DRAWINFO(data->window)->dri_Pens[TEXTPEN]);

	// Get height of pie, minimum 10
	height = rp->TxHeight;
	if (height < 10)
		height = 10;

	// Get center and radii
	a = (RECTWIDTH(rect)) >> 1;
	cx = rect->MinX + a;
	rx = SPFlt(a);
	b = ((RECTHEIGHT(rect) - height)) >> 1;
	cy = rect->MinY + b;
	ry = SPFlt(b);

	// Get size of chunk as a percentage of the total, and convert to degrees
	pcent = (total < 1) ? (FLOAT)0 : SPMul(SPDiv(SPFlt((LONG)total), SPFlt((LONG)size)), (FLOAT)360);
	pcent = SPSub(pcent, (FLOAT)180);

	// Get as long and round to nearest 2
	pc = SPFix(pcent);
	if (pc & 1)
		++pc;
	if (pc > 178)
		pc = -180;
	else if (pc < -177)
		pc = -179;

	// Set pen for areafill
	SetOPen(rp, rp->FgPen);
	SetAPen(rp, data->pens[(pc == -180) ? FREEPEN : USEDPEN]);

	// Draw start
	AreaMove(rp, (pc <= -179) ? rect->MinX : cx, cy);

	// Draw ellipse
	for (p = 180; p >= -180; p -= 2)
	{
		// Convert degrees to radians
		rads = SPDiv((FLOAT)180, SPMul((FLOAT)PI, SPFlt(p)));

		// Get sine and cosine
		rsin = SPSincos(&rcos, rads);

		// Get coordinates
		xp = SPFix(SPMul(rx, rcos));
		yp = SPFix(SPMul(ry, rsin));

		// Draw line
		AreaDraw(rp, cx + xp, cy + yp);

		// Is this the chunk position?
		if (p == pc)
		{
			// End this area
			AreaEnd(rp);

			// Save position
			chunkx = cx + xp;
			chunky = cy + yp;

			// All full?
			if (pc <= -179)
				break;

			// Begin for new area
			AreaMove(rp, cx, cy);
			AreaDraw(rp, chunkx, chunky);

			// Set new colour
			SetAPen(rp, data->pens[FREEPEN]);
		}
	}

	// End area
	AreaEnd(rp);

	// Start for bottom rim
	SetAPen(rp, data->pens[(pc == -180) ? FREESHADOWPEN : USEDSHADOWPEN]);
	AreaMove(rp, rect->MinX, cy);

	// Draw bottom rim of ellipse
	p = 180;
	step = -2;
	y = cy + height;
	stop = 180;
	while (1)
	{
		// Convert degrees to radians
		rads = SPDiv((FLOAT)180, SPMul((FLOAT)PI, SPFlt(p)));

		// Get sine and cosine
		rsin = SPSincos(&rcos, rads);

		// Get coordinates
		xp = SPFix(SPMul(rx, rcos));
		yp = SPFix(SPMul(ry, rsin));

		// Draw line
		AreaDraw(rp, cx + xp, yp + y);

		// Finished?
		if (step > 0 && p == stop)
		{
			// End this area
			AreaEnd(rp);

			// Done the second bit?
			if (stop < 180 || pc <= 0)
				break;

			// Set new stop position
			stop = pc;
			step = -2;

			// New chunk position is at the end
			p = pc;
			pc = 0;

			// Reset y-position
			y = cy + height;

			// Start for new chunk
			SetAPen(rp, data->pens[FREESHADOWPEN]);
			AreaMove(rp, chunkx, chunky);
			continue;
		}

		// Is this the chunk position?
		if (step < 0 && (p == pc || p <= 0))
		{
			// Move upwards and start going back
			y -= height;
			step = 2;
		}

		// Increment position
		else
			p += step;
	}
}
