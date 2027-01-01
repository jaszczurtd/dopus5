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

xadERROR XADAskReplace(struct xoData *data, char *name)
{
	LONG rc;

	if (data->All == TRUE)
		return XADERR_OK;
	if (data->All == FALSE)
		return XADERR_SKIP;

	snprintf(data->buf, XAD_BUFFER_SIZE, DOpusGetString(data->locale, MSG_EXISTS_FORM), FilePart(name));
	rc = AsyncRequestTags(data->ipc,
						  REQTYPE_SIMPLE,
						  NULL,
						  NULL,
						  NULL,
						  AR_Screen,
						  (IPTR)data->screen,
						  AR_Message,
						  (IPTR)data->buf,
						  AR_Button,
						  (IPTR)DOpusGetString(data->locale, MSG_REPLACE),
						  AR_Button,
						  (IPTR)DOpusGetString(data->locale, MSG_REPLACE_ALL),
						  AR_Button,
						  (IPTR)DOpusGetString(data->locale, MSG_SKIP),
						  AR_Button,
						  (IPTR)DOpusGetString(data->locale, MSG_SKIP_ALL),
						  AR_Button,
						  (IPTR)DOpusGetString(data->locale, MSG_ABORT),
						  (data->listw) ? AR_Window : TAG_END,
						  (IPTR)data->listw,
						  TAG_END);
	if (rc == 2 || rc == 4)
		data->All = (rc == 2);
	if (rc == 1 || rc == 2)
		return XADERR_OK;
	return (rc == 3 || rc == 4) ? XADERR_SKIP : XADERR_BREAK;
}

// Copy a text for a requester command, without the characters that end it
static void copy_request_text(char *buf, size_t size, const char *text)
{
	size_t i = 0;

	while (*text && i < size - 1)
	{
		char ch = *text++;

		if (ch == '"' || ch == '\r' || ch == '\n')
			ch = ' ';
		buf[i++] = ch;
	}
	buf[i] = 0;
}

ULONG LIBFUNC L_ProgressHook(REG(a0, struct Hook *hook), REG(a2, int skip), REG(a1, struct xadProgressInfo *xpi))
{
	struct xoData *data = hook->h_Data;
	/*struct Library *DOpusBase;
	struct DosLibrary *DOSBase;
	struct UtilityBase *UtilityBase;*/
	//	struct TagItem tags[] = {{PW_FileDone, 0, TAG_DONE}};
	struct TagItem tags[] = {{PW_FileDone, 0}, {TAG_DONE}};
	/*	struct TagItem reqtags[]={AR_Window,0,AR_Message,0, AR_Button,0,
						AR_Button,0, AR_Button,0, AR_Button,0,
						AR_Button,0, AR_Button,0, TAG_DONE};*/
	ULONG ret = XADPIF_OK;
	DOpusCallbackInfo *infoptr = &data->hook;

	tags[0].ti_Data = xpi->xpi_CurrentSize;

	/*if(!(DOpusBase=data->DOpusBase)) return(0);
	if(!(DOSBase=data->DOSBase)) return(0);
	if(!(UtilityBase=data->UtilityBase)) return(0);*/

	SetProgressWindow(data->ptr, tags);

	switch (xpi->xpi_Mode)
	{
	case XADPMODE_ERROR: {
		char safe_err[256];
		const char *err_text = xadGetErrorText(xpi->xpi_Error);

		// A missing or wrong password of a file: the caller asks for it
		// (PasswordReq); a disk archive gets no password, so it reports it
		if (xpi->xpi_Error == XADERR_PASSWORD && !data->disk_unarc)
			break;

		copy_request_text(safe_err, sizeof(safe_err), err_text ? err_text : "");
		snprintf(data->buf,
				 XAD_BUFFER_SIZE,
				 "lister request %s \"%s\" %s|%s",
				 data->lists,
				 safe_err,
				 DOpusGetString(data->locale, MSG_OK),
				 DOpusGetString(data->locale, MSG_ABORT));
		if (!DC_CALL4(infoptr,
					  dc_SendCommand,
					  DC_REGA0,
					  IPCDATA(data->ipc),
					  DC_REGA1,
					  data->buf,
					  DC_REGA2,
					  NULL,
					  DC_REGD0,
					  0))
			// if(!data->hook.dc_SendCommand(IPCDATA(data->ipc), data->buf, NULL, NULL))
			ret &= ~XADPIF_OK;
		break;
	}

	// An unexpected collision after the destination check must never
	// let xadmaster open the new arrival with MODE_NEWFILE.
	case XADPMODE_ASK:
		if (xpi->xpi_Status & XADPIF_OVERWRITE)
			ret = 0;
		break;
	}
	return ret;
}
