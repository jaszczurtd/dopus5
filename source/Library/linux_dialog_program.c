/* Directory Opus 5, AxRT (Linux) port. */
#include <dopus/common.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <strings.h>

#include "linux_dialog.h"

BOOL linux_dialog_program(char *path, int size)
{
	struct Process *process = (struct Process *)FindTask(NULL);
	APTR saved_window = process->pr_WindowPtr;
	BPTR lock;

	// An unavailable DOpus5: assign must not open a DOS requester.
	process->pr_WindowPtr = (APTR)-1;
	lock = Lock("DOpus5:dopus-dialog", ACCESS_READ);
	process->pr_WindowPtr = saved_window;
	if (!lock)
		return FALSE;

	BOOL found = NameFromLock(lock, path, size) && !strncasecmp(path, "ROOT:", 5);
	UnLock(lock);
	if (found)
	{
		memmove(path + 1, path + 5, strlen(path + 5) + 1);
		path[0] = '/';
	}
	return found;
}
