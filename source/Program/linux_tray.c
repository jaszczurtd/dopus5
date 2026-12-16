/*

Directory Opus 5
AxRT (Linux) port: the icon of DOpus in the tray of the desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A task starts the dialog helper with the entries of the menu of the icon
 * (Library/linux_dialog_tray.c) and waits for its answers; an entry chosen
 * goes to the main process as the item of the same name in the menus of the
 * screen (menu_process_event()), so Quit... asks first as there. A click on
 * the icon itself brings the listers to the front, or opens one when there
 * is none. Without a tray on the desktop the helper waits for one; without
 * a session bus it ends, and the task with it.
 *
 * The helper also checks for a new version of Linux Opus
 * (Library/linux_dialog_update.c) with the version of this build, the file
 * DOpus5:System/update-check and the option of Environment, which it learns
 * again when it changes (tray_update_check()).
 */

#include "dopus.h"
#include "linux_tray.h"
#include <dopus/linux_frames.h>
#include "linux_launch.h"
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"

// The release of the Linux Opus packages (axrt/version, Program/makefile.axrt);
// a build without it does not check for a new version
#ifdef LINUX_OPUS_VERSION
	#define TRAY_STRING(x) TRAY_STRING2(x)
	#define TRAY_STRING2(x) #x
	#define TRAY_VERSION TRAY_STRING(LINUX_OPUS_VERSION)
#else
	#define TRAY_VERSION NULL
#endif

static const struct
{
	ULONG command, label;  // a line between entries without them
} tray_entries[] = {
	{MENU_NEW_LISTER, MSG_NEW_LISTER},
	{MENU_EDIT_ENVIRONMENT, MSG_ENVIRONMENT_EDIT},
	{MENU_ABOUT, MSG_ABOUT_MENU},
	{0, 0},
	{MENU_QUIT, MSG_QUIT_MENU},
};
#define TRAY_ENTRIES ((int)(sizeof(tray_entries) / sizeof(tray_entries[0])))

static struct SignalSemaphore tray_lock;
static DialogHost *tray_host;					 // while the task waits for it (tray_lock)
static BOOL tray_quit;							 // quit() came (tray_lock)
static int tray_state;							 // 0 off, 1 task running, 2 task ended
static char tray_check_file[512];				 // host path of DOpus5:System/update-check, "" without
static BOOL tray_check_wanted, tray_check_sent;	 // the option of Environment, and what the helper has (tray_lock)

static void tray_proc(void)
{
	const char *labels[TRAY_ENTRIES];
	DialogHost *host = NULL;
	char program[512];
	int event, value;
	BOOL wait;

	for (int i = 0; i < TRAY_ENTRIES; ++i)
		labels[i] = tray_entries[i].label ? (const char *)GetString(&locale, tray_entries[i].label) : "";
	ObtainSemaphore(&tray_lock);
	tray_check_sent = tray_check_wanted;
	ReleaseSemaphore(&tray_lock);
	if (linux_dialog_program(program, sizeof(program)))
	{
		struct DialogTray tray = {"Linux Opus",
								  labels,
								  TRAY_ENTRIES,
								  linux_fonts_on(),
								  TRAY_VERSION,
								  tray_check_file[0] ? tray_check_file : NULL,
								  tray_check_sent};
		host = dialoghost_tray(program, &tray);
	}

	ObtainSemaphore(&tray_lock);
	wait = host && !tray_quit;
	tray_host = wait ? host : NULL;
	// The option changed while the helper started
	if (wait && tray_check_wanted != tray_check_sent && dialoghost_tray_check(host, tray_check_wanted))
		tray_check_sent = tray_check_wanted;
	ReleaseSemaphore(&tray_lock);

	while (wait && (event = dialoghost_poll(host, -1, &value)) != DIALOGHOST_GONE)
	{
		if (event == DIALOGHOST_BUTTON && value >= 0 && value < TRAY_ENTRIES && tray_entries[value].command)
			IPC_Command(&main_ipc, MAINCMD_COMMAND, tray_entries[value].command, 0, 0, 0);
		else if (event == DIALOGHOST_CODE)
			IPC_Command(&main_ipc, MAINCMD_COMMAND, MENU_SHOW_LISTERS, 0, 0, 0);
	}

	ObtainSemaphore(&tray_lock);
	tray_host = NULL;
	ReleaseSemaphore(&tray_lock);
	dialoghost_stop(host);
	__atomic_store_n(&tray_state, 2, __ATOMIC_RELEASE);
}

void tray_init(void)
{
	InitSemaphore(&tray_lock);
	tray_check_wanted = !(environment->env->env_flags & ENVF_LINUX_NO_UPDATE_CHECK);
	if (!linux_host_name("DOpus5:System/update-check", tray_check_file, sizeof(tray_check_file)))
		tray_check_file[0] = 0;
	__atomic_store_n(&tray_state, 1, __ATOMIC_RELEASE);
	if (!CreateNewProcTags(NP_Entry, (IPTR)tray_proc, NP_Name, (IPTR) "dopus_tray", NP_StackSize, 16384, TAG_END))
		__atomic_store_n(&tray_state, 0, __ATOMIC_RELEASE);
}

void tray_cleanup(void)
{
	if (__atomic_load_n(&tray_state, __ATOMIC_ACQUIRE) != 1)
		return;
	ObtainSemaphore(&tray_lock);
	tray_quit = TRUE;
	dialoghost_disconnect(tray_host);
	ReleaseSemaphore(&tray_lock);
	for (short i = 0; i < 100 && __atomic_load_n(&tray_state, __ATOMIC_ACQUIRE) == 1; i++)
		Delay(1);
}

void tray_update_check(void)
{
	if (__atomic_load_n(&tray_state, __ATOMIC_ACQUIRE) != 1)
		return;
	ObtainSemaphore(&tray_lock);
	tray_check_wanted = !(environment->env->env_flags & ENVF_LINUX_NO_UPDATE_CHECK);
	if (tray_host && tray_check_wanted != tray_check_sent && dialoghost_tray_check(tray_host, tray_check_wanted))
		tray_check_sent = tray_check_wanted;
	ReleaseSemaphore(&tray_lock);
}
