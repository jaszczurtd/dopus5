/*
  XADOpus.module 1.22 - DOpus Magellan plugin to browse through XAD archives
  Copyright (C) 1999,2000 Mladen Milinkovic <mladen.milinkovic@ri.tel.hr>

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#include "XADopus.h"
#ifdef DOPUS_AXRT
	#include "XADopus_linux.h"
	#include <dopus/linux_names.h>
	#include <sys/stat.h>
	#define HANDLER_KEYS "quotes preview"
#else
	#define HANDLER_KEYS "quotes"
#endif

char *viewcmds = "Read Play Show HexRead AnsiRead IconInfo";

LIBFUNC ULONG ASM SAVEDS L_ProgressHook(REG(a0, struct Hook *), REG(a2, int skip), REG(a1, struct xadProgressInfo *));

// xadmaster calls the progress hook through CallHookPkt(), which needs
// the HookEntry gate for AROS and MorphOS native callbacks
static void xad_init_progress_hook(struct Hook *hook, struct xoData *data)
{
#if defined(__AROS__) || defined(__MORPHOS__)
	hook->h_Entry = (HOOKFUNC)HookEntry;
	hook->h_SubEntry = (HOOKFUNC)L_ProgressHook;
#else
	hook->h_Entry = (ULONG(*)())L_ProgressHook;
#endif
	hook->h_Data = data;
}

static xadERROR xad_open_file_archive(struct xadArchiveInfo *info, char *path)
{
#ifdef DOPUS_AXRT
	xadERROR error = xad_linux_open(info, path);
	if (error != XADERR_FILETYPE)
		return error;
#endif
	return xadGetInfo(info, XAD_INFILENAME, (IPTR)path, TAG_DONE);
}

static IPTR xad_parse_handle(const char *text)
{
	UQUAD value = 0;

	if (!text)
		return 0;

	while (*text >= '0' && *text <= '9')
	{
		value = (value * 10) + (*text - '0');
		++text;
	}

	return (IPTR)value;
}

static void xad_format_handle(char *buf, IPTR handle)
{
	char tmp[24];
	int pos = sizeof(tmp) - 1;
	UQUAD value = (UQUAD)handle;

	tmp[pos] = 0;
	do
	{
		tmp[--pos] = '0' + (value % 10);
		value /= 10;
	} while (value && pos > 0);

	strcpy(buf, tmp + pos);
}

/// Error Requester
void ErrorReq(struct xoData *data, char *Mess)
{
	AsyncRequestTags(data->ipc,
					 REQTYPE_SIMPLE,
					 NULL,
					 NULL,
					 NULL,
					 AR_Screen,
					 (IPTR)data->screen,
					 AR_Message,
					 (IPTR)Mess,
					 AR_Title,
					 (IPTR)DOpusGetString(locale, MSG_ERROR),
					 AR_Button,
					 (IPTR)DOpusGetString(locale, MSG_OK),
					 (data->listw) ? AR_Window : TAG_END,
					 (IPTR)data->listw,
					 TAG_END);
}
///

BOOL PasswordReq(struct xoData *data)
{
	int retval;

	D(bug("password requester for %s\n", data->arcname));
	data->password[0] = 0;	// clear the password string
#warning Put 'Enter password' into the catalog!
	retval = AsyncRequestTags(data->ipc,
							  REQTYPE_SIMPLE,
							  NULL,
							  NULL,
							  NULL,
							  AR_Screen,
							  (IPTR)data->screen,
							  (data->listw) ? AR_Window : TAG_END,
							  (IPTR)data->listw,
							  AR_Message,
							  (IPTR) "Enter password",
							  AR_Buffer,
							  (IPTR)data->password,
							  AR_BufLen,
							  sizeof(data->password),
							  AR_Button,
							  (IPTR)DOpusGetString(locale, MSG_OK),
							  AR_Button,
							  (IPTR)DOpusGetString(locale, MSG_ABORT),
							  AR_Flags,
							  SRF_SECURE,
							  TAG_END);

	if (!retval)
		data->password[0] = 0;

	D(bug("retval %d password '%s'\n", retval, data->password));

	return (retval != 0);
}

/// BuildTree
void ChangeDir(struct xoData *data, struct Tree *cur)
{
	struct Tree *tmp;
	struct List list;
	UWORD dc = 0, fc = 0;
	DOpusCallbackInfo *infoptr = &data->hook;

	DC_CALL2(infoptr, dc_LockFileList, DC_REGA0, (APTR)data->listh, DC_REGD0, TRUE);
	// data->hook.dc_LockFileList(data->listh,TRUE);

	if (data->cur)
	{
		tmp = data->cur->Child;
		while (tmp)
		{
			DC_CALL2(infoptr, dc_RemoveFileEntry, DC_REGA0, (APTR)data->listh, DC_REGA1, tmp->entry);
			// data->hook.dc_RemoveFileEntry(data->listh,tmp->entry);
			tmp = tmp->Next;
		}
	}

	data->cur = cur;
	cur = cur->Child;

	NewList(&list);

	while (cur)
	{
		cur->entry = (APTR)DC_CALL3(
			infoptr, dc_CreateFileEntry, DC_REGA0, (APTR)data->listh, DC_REGA1, &cur->fib, DC_REGD0, (BPTR)NULL);
		// cur->entry=data->hook.dc_CreateFileEntry(data->listh, &cur->fib, NULL);
		AddTail(&list, cur->entry);

		if (cur->fib.fib_DirEntryType < 0)
			fc++;
		else
			dc++;

		cur = cur->Next;
	}

	DC_CALL4(infoptr, dc_SortFileList, DC_REGA0, (APTR)data->listh, DC_REGA1, &list, DC_REGD0, fc, DC_REGD1, dc);
	DC_CALL1(infoptr, dc_UnlockFileList, DC_REGA0, (APTR)data->listh);
	DC_CALL2(infoptr, dc_RefreshLister, DC_REGA0, (APTR)data->listh, DC_REGD0, HOOKREFRESH_DATE | HOOKREFRESH_FULL);
	/*data->hook.dc_SortFileList(data->listh, &list, fc, dc);
	data->hook.dc_UnlockFileList(data->listh);
	data->hook.dc_RefreshLister(data->listh, HOOKREFRESH_DATE|HOOKREFRESH_FULL);*/
}

struct Tree *FindDrw(struct xoData *data, UBYTE *path)
{
	struct Tree *cur = data->root;
	size_t x;
	UBYTE buf[sizeof(cur->fib.fib_FileName)];

	while (1)
	{
		for (x = 0; *path && *path != '/' && x < sizeof(buf) - 1; x++)
			buf[x] = *path++;
		if (!*path)
			return (cur);
		if (*path++ != '/')
			return NULL;
		buf[x] = 0;

		if (!cur->Child)
		{
			cur->Child = AllocMemH(data->rhand, sizeof(struct Tree));
			if (!cur->Child)
				return NULL;
			cur = cur->Child;
			strcpy(cur->fib.fib_FileName, (STRPTR)buf);
			cur->fib.fib_DirEntryType = 1;
			*cur->fib.fib_Comment = cur->fib.fib_Size = cur->fib.fib_Protection = 0;
			DateStamp(&cur->fib.fib_Date);
		}
		else
		{
			cur = cur->Child;
			while (strcmp(cur->fib.fib_FileName, (STRPTR)buf))
			{
				if (cur->Next)
					cur = cur->Next;
				else
				{
					cur->Next = AllocMemH(data->rhand, sizeof(struct Tree));
					if (!cur->Next)
						return NULL;
					cur = cur->Next;
					strcpy(cur->fib.fib_FileName, (STRPTR)buf);
					cur->fib.fib_DirEntryType = 1;
					*cur->fib.fib_Comment = cur->fib.fib_Size = cur->fib.fib_Protection = 0;
					DateStamp(&cur->fib.fib_Date);
				}
			}
		}
	}
}

static BOOL XADFileInfoIsDirectory(struct xadFileInfo *xfi)
{
	ULONG namelen;

	if (!xfi || !xfi->xfi_FileName)
		return FALSE;

	if (xfi->xfi_Flags & XADFIF_DIRECTORY)
		return TRUE;

	namelen = strlen(xfi->xfi_FileName);
	return (BOOL)(namelen > 0 && xfi->xfi_FileName[namelen - 1] == '/');
}

static char *XADFileInfoName(const struct xadFileInfo *xfi)
{
	char *name = xfi->xfi_FileName;

	/* TAR paths commonly start with ./; AmigaDOS rejects that component. */
	while (name && name[0] == '.' && name[1] == '/')
		name += 2;
	return name;
}

/* Archive names are AmigaDOS paths: a volume or assign before ':' is absolute,
   and a leading or doubled '/' moves to the parent directory. Such names, and
   names with a ".." component, would be written outside the destination. */
static BOOL XADFileInfoLeavesDestination(const char *name)
{
	const char *part = name;

	if (strlen(name) >= 512 || strchr(name, ':') || name[0] == '/' || strstr(name, "//"))
		return TRUE;

	while (part)
	{
		const char *end = strchr(part, '/');
		size_t len = end ? (size_t)(end - part) : strlen(part);

		if (len >= sizeof(((struct FileInfoBlock *)0)->fib_FileName) || (len == 2 && part[0] == '.' && part[1] == '.'))
			return TRUE;
		part = end ? end + 1 : NULL;
	}
	return FALSE;
}

static BOOL XADFileInfoSkipListerEntry(struct xadFileInfo *xfi)
{
	const char *name = xfi ? XADFileInfoName(xfi) : NULL;

	return (BOOL)(!xfi || (xfi->xfi_Flags & (XADFIF_INFOTEXT | XADFIF_NOFILENAME)) ||
				  !name || !*name || !strcmp(name, ".") || XADFileInfoLeavesDestination(name));
}

// The comment of an entry, cut to what a file can have: archives hold longer
// ones. SetComment() refuses those, a FileInfoBlock has no room for them
static void XADCopyComment(char *dest, const struct xadFileInfo *xfi)
{
	*dest = 0;
	if (xfi->xfi_Comment)
		strncat(dest, xfi->xfi_Comment, sizeof(((struct FileInfoBlock *)0)->fib_Comment) - 1);
}

static void UpdateTreeFromXADFileInfo(struct Tree *tree,
									  struct xadFileInfo *xfi,
									  char *name,
									  BOOL directory)
{
	if (name)
		strcpy(tree->fib.fib_FileName, name);
	XADCopyComment(tree->fib.fib_Comment, xfi);
	xadConvertDates(
		XAD_DATEXADDATE, (IPTR)&xfi->xfi_Date, XAD_GETDATEDATESTAMP, (IPTR)&tree->fib.fib_Date, TAG_DONE);
	tree->fib.fib_Protection = xfi->xfi_Protection;
	tree->fib.fib_DirEntryType = (directory) ? 1 : -1;
	tree->fib.fib_Size = xfi->xfi_Size;
	tree->fib.fib_OwnerUID = xfi->xfi_OwnerUID;
	tree->fib.fib_OwnerGID = xfi->xfi_OwnerGID;
	tree->fib.fib_NumBlocks = tree->fib.fib_DiskKey = 0;
#ifndef __amigaos4__
	tree->fib.fib_EntryType = 0;
#endif
	tree->xfi = xfi;
}

// xadFileUnArc() writes only the data. Set the protection last: Linux keeps
// the comment in an extended attribute, which a read-only file does not take.
static void XADSetFileAttributes(char *name, struct xadFileInfo *xfi)
{
	struct DateStamp ds;
	char comment[sizeof(((struct FileInfoBlock *)0)->fib_Comment)];
#ifdef DOPUS_AXRT
	ULONG prot = xad_linux_protection(xfi, XADFileInfoIsDirectory(xfi));
#else
	ULONG prot = xfi->xfi_Protection & ~FIBF_ARCHIVE;
#endif

	XADCopyComment(comment, xfi);
	if (*comment)
		SetComment(name, comment);
	if (!(xfi->xfi_Flags & XADFIF_NODATE) &&
		!xadConvertDates(XAD_DATEXADDATE, (IPTR)&xfi->xfi_Date, XAD_GETDATEDATESTAMP, (IPTR)&ds, TAG_DONE))
		SetFileDate(name, &ds);
	SetProtection(name, prot);
}

struct XADDrawer
{
	struct XADDrawer *next;
	struct xadFileInfo *xfi;
	char name[1];
};

static BOOL XADIsDrawer(char *name)
{
	D_S(struct FileInfoBlock, fib);
	BPTR lock = Lock(name, ACCESS_READ);
	BOOL drawer = lock && Examine(lock, fib) && fib->fib_DirEntryType > 0;
	if (lock)
		UnLock(lock);
	return drawer;
}

static BOOL XADCreateDrawer(struct xoData *data, char *name, struct xadFileInfo *xfi)
{
	struct XADDrawer *drawer;
	BPTR dir;
	size_t len = strlen(name);

	if (len && name[len - 1] == '/')
		name[--len] = 0;
	if (!(dir = CreateDir(name)))
	{
		if (XADIsDrawer(name))
			return TRUE;
		ErrorReq(data, xadGetErrorText(XADERR_MAKEDIR));
		return FALSE;
	}
	UnLock(dir);
	if (!(drawer = AllocVec(sizeof(*drawer) + len, 0)))
	{
		ErrorReq(data, xadGetErrorText(XADERR_NOMEMORY));
		return FALSE;
	}
	drawer->xfi = xfi;
	strcpy(drawer->name, name);
	drawer->next = data->drawers;
	data->drawers = drawer;
	return TRUE;
}

// Only drawers created by this operation get attributes. Reverse creation
// order keeps a child's date change from disturbing its parent's date.
static void XADFinishDrawers(struct xoData *data)
{
	struct XADDrawer *drawer;
	while ((drawer = data->drawers))
	{
		data->drawers = drawer->next;
		if (XADIsDrawer(drawer->name))
			XADSetFileAttributes(drawer->name, drawer->xfi);
		FreeVec(drawer);
	}
}

void BuildTree(struct xoData *data)
{
	struct xadFileInfo *xfi;
	struct Tree *tree, *tmp, *dup_tree;
	char *name;
	BOOL dup, directory;

	xfi = data->ArcInf->xai_FileInfo;

	while (xfi)
	{
		if (XADFileInfoSkipListerEntry(xfi))
		{
			xfi = xfi->xfi_Next;
			continue;
		}

		directory = XADFileInfoIsDirectory(xfi);
		tree = FindDrw(data, (UBYTE *)XADFileInfoName(xfi));
		if (!tree)
			return;
		name = FilePart(XADFileInfoName(xfi));

		/* FindDrw() already materialised a trailing-slash directory path.
		   Do not add FilePart("dir/") as an empty child entry. */
		if (directory && !*name)
		{
			UpdateTreeFromXADFileInfo(tree, xfi, NULL, TRUE);
			xfi = xfi->xfi_Next;
			continue;
		}

		dup = FALSE;
		dup_tree = NULL;

		if (tree->Child)
		{
			tmp = tree->Child;
			while (tmp)
			{
				if (!strcmp(name, tmp->fib.fib_FileName))
				{
					dup = TRUE;
					dup_tree = tmp;
					break;
				}
				tmp = tmp->Next;
			}
		}

		if (!dup)
		{
			if (tree->Child == NULL)
			{
				tree->Child = AllocMemH(data->rhand, sizeof(struct Tree));
				tree = tree->Child;
			}
			else
			{
				tree = tree->Child;
				while (tree->Next != NULL)
					tree = tree->Next;
				tree->Next = AllocMemH(data->rhand, sizeof(struct Tree));
				tree = tree->Next;
			}

			if (!tree)
				return;
			UpdateTreeFromXADFileInfo(tree, xfi, name, directory);
		}
		else if (directory && dup_tree && dup_tree->fib.fib_DirEntryType > 0)
		{
			UpdateTreeFromXADFileInfo(dup_tree, xfi, NULL, TRUE);
		}

		xfi = xfi->xfi_Next;
	}
}
///

/// MsgPort
BOOL AllocPort(struct xoData *data)
{
	// UWORD c=0;
	DOpusCallbackInfo *infoptr = &data->hook;

	if ((data->mp = CreateMsgPort()))
	{
		data->mp->mp_Node.ln_Pri = 2;
		data->mp->mp_Node.ln_Name = data->mp_name;

#if 0
		Forbid();
		do {
			sprintf(data->mp_name,"XADopus_%d",c);
			c++;
		} while(FindPort(data->mp_name));

		AddPort(data->mp);
		Permit();
#else
		snprintf(data->mp_name, sizeof(data->mp_name), "XADopus_%p", data->mp);  // unique while the port exists
		AddPort(data->mp);
#endif

		sprintf(data->buf, "dopus addtrap * %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap All %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap None %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap Select %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap Toggle %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap CacheList %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		sprintf(data->buf, "dopus remtrap DeviceList %s", data->mp_name);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);

		return (TRUE);
	}

	return (FALSE);
}

// The messages of the lister. On Linux its Preview also asks for entries of
// the archive, which WaitMessage() unpacks while no other message is there
static struct RexxMsg *NextMessage(struct xoData *data)
{
#ifdef DOPUS_AXRT
	return (struct RexxMsg *)xad_next_message(data);
#else
	return (struct RexxMsg *)GetMsg(data->mp);
#endif
}

static void WaitMessage(struct xoData *data)
{
#ifdef DOPUS_AXRT
	xad_wait_message(data);
#else
	Wait(1L << data->mp->mp_SigBit);
#endif
}

void FreePort(struct xoData *data)
{
	struct RexxMsg *msg;

	RemPort(data->mp);

	while ((msg = NextMessage(data)))
		ReplyMsg((struct Message *)msg);
#ifdef DOPUS_AXRT
	xad_end_previews(data);
#endif

	DeleteMsgPort(data->mp);
}
///

/// Temp Files
void RemoveTemp(struct xoData *data)
{
	struct TempFile *tf;

	while ((tf = (struct TempFile *)RemHead((struct List *)&data->Temp)))
	{
		DeleteFile(tf->FileName);
		FreeVec(tf);
	}
}
///

/// Events
void LaunchCommand(struct xoData *data, char *cmd, char *name, char *qual)
{
	DOpusCallbackInfo *infoptr = &data->hook;

	/* Dispatch the command asynchronously.
	 *
	 * We used to send "command wait ..." here, which blocked this task until
	 * the launched command completed. For view commands (Read/Play/Show/...)
	 * and DoubleClick that frequently means blocking until the user closes a
	 * viewer, leaving the lister stuck in the "busy" state (see issue #27).
	 *
	 * A later attempt wrapped an async "command ..." call in a Wait()/Delay()
	 * loop on data->mp, but that port only receives trap messages from DOpus -
	 * the command itself never signals completion there - so Wait() blocked
	 * forever (never reaching the decrement path) and any trap events that did
	 * arrive were silently consumed instead of being handled by the main event
	 * loop, leaving the lister permanently busy.
	 *
	 * The temp trap removal and the brief busy toggle are still useful to
	 * avoid re-entering the same handler while DOpus dispatches the command,
	 * so keep those, but drop the broken wait entirely and let DOpus run the
	 * command in the background. */
	sprintf(data->buf, "lister set %s busy on wait", data->lists);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);

	sprintf(data->buf, "dopus remtrap %s %s", cmd, data->mp_name);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);

	sprintf(data->buf, "command %s %s %s", cmd, qual, name);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);

	sprintf(data->buf, "dopus addtrap %s %s", cmd, data->mp_name);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);

	sprintf(data->buf, "lister set %s busy off wait", data->lists);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
}

void _scandir(struct xoData *data, char *listh, char *path)
{
	DOpusCallbackInfo *infoptr = &data->hook;

	sprintf(data->buf, "command source %s ScanDir %s", listh, path);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
	// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
}

void _cd(struct xoData *data, struct Tree *cur)
{
	DOpusCallbackInfo *infoptr = &data->hook;

	sprintf(data->buf, "lister set %s path %s", data->lists, data->listpath);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
	// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);

	ChangeDir(data, cur);
}

void _doubleclick(struct xoData *data, char *name, char *qual)
{
	struct Tree *tmp = data->cur->Child;
	struct TempFile *tf;
	xadERROR err;
	BOOL retry;

	while (tmp && strcmp(tmp->fib.fib_FileName, name))
		tmp = tmp->Next;

	// File not found in current directory
	if (!tmp)
		return;

	if (tmp->fib.fib_DirEntryType > 0)
	{
		AddPart(data->listpath, tmp->fib.fib_FileName, 512);
		_cd(data, tmp);
	}
	else if ((tf = AllocVec(sizeof(struct TempFile), MEMF_ANY)))
	{
		AddTail((struct List *)&data->Temp, (struct Node *)tf);
		sprintf(tf->FileName, "T:%s", name);
		do
		{
			retry = FALSE;
#if !defined(__AROS__) && !defined(__MORPHOS__)
			if (data->ArcMode == XADCF_DISKARCHIVER)
			{
				err = xadDiskFileUnArc(data->ArcInf,
									   XAD_ENTRYNUMBER,
									   tmp->xfi->xfi_EntryNumber,
									   XAD_OUTFILENAME,
									   (IPTR)tf->FileName,
									   XAD_OVERWRITE,
									   TRUE,
									   (*data->password) ? XAD_PASSWORD : TAG_IGNORE,
									   (IPTR)data->password,
									   TAG_DONE);
			}
			else
#endif
			{
				err = xadFileUnArc(data->ArcInf,
								   XAD_ENTRYNUMBER,
								   tmp->xfi->xfi_EntryNumber,
								   XAD_OUTFILENAME,
								   (IPTR)tf->FileName,
								   XAD_OVERWRITE,
								   TRUE,
								   (*data->password) ? XAD_PASSWORD : TAG_IGNORE,
								   (IPTR)data->password,
								   TAG_DONE);
			}
			if (err == XADERR_PASSWORD)
				retry = PasswordReq(data);
		} while (retry);
		if (!err)
			LaunchCommand(data, "DoubleClick", tf->FileName, qual);
		else
			ErrorReq(data, xadGetErrorText(err));
	}
}

void _parent(struct xoData *data)
{
	struct Tree *tmp;
	char *path = data->listpath;

	while (*path++ != ':')
		;

	if (*path)
	{
		tmp = FindDrw(data, (UBYTE *)path);
		if (!tmp)
			return;
		*((char *)PathPart(path)) = 0;
		_cd(data, tmp);
	}

	// At the archive root of a lister we took over: leave the archive
	// and read the real directory that contains it.  The read resets
	// the buffer, clears our handler and delivers the "inactive" trap
	// that ends our event loop
	else if (data->same_lister)
	{
		DOpusCallbackInfo *infoptr = &data->hook;

		sprintf(data->buf, "lister read %s \"%s\"", data->lists, data->origpath);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
	}
}

void _root(struct xoData *data)
{
	DOpusCallbackInfo *infoptr = &data->hook;

	strcpy(data->listpath, data->rootpath);
	sprintf(data->buf, "lister set %s path %s", data->lists, data->listpath);
	DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
	// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);

	ChangeDir(data, data->root);
}

void _viewcommand(struct xoData *data, char *com, char *name)
{
	struct Tree *tmp = data->cur->Child;
	struct TempFile *tf;
	DOpusCallbackInfo *infoptr = &data->hook;
	xadERROR err;
	BOOL retry;

	while (tmp)
	{
		while (tmp && (sprintf(data->buf, "\"%s\"", tmp->fib.fib_FileName)) && (!strstr(name, data->buf)))
			tmp = tmp->Next;
		if (!tmp)
			break;
		{
			if ((tf = AllocVec(sizeof(struct TempFile), MEMF_ANY)))
			{
				AddTail((struct List *)&data->Temp, (struct Node *)tf);
				sprintf(tf->FileName, "T:%s", tmp->fib.fib_FileName);
				do
				{
					retry = FALSE;
#if !defined(__AROS__) && !defined(__MORPHOS__)
					if (data->ArcMode == XADCF_DISKARCHIVER)
					{
						err = xadDiskFileUnArc(data->ArcInf,
											   XAD_ENTRYNUMBER,
											   tmp->xfi->xfi_EntryNumber,
											   XAD_OUTFILENAME,
											   (IPTR)tf->FileName,
											   XAD_OVERWRITE,
											   TRUE,
											   (*data->password) ? XAD_PASSWORD : TAG_IGNORE,
											   (IPTR)data->password,
											   TAG_DONE);
					}
					else
#endif
					{
						err = xadFileUnArc(data->ArcInf,
										   XAD_ENTRYNUMBER,
										   tmp->xfi->xfi_EntryNumber,
										   XAD_OUTFILENAME,
										   (IPTR)tf->FileName,
										   XAD_OVERWRITE,
										   TRUE,
										   (*data->password) ? XAD_PASSWORD : TAG_IGNORE,
										   (IPTR)data->password,
										   TAG_DONE);
					}
					if (err == XADERR_PASSWORD)
						retry = PasswordReq(data);
				} while (retry);
				sprintf(data->buf, "lister select %s \"%s\" off", data->lists, tmp->fib.fib_FileName);
				DC_CALL4(infoptr,
						 dc_SendCommand,
						 DC_REGA0,
						 IPCDATA(data->ipc),
						 DC_REGA1,
						 data->buf,
						 DC_REGA2,
						 NULL,
						 DC_REGD0,
						 0);
				DC_CALL2(infoptr, dc_RefreshLister, DC_REGA0, (APTR)data->listh, DC_REGD0, 0);
				/*data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
				data->hook.dc_RefreshLister(data->listh, NULL);*/
				if (!err)
					LaunchCommand(data, com, tf->FileName, "");
				else
					ErrorReq(data, xadGetErrorText(err));
			}
			tmp = tmp->Next;
		}
	}
}

ULONG countchar(char *buf)
{
	ULONG c = 0;

	while (*buf)
		if (*buf++ == '"')
			c++;
	return (c);
}

static xadERROR XADWriteFile(struct xoData *data, struct Hook *hook, char *name, struct xadFileInfo *xfi)
{
	struct TagItem tags[] = {{XAD_ENTRYNUMBER, xfi->xfi_EntryNumber},
							 {XAD_OUTFILENAME, (IPTR)name},
							 {XAD_MAKEDIRECTORY, TRUE},
							 {XAD_PROGRESSHOOK, (IPTR)hook},
							 {XAD_OVERWRITE, FALSE},
							 {TAG_IGNORE, (IPTR)data->password},
							 {TAG_DONE, 0}};
	xadERROR err;

	do
	{
		tags[5].ti_Tag = *data->password ? XAD_PASSWORD : TAG_IGNORE;
#if !defined(__AROS__) && !defined(__MORPHOS__)
		if (data->ArcMode == XADCF_DISKARCHIVER)
			err = xadDiskFileUnArcA(data->ArcInf, tags);
		else
#endif
			err = xadFileUnArcA(data->ArcInf, tags);
		if (CheckProgressAbort(data->ptr))
			return XADERR_BREAK;
		if (err != XADERR_PASSWORD)
			return err;
	} while (PasswordReq(data));
	return XADERR_BREAK;
}

struct XADReplacement
{
	char output[XAD_BUFFER_SIZE], backup[XAD_BUFFER_SIZE];
	size_t drawer_length;
#ifdef DOPUS_AXRT
	struct stat before;
	BOOL root;
#endif
};

// The private drawer reserves both names on the destination volume. Never
// reuse a drawer left by another run, even if it looks empty.
static BOOL XADReserveDrawer(struct XADReplacement *files, char *name)
{
	unsigned int i;
	BPTR dir;
	size_t prefix = (const char *)FilePart(name) - name;

	memcpy(files->output, name, prefix);
	for (i = 0; i < 16; ++i)
	{
		sprintf(files->output + prefix, ".xad%lx-%u", (unsigned long)(IPTR)FindTask(NULL), i);
		if ((dir = CreateDir(files->output)))
		{
			UnLock(dir);
			files->drawer_length = strlen(files->output);
			strcpy(files->output + files->drawer_length, "/new");
			return TRUE;
		}
		if (IoErr() != ERROR_OBJECT_EXISTS)
			break;
	}
	return FALSE;
}

static BOOL XADUnchanged(char *name, struct FileInfoBlock *before)
{
	D_S(struct FileInfoBlock, now);
	BPTR lock = Lock(name, ACCESS_READ);
	BOOL same = lock && Examine(lock, now) && now->fib_DirEntryType < 0 && now->fib_DiskKey == before->fib_DiskKey &&
				now->fib_Size == before->fib_Size && now->fib_Protection == before->fib_Protection &&
				!CompareDates(&now->fib_Date, &before->fib_Date) && !strcmp(now->fib_Comment, before->fib_Comment);
	if (lock)
		UnLock(lock);
	return same;
}

// AmigaDOS Rename cannot replace a file. Keep the original until the new
// file has its final name, and retain the backup if rollback itself fails.
static BOOL XADInstallFile(struct xoData *data, struct XADReplacement *files, char *name, ULONG prot)
{
	ULONG writable = prot & ~(FIBF_DELETE | FIBF_WRITE);
	BOOL changed = FALSE;

	memcpy(files->backup, files->output, files->drawer_length);
	strcpy(files->backup + files->drawer_length, "/old");
	if (!Rename(name, files->backup))
	{
		LONG error = IoErr();
		if ((error != ERROR_DELETE_PROTECTED && error != ERROR_WRITE_PROTECTED) || writable == prot ||
			!SetProtection(name, writable))
			return FALSE;
		changed = TRUE;
		if (!Rename(name, files->backup))
		{
			SetProtection(name, prot);
			return FALSE;
		}
	}
	if (!Rename(files->output, name))
	{
		if (!Rename(files->backup, name))
		{
			if (changed)
				SetProtection(files->backup, prot);
			ErrorReq(data, files->backup);
		}
		else if (changed)
			SetProtection(name, prot);
		return FALSE;
	}
	if (!DeleteFile(files->backup) && !(SetProtection(files->backup, writable) && DeleteFile(files->backup)))
	{
		SetProtection(files->backup, prot);
		ErrorReq(data, files->backup);
	}
	return TRUE;
}

static BOOL XADCommitReplacement(struct xoData *data,
								 struct XADReplacement *files,
								 char *name,
								 struct FileInfoBlock *before)
{
#ifdef DOPUS_AXRT
	// AxRT's directory handler gives every file a disk key of zero. Compare
	// the inode and the full change time across the requester and unpacking.
	if (files->root)
	{
		struct stat now;
		if (lstat(files->backup, &now) || now.st_dev != files->before.st_dev || now.st_ino != files->before.st_ino ||
			now.st_ctim.tv_sec != files->before.st_ctim.tv_sec || now.st_ctim.tv_nsec != files->before.st_ctim.tv_nsec)
			return FALSE;
		strcpy(data->buf, files->output);
		return linux_host_of_root(data->buf) && !rename(data->buf, files->backup);
	}
#endif
	return XADUnchanged(name, before) && XADInstallFile(data, files, name, before->fib_Protection);
}

static xadERROR XADReplaceFile(struct xoData *data,
							   struct Hook *hook,
							   char *name,
							   struct xadFileInfo *xfi,
							   struct FileInfoBlock *before)
{
	struct XADReplacement *files;
	xadERROR err;

	if (!(files = AllocVec(sizeof(*files), 0)))
	{
		ErrorReq(data, xadGetErrorText(XADERR_NOMEMORY));
		return XADERR_BREAK;
	}

#ifdef DOPUS_AXRT
	strcpy(files->backup, name);
	files->root = linux_host_of_root(files->backup);
	if (files->root && (lstat(files->backup, &files->before) || !S_ISREG(files->before.st_mode)))
	{
		ErrorReq(data, xadGetErrorText(XADERR_OPENFILE));
		FreeVec(files);
		return XADERR_BREAK;
	}
#endif

	err = XADAskReplace(data, name);
	if (!err && XADReserveDrawer(files, name))
	{
		err = XADWriteFile(data, hook, files->output, xfi);
		if (!err && !XADCommitReplacement(data, files, name, before))
		{
			ErrorReq(data, xadGetErrorText(XADERR_OUTPUT));
			err = XADERR_BREAK;
		}
		if (err)
			DeleteFile(files->output);
		files->output[files->drawer_length] = 0;
		DeleteFile(files->output);
	}
	else if (!err)
	{
		ErrorReq(data, xadGetErrorText(XADERR_MAKEDIR));
		err = XADERR_BREAK;
	}
	FreeVec(files);
	return err;
}

// FALSE stops this extraction. XAD reports its own I/O errors through the
// progress hook, and Skip applies to this entry only.
static BOOL XADExtractEntry(struct xoData *data, struct Hook *hook, char *name, struct xadFileInfo *xfi)
{
	D_S(struct FileInfoBlock, fib);
	BPTR lock;
	BOOL file;
	xadERROR err;

	if (XADFileInfoIsDirectory(xfi))
		return XADCreateDrawer(data, name, xfi);

	if ((lock = Lock(name, ACCESS_READ)))
	{
		file = Examine(lock, fib) && fib->fib_DirEntryType < 0;
		UnLock(lock);
		if (!file)
		{
			ErrorReq(data, xadGetErrorText(XADERR_FILEDIR));
			return FALSE;
		}
		err = XADReplaceFile(data, hook, name, xfi, fib);
	}
	else
	{
		LONG error = IoErr();
		if (error != ERROR_OBJECT_NOT_FOUND && error != ERROR_DIR_NOT_FOUND)
		{
			ErrorReq(data, xadGetErrorText(XADERR_OPENFILE));
			return FALSE;
		}
		err = XADWriteFile(data, hook, name, xfi);
	}
	if (!err)
		XADSetFileAttributes(name, xfi);
	return err != XADERR_BREAK;
}

static BOOL XADCopyDrawer(struct xoData *data, struct Hook *hook, char *prefix, char *dest, char *path)
{
	struct xadFileInfo *xfi;
	size_t len = strlen(prefix);
	BOOL ok = TRUE;

	for (xfi = data->ArcInf->xai_FileInfo; xfi && ok; xfi = xfi->xfi_Next)
	{
		char *rest = XADFileInfoName(xfi);
		if (XADFileInfoSkipListerEntry(xfi) || strncmp(prefix, rest, len))
			continue;
		rest += len;
		if (*rest == '/')
			rest++;
		else if (*rest || !XADFileInfoIsDirectory(xfi))
			continue;

		strcpy(path, dest);
		if (*rest && !AddPart(path, rest, 1024))
		{
			ErrorReq(data, xadGetErrorText(XADERR_SHORTBUFFER));
			ok = FALSE;
			break;
		}
		SetProgressWindowTags(data->ptr, PW_Info, (IPTR)rest, PW_FileDone, 0, PW_FileSize, xfi->xfi_Size, TAG_DONE);
		ok = XADExtractEntry(data, hook, path, xfi);
	}
	XADFinishDrawers(data);
	return ok;
}

struct XADCopyPaths
{
	char dest[1024], path[1024], drawer[1024];
};

static LONG XADCopyAs(struct xoData *data, struct XADCopyPaths *paths, char *name)
{
	snprintf(paths->path, sizeof(paths->path), DOpusGetString(locale, MSG_RENAME_FORM), name);
	strcpy(paths->drawer, name);
	return AsyncRequestTags(data->ipc,
							REQTYPE_SIMPLE,
							NULL,
							NULL,
							NULL,
							AR_Window,
							(IPTR)data->listw,
							AR_Message,
							(IPTR)paths->path,
							AR_Buffer,
							(IPTR)paths->drawer,
							AR_BufLen,
							200,
							AR_Button,
							(IPTR)DOpusGetString(locale, MSG_RENAME),
							AR_Button,
							(IPTR)DOpusGetString(locale, MSG_SKIP),
							AR_Button,
							(IPTR)DOpusGetString(locale, MSG_ABORT),
							AR_Flags,
							SRF_PATH_FILTER,
							TAG_END);
}

void _copy(struct xoData *data, char *name, char *Dest, BOOL CopyAs)
{
	struct Tree *tmp;
	struct XADCopyPaths *paths;
	struct Hook prhk;
	LONG count = 0, total;
	BOOL over = FALSE;
	DOpusCallbackInfo *infoptr = &data->hook;

	if (strlen(Dest) >= sizeof(paths->dest))
	{
		ErrorReq(data, xadGetErrorText(XADERR_SHORTBUFFER));
		return;
	}
	if (!(paths = AllocVec(sizeof(*paths), 0)))
	{
		ErrorReq(data, xadGetErrorText(XADERR_NOMEMORY));
		return;
	}

	xad_init_progress_hook(&prhk, data);

	total = countchar(name) / 2;

	data->All = 5;

	data->ptr = OpenProgressWindowTags(PW_Window,
									   (IPTR)data->listw,
									   PW_Title,
									   (IPTR)DOpusGetString(locale, MSG_EXTRACTING),
									   PW_FileCount,
									   total,
									   PW_FileSize,
									   1,
									   PW_Flags,
									   PWF_FILENAME | PWF_FILESIZE | PWF_GRAPH | PWF_ABORT | PWF_INFO,
									   TAG_DONE);

	for (tmp = data->cur->Child; tmp && !over; tmp = tmp->Next)
	{
		char *part = (char *)tmp->fib.fib_FileName;
		sprintf(data->buf, "\"%s\"", part);
		if (!strstr(name, data->buf))
			continue;

		if (CopyAs)
		{
			LONG result = XADCopyAs(data, paths, part);
			if (!result)
				break;
			if (result == 2)
				continue;
			part = paths->drawer;
		}

		strcpy(paths->dest, Dest);
		if (!*part || !AddPart(paths->dest, part, sizeof(paths->dest)))
		{
			ErrorReq(data, xadGetErrorText(XADERR_SHORTBUFFER));
			break;
		}
		SetProgressWindowTags(data->ptr, PW_FileName, (IPTR)tmp->fib.fib_FileName, PW_FileNum, ++count, TAG_DONE);
		if (tmp->fib.fib_DirEntryType < 0)
		{
			SetProgressWindowTags(
				data->ptr, PW_FileDone, 0, PW_FileSize, tmp->xfi->xfi_Size, PW_Info, (IPTR) "", TAG_DONE);
			over = !XADExtractEntry(data, &prhk, paths->dest, tmp->xfi);
		}
		else
		{
			strcpy(paths->drawer, &data->listpath[strlen(data->rootpath)]);
			AddPart(paths->drawer, tmp->fib.fib_FileName, sizeof(paths->drawer));
			over = !XADCopyDrawer(data, &prhk, paths->drawer, paths->dest, paths->path);
		}
		sprintf(data->buf, "lister select %s \"%s\" off", data->lists, FilePart(tmp->fib.fib_FileName));
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		DC_CALL2(infoptr, dc_RefreshLister, DC_REGA0, (APTR)data->listh, DC_REGD0, 0);
	}

	if (data->ptr)
		CloseProgressWindow(data->ptr);
	FreeVec(paths);
}

BOOL _path(struct xoData *data, char *path)
{
	char *old = path, *listerpath = data->listpath;
	struct Tree *tmp, *cur = data->root;
	char buf[sizeof(cur->fib.fib_FileName)];
	size_t x;
	DOpusCallbackInfo *infoptr = &data->hook;

	while (*path && (*path != ':') && (*listerpath == *path))
	{
		path++;
		listerpath++;
	}
	if (*path != ':')
	{
		sprintf(data->buf, "lister read %s %s", data->lists, old);
		DC_CALL4(
			infoptr, dc_SendCommand, DC_REGA0, IPCDATA(data->ipc), DC_REGA1, data->buf, DC_REGA2, NULL, DC_REGD0, 0);
		// data->hook.dc_SendCommand(IPCDATA(data->ipc),data->buf,NULL,NULL);
		return (TRUE);
	}

	*(++listerpath) = 0;
	x = strlen(path);
	if (path[x - 1] == '/')
		path[x - 1] = 0;

	while (*path)
	{
		tmp = cur;
		path++;
		for (x = 0; *path && *path != '/' && x < sizeof(buf) - 1; x++)
			buf[x] = *path++;
		buf[x] = 0;

		if ((*path && *path != '/') || !cur->Child)
		{
			ErrorReq(data, DOpusGetString(locale, MSG_NO_PATH_ERR));
			_cd(data, tmp);
			return (FALSE);
		}
		else
		{
			cur = cur->Child;
			while ((cur->fib.fib_DirEntryType < 0) || stricmp(cur->fib.fib_FileName, buf))
			{
				if (cur->Next)
					cur = cur->Next;
				else
				{
					ErrorReq(data, DOpusGetString(locale, MSG_NO_PATH_ERR));
					_cd(data, tmp);
					return (FALSE);
				}
			}
		}
		AddPart(data->listpath, cur->fib.fib_FileName, 512);
	}

	_cd(data, cur);

	return (FALSE);
}
///

/// Extract Archive
BOOL ExtractD(struct xoData *data)
{
	struct DosList *dl;
	struct DosEnvec *de;
	struct xadDiskInfo *xdi = data->ArcInf->xai_DiskInfo;
	struct xadDeviceInfo *dev;
	struct Hook prhk;
	WORD sel;
	Att_List *list;

	xad_init_progress_hook(&prhk, data);

	if ((list = Att_NewList(0)))
	{
		if ((dl = LockDosList(LDF_DEVICES | LDF_READ)))
		{
			while ((dl = NextDosEntry(dl, LDF_DEVICES)))
			{
				de = BADDR(((struct FileSysStartupMsg *)BADDR(dl->dol_misc.dol_handler.dol_Startup))->fssm_Environ);
				if ((xdi->xdi_Heads == de->de_Surfaces) &&
					(xdi->xdi_Cylinders == (de->de_HighCyl - de->de_LowCyl + 1)) &&
					(xdi->xdi_TrackSectors == (de->de_SectorPerBlock * de->de_BlocksPerTrack)))
					Att_NewNode(list, (((char *)BADDR(dl->dol_Name)) + 1), 0, ADDNODEF_SORT);
			}
			UnLockDosList(LDF_DEVICES | LDF_READ);

			sel = SelectionList(list,
								data->listw,
								NULL,
								DOpusGetString(locale, MSG_SELECT_DEST),
								-1,
								0,
								NULL,
								DOpusGetString(locale, MSG_OK),
								DOpusGetString(locale, MSG_ABORT),
								NULL,
								NULL);

			if ((sel >= 0) && (dev = xadAllocObject(XADOBJ_DEVICEINFO, (IPTR)NULL)))
			{
				SetProgressWindowTags(data->ptr,
									  PW_FileName,
									  (IPTR)FilePart(data->arcname),
									  PW_Info,
									  (IPTR) "",
									  PW_FileDone,
									  0,
									  PW_FileSize,
									  (xdi->xdi_TotalSectors * xdi->xdi_SectorSize),
									  TAG_DONE);
				dev->xdi_DOSName = Att_NodeName(list, sel);
				data->disk_unarc = TRUE;
				xadDiskUnArc(data->ArcInf,
							 XAD_ENTRYNUMBER,
							 1,
							 XAD_OUTDEVICE,
							 (IPTR)dev,
							 XAD_VERIFY,
							 TRUE,
							 XAD_PROGRESSHOOK,
							 (IPTR)&prhk,
							 TAG_DONE);
				data->disk_unarc = FALSE;
				xadFreeObject(dev, (IPTR)NULL);
			}
		}
		Att_RemList(list, 0);
	}

	return (FALSE);
}

BOOL ExtractF(struct xoData *data)
{
	struct xadFileInfo *xfi;
	struct Hook prhk;
	char FileName[1024];
	ULONG total = 0;
	BOOL over = FALSE;

	xad_init_progress_hook(&prhk, data);

	data->All = 5;

	/* Count only the entries the loop below extracts, so the bar reaches the end. */
	for (xfi = data->ArcInf->xai_FileInfo; xfi; xfi = xfi->xfi_Next)
	{
		if (!XADFileInfoSkipListerEntry(xfi))
			total++;
	}
	xfi = data->ArcInf->xai_FileInfo;

	SetProgressWindowTags(data->ptr, PW_FileCount, total, PW_FileSize, 0, TAG_DONE);

	total = 0;

	while (xfi && (!over))
	{
		if (XADFileInfoSkipListerEntry(xfi))
		{
			xfi = xfi->xfi_Next;
			continue;
		}
		strcpy(FileName, XADFileInfoName(xfi));
		*((char *)FilePart(FileName)) = 0;

		SetProgressWindowTags(data->ptr,
							  PW_FileName,
							  (IPTR)FilePart(xfi->xfi_FileName),
							  PW_FileNum,
							  ++total,
							  PW_Info,
							  (IPTR)FileName,
							  PW_FileDone,
							  0,
							  PW_FileSize,
							  xfi->xfi_Size,
							  TAG_DONE);

		strcpy(FileName, data->listpath);
		if (!AddPart(FileName, XADFileInfoName(xfi), sizeof(FileName)))
		{
			ErrorReq(data, xadGetErrorText(XADERR_SHORTBUFFER));
			over = TRUE;
			break;
		}
		over = !XADExtractEntry(data, &prhk, FileName, xfi);
		xfi = xfi->xfi_Next;
	}

	XADFinishDrawers(data);
	return (over);
}

/// Main
int LIBFUNC L_Module_Entry(REG(a0, char *args),
						   REG(a1, struct Screen *screen),
						   REG(a2, IPCData *ipc),
						   REG(a3, IPCData *main_ipc),
						   REG(d0, IPTR mod_id),
						   REG(d1, EXT_FUNC(func_callback)))
{
	char arcname[512];
	char buf[XAD_BUFFER_SIZE];
	STRPTR result;
	struct xoData data = {0};
	struct Tree root;
	DOpusCallbackInfo *infoptr = &data.hook;

	struct function_entry *Entry;

	ULONG err, total;
	STRPTR filename;

	struct RexxMsg *pkt;
	BOOL over = FALSE;
	char *a0, *a2, *a3, *a5, *a6, *a7;

	root.xfi = root.entry = root.Next = root.Child = NULL;
	data.ipc = ipc;
	data.screen = screen;
	data.root = &root;
	data.arcname = arcname;
	data.buf = buf;
	data.listw = NULL;
	data.cur = NULL;
	data.same_lister = FALSE;
	data.disk_unarc = FALSE;
	data.locale = locale;
	/*data.DOpusBase = DOpusBase;
	data.DOSBase = (APTR)DOSBase;
	data.UtilityBase = UtilityBase;*/
	data.password[0] = 0;

	NewList((struct List *)&data.Temp);

	data.hook.dc_Count = DOPUS_HOOK_COUNT;

	if (IPC_Command(main_ipc, HOOKCMD_GET_CALLBACKS, 0, &data.hook, 0, REPLY_NO_PORT) != DOPUS_HOOK_COUNT)
	{
		ErrorReq(&data, DOpusGetString(locale, MSG_NO_HOOKS_ERR));
		return (0);
	}

	if (!(data.rhand = NewMemHandle(0, 0, MEMF_CLEAR)))
		return (0);

	if (!(data.listp2 = (APTR)DC_CALL2(infoptr, dc_GetSource, DC_REGA0, IPCDATA(ipc), DC_REGA1, arcname)))
	{
		FreeMemHandle(data.rhand);
		return 0;
	}

	DC_CALL1(infoptr, dc_FirstEntry, DC_REGA0, IPCDATA(ipc));

	if (!(Entry = (APTR)DC_CALL1(infoptr, dc_GetEntry, DC_REGA0, IPCDATA(ipc))))
	{
		FreeMemHandle(data.rhand);
		return 0;
	}

	filename = (STRPTR)DC_CALL2(infoptr, dc_ExamineEntry, DC_REGA0, Entry, DC_REGD0, EE_NAME);

	/*if( !(data.listp2 = data.hook.dc_GetSource(IPCDATA(ipc), arcname)) ) return 0;

	data.hook.dc_FirstEntry(IPCDATA(ipc));

	if( !(Entry=data.hook.dc_GetEntry(IPCDATA(ipc))) ) return 0;

	filename = (STRPTR)data.hook.dc_ExamineEntry(Entry, EE_NAME);*/

	// note: this one was commented out by the author
	//	if( (!(data.listp2 = data.hook.dc_GetSource(IPCDATA(ipc), arcname))) ||
	//(!(Entry=data.hook.dc_GetEntry(IPCDATA(ipc)))) )

	// Remember the real directory the archive lives in (before the
	// filename is appended); XADOpenInLister needs it to leave the
	// archive again from the root
	strcpy(data.origpath, arcname);

	if (!AddPart(arcname, filename, sizeof(arcname)) || strlen(filename) + 2 > sizeof(data.rootpath))
	{
		ErrorReq(&data, xadGetErrorText(XADERR_SHORTBUFFER));
		FreeMemHandle(data.rhand);
		return 0;
	}

	strcpy(data.rootpath, filename);

	strcat(data.rootpath, ":");

	if (mod_id == 1)
	{
		if (!(data.destp = (APTR)DC_CALL2(infoptr, dc_GetDest, DC_REGA0, IPCDATA(ipc), DC_REGA1, data.listpath)))
		{
			FreeMemHandle(data.rhand);
			return 0;
		}

		DC_CALL2(infoptr, dc_EndDest, DC_REGA0, IPCDATA(ipc), DC_REGD0, 0);
		/*if(!(data.destp = data.hook.dc_GetDest(IPCDATA(ipc), data.listpath))) return(0);
		data.hook.dc_EndDest(IPCDATA(ipc), 0);*/

		data.listh = (IPTR)data.listp2->lister;
		data.listw = (APTR)DC_CALL1(infoptr, dc_GetWindow, DC_REGA0, data.listp2);
		// data.listw = data.hook.dc_GetWindow(data.listp2);
		xad_format_handle(data.lists, data.listh);

		sprintf(buf, "lister query %s numselentries", data.lists);
		total = DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
		// total=data.hook.dc_SendCommand(IPCDATA(ipc),buf,NULL,NULL);

		data.ptr = OpenProgressWindowTags(PW_Window,
										  (IPTR)data.listw,
										  PW_Title,
										  (IPTR)DOpusGetString(locale, MSG_EXTRACTING),
										  PW_FileCount,
										  total,
										  PW_Flags,
										  PWF_FILENAME | PWF_FILESIZE | PWF_GRAPH | PWF_ABORT | PWF_INFO,
										  TAG_DONE);

		if ((data.ArcInf = xadAllocObject(XADOBJ_ARCHIVEINFO, (IPTR)NULL)))
		{
			ULONG count = 0;
			while (Entry && (!over))
			{
				SetProgressWindowTags(data.ptr,
									  PW_Info,
									  (IPTR)FilePart(arcname),
									  PW_FileName,
									  (IPTR)DOpusGetString(locale, MSG_OPENING_ARC),
									  PW_FileNum,
									  ++count,
									  PW_FileCount,
									  total,
									  TAG_DONE);

				if (!(err = xad_open_file_archive(data.ArcInf, arcname)))
					data.ArcMode = data.ArcInf->xai_Client->xc_Flags & XADCF_DISKARCHIVER;

				if (err == XADERR_FILETYPE)
				{
					// *** DISKIMAGE
					if (!(err = xadGetDiskInfo(data.ArcInf, XAD_INFILENAME, (IPTR)arcname, TAG_DONE)))
					{
						data.ArcMode = XADCF_DISKARCHIVER;
						over = ExtractF(&data);
						xadFreeInfo(data.ArcInf);
					}
				}
				else if ((!err) && (data.ArcMode == XADCF_DISKARCHIVER))
				{
					// *** DISKARCHIVE
					struct TagItem ti[2];
					switch (AsyncRequestTags(ipc,
											 REQTYPE_SIMPLE,
											 NULL,
											 NULL,
											 NULL,
											 AR_Window,
											 (IPTR)data.listw,
											 AR_Message,
											 (IPTR)DOpusGetString(locale, MSG_DISKARC_EXTRACT),
											 AR_Button,
											 (IPTR)DOpusGetString(locale, MSG_FILES),
											 AR_Button,
											 (IPTR)DOpusGetString(locale, MSG_DISK),
											 AR_Button,
											 (IPTR)DOpusGetString(locale, MSG_ABORT),
											 AR_Flags,
											 SRF_PATH_FILTER,
											 TAG_END))
					{
					case 0:
						break;
					case 2:
						over = ExtractD(&data);
						break;
					default:
						xadFreeInfo(data.ArcInf);
						ti[0].ti_Tag = XAD_INFILENAME;
						ti[0].ti_Data = (IPTR)arcname;
						ti[1].ti_Tag = TAG_DONE;
						if (!(err = xadGetDiskInfo(data.ArcInf, XAD_INDISKARCHIVE, (IPTR)ti, TAG_DONE)))
							over = ExtractF(&data);
						break;
					}
				}
				else if (!err)
					// *** FILEARCHIVE
					over = ExtractF(&data);

				if (!err)
					xadFreeInfo(data.ArcInf);
				else
					ErrorReq(&data, xadGetErrorText(err));
				DC_CALL3(infoptr, dc_EndEntry, DC_REGA0, IPCDATA(ipc), DC_REGA1, Entry, DC_REGD0, TRUE);
				Entry = (APTR)DC_CALL1(infoptr, dc_GetEntry, DC_REGA0, IPCDATA(ipc));
				/*data.hook.dc_EndEntry(IPCDATA(ipc),Entry,TRUE);
				Entry=data.hook.dc_GetEntry(IPCDATA(ipc));*/
				if (Entry)
				{
					*((char *)PathPart(arcname)) = 0;
					AddPart(arcname, Entry->name, 512);
				}
			}
			// No explicit destination refresh here.  This code runs inside the
			// function process that holds the destination lister's busy lock, so
			// a "command source <lister> ScanDir <path>" round-trip launches a
			// second function process which cannot re-lock the busy lister
			// (LISTER_BUSY answers IPC_ABORT), drops the lister handle and ends
			// up opening a duplicate lister for the destination instead of
			// refreshing it (issue #174).  The XADExtract filetype function
			// carries the "rescan destination" flag, which now refreshes the
			// destination lister when the function unwinds.

			xadFreeObject(data.ArcInf, (IPTR)NULL);
		}

		if (data.ptr)
			CloseProgressWindow(data.ptr);
		FreeMemHandle(data.rhand);
		return (1);
	}

	DC_CALL2(infoptr, dc_EndSource, DC_REGA0, IPCDATA(ipc), DC_REGD0, 0);
	DC_CALL3(infoptr, dc_EndEntry, DC_REGA0, IPCDATA(ipc), DC_REGA1, Entry, DC_REGD0, TRUE);
	DC_CALL1(infoptr, dc_UnlockSource, DC_REGA0, IPCDATA(ipc));
	/*data.hook.dc_EndSource(IPCDATA(ipc), 0);
	data.hook.dc_EndEntry(IPCDATA(ipc), Entry, TRUE);
	data.hook.dc_UnlockSource(IPCDATA(ipc));*/

	//		data.listh = (IPTR)data.listp2->lister;
	//		sprintf(data.lists, "%d", data.listh);

	// XADOpenInLister: take over the source lister instead of opening
	// a fresh one.  Fall back to a new lister when there is no source
	// lister (desktop and AppMessage double-clicks pass none) or its
	// buffer already belongs to another custom handler (another
	// archive, an FTP session, ...)
	if (mod_id == 2 && data.listp2->lister)
	{
		data.listh = (IPTR)data.listp2->lister;
		xad_format_handle(data.lists, data.listh);

		sprintf(buf, "lister query %s handler", data.lists);
		if (!DC_CALL4(
				infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, (APTR)&result, DC_REGD0, COMMANDF_RESULT))
		{
			if (result)
			{
				data.same_lister = (result[0] == 0);
				FreeVec(result);
			}
		}

		if (!data.same_lister)
			data.listh = 0;
	}

	if (!data.same_lister)
	{
		if (!DC_CALL4(infoptr,
					  dc_SendCommand,
					  DC_REGA0,
					  IPCDATA(ipc),
					  DC_REGA1,
					  "lister new",
					  DC_REGA2,
					  (APTR)&result,
					  DC_REGD0,
					  COMMANDF_RESULT))
		// if(!data.hook.dc_SendCommand(IPCDATA(ipc), "lister new", &result, COMMANDF_RESULT))
		{
			if (!result)
			{
				FreeMemHandle(data.rhand);
				RemoveTemp(&data);
				return 0;
			}

			data.listh = xad_parse_handle(result);
			FreeVec(result);

			if (!data.listh)
			{
				FreeMemHandle(data.rhand);
				RemoveTemp(&data);
				return 0;
			}

			xad_format_handle(data.lists, data.listh);
		}

		// Could not get a lister at all
		else
		{
			FreeMemHandle(data.rhand);
			RemoveTemp(&data);
			return 0;
		}
	}

	// Validate the archive before touching the lister: the takeover
	// below empties the buffer and installs the handler, so on failure
	// the source lister must still be untouched (and no fresh lister
	// should have been opened either)
	if (!(data.ArcInf = xadAllocObject(XADOBJ_ARCHIVEINFO, (IPTR)NULL)))
	{
		FreeMemHandle(data.rhand);
		RemoveTemp(&data);
		return 0;
	}

	err = xad_open_file_archive(data.ArcInf, arcname);
	if (!err)
	{
		data.ArcMode = data.ArcInf->xai_Client->xc_Flags & XADCF_DISKARCHIVER;
	}
	else if (err == XADERR_FILETYPE)
	{
		if (!(err = xadGetDiskInfo(data.ArcInf, XAD_INFILENAME, (IPTR)arcname, TAG_DONE)))
		{
			data.ArcMode = XADCF_DISKARCHIVER;
		}
	}
	else if ((!err) && data.ArcMode)
	{
		struct TagItem ti[2];

		xadFreeInfo(data.ArcInf);
		ti[0].ti_Tag = XAD_INFILENAME;
		ti[0].ti_Data = (IPTR)arcname;
		ti[1].ti_Tag = TAG_DONE;
		err = xadGetDiskInfo(data.ArcInf, XAD_INDISKARCHIVE, (IPTR)ti, TAG_DONE);
	}

	if (err)
	{
		ErrorReq(&data, xadGetErrorText(err));
		xadFreeObject(data.ArcInf, (IPTR)NULL);
		FreeMemHandle(data.rhand);
		RemoveTemp(&data);
		return 0;
	}
	if (AllocPort(&data))
	{
		if (data.same_lister)
		{
			// The filetype function that invoked us holds this lister
			// busy for the whole module call; clear the visual busy
			// state so the lister stays usable while browsing
			sprintf(buf, "lister set %s busy off", data.lists);
			DC_CALL4(
				infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);

			// The taken-over lister still shows the real directory it was
			// reading; swap it to a fresh buffer so those entries don't
			// linger beneath the archive contents.  Deferred until the
			// port exists so an AllocPort failure leaves the lister
			// untouched; no handler is installed yet, so the swap's
			// cleanup of the old buffer stays quiet.  The old buffer
			// goes to the cache
			sprintf(buf, "lister empty %s", data.lists);
			DC_CALL4(
				infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
		}
		else
		{
			sprintf(buf, "lister wait %s quick", data.lists);
			DC_CALL4(
				infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
			// data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);
		}

		// Install the handler after the buffer swap: swapping with the
		// handler already installed makes RXCMD_EMPTY's cleanup of the
		// old buffer queue an "inactive" trap, which the event loop
		// would consume as its first message and end the browse at once
		sprintf(buf, "lister set %s handler %s " HANDLER_KEYS, data.lists, data.mp_name);
		DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);

			strcpy(data.listpath, data.rootpath);
			sprintf(buf, "lister set %s path %s", data.lists, data.listpath);
			DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
			// data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);

			sprintf(buf, "lister set %s source", data.lists);
			DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
			// data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);

			sprintf(buf, "lister set %s title %s", data.lists, DOpusGetString(locale, MSG_READING_ARCHIVE));
			DC_CALL4(infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
			DC_CALL2(infoptr, dc_RefreshLister, DC_REGA0, (APTR)data.listh, DC_REGD0, HOOKREFRESH_FULL);
			/*data.hook.dc_SendCommand(IPCDATA(ipc),buf,NULL,NULL);
			data.hook.dc_RefreshLister(data.listh, HOOKREFRESH_FULL);*/

			// The taken-over lister stays function-locked until we return;
			// a "lister wait" on it would never come back
			if (!data.same_lister)
			{
				sprintf(buf, "lister wait %s quick", data.lists);
				DC_CALL4(
					infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
				// data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);
			}

			PathNode *list_path = AllocVec(sizeof(*list_path), MEMF_CLEAR);

			if (list_path)
			{
				list_path->lister = (APTR)data.listh;
				data.listw = (APTR)DC_CALL1(infoptr, dc_GetWindow, DC_REGA0, list_path);
				FreeVec(list_path);
			}

					BuildTree(&data);
					ChangeDir(&data, &root);

					sprintf(buf, "lister set %s title XADopus: %s", data.lists, FilePart(arcname));
					DC_CALL4(
						infoptr, dc_SendCommand, DC_REGA0, IPCDATA(ipc), DC_REGA1, buf, DC_REGA2, NULL, DC_REGD0, 0);
					DC_CALL2(infoptr, dc_RefreshLister, DC_REGA0, (APTR)data.listh, DC_REGD0, HOOKREFRESH_FULL);
					/*data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);
					data.hook.dc_RefreshLister(data.listh, HOOKREFRESH_FULL);*/

					while (!over)
					{
						WaitMessage(&data);
						while ((!over) && (pkt = NextMessage(&data)))
						{
							// Opus sends custom handlers ARexx messages; on 64-bit
							// a DosPacket overlay is shifted by one argument
							a0 = (char *)pkt->rm_Args[0];
							a2 = (char *)pkt->rm_Args[2];
							a3 = (char *)pkt->rm_Args[3];
							a5 = (char *)pkt->rm_Args[5];
							a6 = (char *)pkt->rm_Args[6];
							a7 = (char *)pkt->rm_Args[7];

							if (!strcmp(a0, "inactive"))
							{
								sprintf(buf, "dopus remtrap * %s", data.mp_name);
								DC_CALL4(infoptr,
										 dc_SendCommand,
										 DC_REGA0,
										 IPCDATA(ipc),
										 DC_REGA1,
										 buf,
										 DC_REGA2,
										 NULL,
										 DC_REGD0,
										 0);
								// data.hook.dc_SendCommand(IPCDATA(ipc), buf, NULL, NULL);
								over = TRUE;
							}
							else if (!stricmp(a0, "doubleclick"))
							{
								_doubleclick(&data, a2, a6);
							}
							else if (!stricmp(a0, "parent"))
							{
								_parent(&data);
							}
							else if (!stricmp(a0, "root"))
							{
								_root(&data);
							}
							else if (!strcmp(a0, "path"))
							{
								over = _path(&data, a2);
							}
							else if (strstr(viewcmds, a0))
							{
								_viewcommand(&data, a0, a2);
							}
							else if (!strcmp(a0, "dropfrom"))
							{
								_copy(&data, a2, a5, FALSE);
								_scandir(&data, a3, a5);
							}
							else if ((!stricmp(a0, "copy")) || (!stricmp(a0, "move")))
							{
								_copy(&data, a2, a7, FALSE);
								_scandir(&data, a3, a7);
							}
							else if ((!stricmp(a0, "copyas")) || (!stricmp(a0, "moveas")))
							{
								_copy(&data, a2, a7, TRUE);
								_scandir(&data, a3, a7);
							}
							ReplyMsg((struct Message *)pkt);
						}
					}
			FreePort(&data);
	}

	xadFreeInfo(data.ArcInf);
	xadFreeObject(data.ArcInf, (IPTR)NULL);

	FreeMemHandle(data.rhand);
	RemoveTemp(&data);

	return (1);
}
///
