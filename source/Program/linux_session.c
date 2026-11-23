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
 */

#include "dopus.h"
#include "linux_places.h"
#include "linux_session.h"
#include "linux_session_host.h"

static int signals_caught;
static int session_state; // 0 off, 1 task waiting, 2 task ended

static void session_proc(void)
{
	int event;

	while ((event = session_host_wait()) == SESSION_HOST_MOUNTS)
	{
		// a desktop mounts in steps; let them settle
		Delay(25);
		places_sync();
		IPC_Command(&main_ipc, MAINCMD_REFRESH_DRIVES, 0, 0, 0, 0);
	}
	if (event > 0)
		IPC_Command(&main_ipc, IPC_QUIT, 0, 0, 0, 0);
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
	__atomic_store_n(&session_state, 1, __ATOMIC_RELEASE);
	if (!CreateNewProcTags(NP_Entry, (IPTR)session_proc, NP_Name, (IPTR) "dopus_session", NP_StackSize, 16384, TAG_END))
		__atomic_store_n(&session_state, 0, __ATOMIC_RELEASE);
}

// Ends the task (it may already have ended after a signal) before DOpus goes
void session_cleanup(void)
{
	short i;

	if (__atomic_load_n(&session_state, __ATOMIC_ACQUIRE) != 1)
		return;
	session_host_stop();
	for (i = 0; i < 100 && __atomic_load_n(&session_state, __ATOMIC_ACQUIRE) == 1; i++)
		Delay(1);
}
