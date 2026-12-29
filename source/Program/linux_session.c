/*

Directory Opus 5
AxRT (Linux) port: signals and mounts of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * SIGTERM (logout), SIGINT (Ctrl-C in a terminal) and SIGHUP make DOpus quit
 * as if Quit had been chosen without a requester: a task waits for them
 * (linux_session_host.c) and sends IPC_QUIT to the main process. When media
 * are mounted or unmounted, the same task updates the places
 * (linux_places.c) and has the desktop read its disks again.
 *
 * After such a signal nobody answers a requester, and a process waiting in
 * an ASL requester does not read its quit message: the main process would
 * wait for it forever (a function asking for its destination, a lister busy
 * with that function, an editor asking for a file). A patch of AslRequest()
 * lists the ASL requesters while they are up, and after the signal the task
 * ends each as Cancel would (AbortAslRequest()), every 20 ms until DOpus has
 * quit, since a process may open one later; new ones then return at once.
 */

#include "dopus.h"
#include "linux_places.h"
#include "linux_share_host.h"
#include "linux_session.h"
#include "linux_session_host.h"
#include "linux_xdnd_host.h"
#include "linux_mime_host.h"
#include "linux_thumbnail_host.h"
#include "linux_trash.h"
#include "linux_trash_view.h"
#include "linux_filechooser.h"
#include "linux_skin.h"
#include "../Library/linux_window_host.h"
#include <dopus/linux_filechooser.h>

static int signals_caught;
static int session_state; // 0 off, 1 task waiting, 2 task ended

// ASL requesters up (AslRequest() patch): a node on the stack of the patch
struct AslOpen
{
	struct MinNode node;
	APTR req;
};
static struct SignalSemaphore asl_lock;
static struct MinList asl_open;
static BOOL asl_quit;  // after a signal: AslRequest() returns at once
static APTR asl_old;   // the vector before the patch; NULL without the patch
#define ASL_REQUEST_LVO 10

BOOL session_asl_quitting(void)
{
	return __atomic_load_n(&asl_quit, __ATOMIC_ACQUIRE);
}

// The patch, called as AslRequest(); the library base goes on to the next
// function in the vector
static BOOL session_asl_request(APTR req, struct TagItem *tags)
{
	APTR old = __atomic_load_n(&asl_old, __ATOMIC_ACQUIRE);
	struct AslOpen open;
	struct TagItem native_tags[] = {
		{AXRT_ASL_FILE_CHOOSER, (IPTR)session_filechooser},
		{TAG_MORE, (IPTR)tags},
	};
	BOOL ret;

	open.req = req;
	ObtainSemaphore(&asl_lock);
	if (session_asl_quitting())
	{
		ReleaseSemaphore(&asl_lock);
		return FALSE;
	}
	AddTail((struct List *)&asl_open, (struct Node *)&open);
	ReleaseSemaphore(&asl_lock);

	ret = AROS_CALL2(
		BOOL, old, AROS_LCA(APTR, req, A0), AROS_LCA(struct TagItem *, native_tags, A1), struct Library *, AslBase);

	ObtainSemaphore(&asl_lock);
	Remove((struct Node *)&open);
	ReleaseSemaphore(&asl_lock);
	return ret;
}

// Ends the ASL requesters up now as Cancel would. AbortAslRequest() waits for
// the requester, so no lock is held then; the pointer only finds the
// requester in asl.library's own list. One that has not opened its window
// yet is not found, hence the repetition.
static void session_asl_abort(void)
{
	APTR found[16];
	struct AslOpen *open;
	short count = 0, num;

	ObtainSemaphoreShared(&asl_lock);
	for (open = (struct AslOpen *)asl_open.mlh_Head; open->node.mln_Succ && count < 16;
		 open = (struct AslOpen *)open->node.mln_Succ)
		found[count++] = open->req;
	ReleaseSemaphore(&asl_lock);

	for (num = 0; num < count; num++)
		AbortAslRequest(found[num]);
}

// Another X11 client may have replaced a cut selection. The listers
// can now draw the source entries with their usual colours again.
static int session_event(int interval)
{
	int event;
	while ((event = session_host_wait(interval)) == SESSION_HOST_CLIPBOARD)
		IPC_ListCommand(&GUI->lister_list, LISTER_REFRESH_WINDOW, REFRESHF_FULL, 0, 0);
	return event;
}

static void session_proc(void)
{
	int event, interval = 2000, until_settings = 0;
	struct LinuxXSettings xsettings = {0};

	// Every 2 s a look at the icon theme of the session: when it changes, the
	// desktop reads its icons again (Icons/Reset), with the images of the
	// new theme; at the GTK theme, for the skin of the windows; and at the
	// Trash, for the image of its icon
	while ((event = session_event(interval)) == SESSION_HOST_MOUNTS || event == SESSION_HOST_TIMEOUT)
	{
		if (event == SESSION_HOST_TIMEOUT)
		{
			int redraw;
			until_settings -= interval;
			if (until_settings <= 0)
			{
				int previews_changed;
				if (mimehost_theme_changed(linux_window_xsettings_changed(&xsettings), &previews_changed))
					IPC_Command(&main_ipc, MAINCMD_COMMAND, MENU_ICON_RESET, 0, 0, 0);
				if (previews_changed)
					thumbhost_invalidate();
				linux_skin_poll();

				// The Trash of the desktop filled or emptied (Delete, Empty
				// Trash, other programs): its other image; a Disk.info of a
				// network share found or gone: its icon
				if (linux_trash_changed() | sharehost_icons_changed())
					IPC_Command(&main_ipc, MAINCMD_REFRESH_DRIVES, 0, 0, 0, 0);

				// The trashes changed: the Trash views read them again
				linux_trash_view_poll();
				until_settings = 2000;
			}
			interval = thumbhost_poll(&redraw);
			if (redraw)
				IPC_Command(&main_ipc, MAINCMD_THUMBNAILS_READY, redraw, 0, 0, 0);
			continue;
		}

		// a desktop mounts in steps; let them settle
		Delay(25);
		places_sync();
		places_refresh_device_lists();
		IPC_Command(&main_ipc, MAINCMD_REFRESH_DRIVES, 0, 0, 0, 0);
	}
	linux_window_end_xsettings(&xsettings);
	thumbhost_stop();
	if (event > 0)
	{
		IPC_Command(&main_ipc, IPC_QUIT, 0, 0, 0, 0);
		if (__atomic_load_n(&asl_old, __ATOMIC_ACQUIRE))
		{
			ObtainSemaphore(&asl_lock);
			__atomic_store_n(&asl_quit, TRUE, __ATOMIC_RELEASE);
			ReleaseSemaphore(&asl_lock);
			do
				session_asl_abort();
			while (session_host_wait(20) != 0);
		}
	}
	__atomic_store_n(&session_state, 2, __ATOMIC_RELEASE);
}

void session_init_signals(void)
{
	signals_caught = (session_host_init() == 0);
}

void session_init(void)
{
	if (!signals_caught)
		return;

	// The patch: the next function is known before the vector changes, since
	// Forbid() does not stop the other cores
	InitSemaphore(&asl_lock);
	NewList((struct List *)&asl_open);
	Forbid();
	__atomic_store_n(&asl_old, __AROS_GETVECADDR(AslBase, ASL_REQUEST_LVO), __ATOMIC_RELEASE);
	SetFunction(AslBase, -ASL_REQUEST_LVO * LIB_VECTSIZE, (APTR)session_asl_request);
	Permit();

	__atomic_store_n(&session_state, 1, __ATOMIC_RELEASE);
	if (!CreateNewProcTags(NP_Entry, (IPTR)session_proc, NP_Name, (IPTR) "dopus_session", NP_StackSize, 16384, TAG_END))
		__atomic_store_n(&session_state, 0, __ATOMIC_RELEASE);
}

// Ends the task (it may already have ended after a signal) before DOpus goes,
// and gives AslRequest() back its vector (before asl.library closes)
void session_cleanup(void)
{
	short i;

	if (__atomic_load_n(&session_state, __ATOMIC_ACQUIRE) == 1)
	{
		session_host_stop();
		for (i = 0; i < 100 && __atomic_load_n(&session_state, __ATOMIC_ACQUIRE) == 1; i++)
			Delay(1);
	}

	xdndhost_clipboard_stop();

	// Unless another program patched it after us; a call still in the patch
	// returns into this program, which stays loaded, and keeps its node
	if (__atomic_load_n(&asl_old, __ATOMIC_ACQUIRE))
	{
		Forbid();
		if (__AROS_GETVECADDR(AslBase, ASL_REQUEST_LVO) == (APTR)session_asl_request)
			SetFunction(AslBase, -ASL_REQUEST_LVO * LIB_VECTSIZE, __atomic_load_n(&asl_old, __ATOMIC_ACQUIRE));
		Permit();
	}
}
