/* Directory Opus 5, AxRT (Linux) port. */
#include <dopus/common.h>
#include <libraries/dopus5.h>
#include <proto/dos.h>
#include <proto/dopus5.h>
#include <dopus/linux_mounts.h>

#include "linux_dialog.h"
#include "linux_filechooser_protocol.h"
#include "linux_viewer.h"

int linux_viewer(IPCData *ipc, const char *name, struct DialogViewer *request)
{
	char program[512], fonts[4];
	char *paths;
	DialogHost *dialog = NULL;
	int result = LINUX_VIEWER_UNAVAILABLE;
	BOOL shown = FALSE;

	if (!linux_dialog_program(program, sizeof(program)) || !(paths = AllocVec(CHOOSER_PATH_BYTES * 2, 0)))
		return result;

	if (linux_mount_object_path(
			name, paths, CHOOSER_PATH_BYTES, paths + CHOOSER_PATH_BYTES, CHOOSER_PATH_BYTES, linux_mount_to_host))
	{
		request->path = paths + CHOOSER_PATH_BYTES;
		request->latin2 = GetVar("dopus/LinuxFonts", fonts, sizeof(fonts), GVF_GLOBAL_ONLY) > 0 && fonts[0] == '1';
		dialog = dialoghost_viewer(program, request);
		request->path = NULL;
	}
	FreeVec(paths);
	if (!dialog)
		return result;

	for (;;)
	{
		IPCMessage *message;
		BOOL quit = FALSE;

		while (ipc && (message = (IPCMessage *)GetMsg(ipc->command_port)))
		{
			switch (message->command)
			{
			case IPC_ABORT:
			case IPC_QUIT:
				quit = TRUE;
				break;
			case IPC_HIDE:
				dialoghost_hide(dialog);
				break;
			case IPC_SHOW:
			case IPC_ACTIVATE:
				dialoghost_activate(dialog);
				break;
			}
			IPC_Reply(message);
		}
		if (quit)
		{
			result = LINUX_VIEWER_CLOSE;
			break;
		}
		int value;
		int event = dialoghost_poll(dialog, 50, &value);
		if (event == DIALOGHOST_SHOWN)
			shown = TRUE;
		else if (event == DIALOGHOST_GONE || event == DIALOGHOST_CODE)
		{
			if (shown)
				result = event == DIALOGHOST_CODE && value >= LINUX_VIEWER_CLOSE && value <= LINUX_VIEWER_DELETE
							 ? value
							 : LINUX_VIEWER_CLOSE;
			break;
		}
	}
	dialoghost_stop(dialog);
	return result;
}
