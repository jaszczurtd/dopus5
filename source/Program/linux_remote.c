/*

Directory Opus 5
AxRT (Linux) port: folders and commands that other programs send to the
running DOpus

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A task starts the dialog helper with a "remote" request
 * (Library/linux_dialog_remote.c): the helper listens on the socket beside
 * the instance lock for the programs of the user (run-dopus, dopus-dialog
 * --send) and, while Linux Opus is the program for folders, takes the calls
 * of org.freedesktop.FileManager1. Each folder opens in a new lister
 * (ScanDir NEW), each item shows selected in a new lister of its folder
 * (ScanDir NEW CONTAINER), and a command runs as from the Execute Command
 * dialog, with the active lister as the source. Without the helper other
 * programs reach no DOpus, and run-dopus says so.
 */

#include "dopus.h"
#include "linux_remote.h"
#include <dopus/linux_names.h>
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"
#include "../Library/linux_remote_host.h"

static struct SignalSemaphore remote_lock;
static DialogHost *remote_host;	 // while the task waits for it (remote_lock)
static BOOL remote_quit;		 // remote_cleanup() came (remote_lock)
static int remote_state;		 // 0 off, 1 task running, 2 task ended

/* ScanDir for the Linux path, NEW and with CONTAINER to show an item
   (AllocVec); NULL for a path that is not absolute. The path goes on ROOT:
   in quotes, each ':' of its names as U+F03A (<dos/hostnames.h>): "{"
   doubles for the parser of functions, and "*" escapes "*" and '"' for
   ReadArgs. */
static char *remote_scandir(const char *path, BOOL show)
{
	const char *start = show ? "ScanDir NEW CONTAINER \"ROOT:" : "ScanDir NEW \"ROOT:";
	char *command, *out;

	if (path[0] != '/' || !(command = AllocVec(strlen(start) + HOSTNAME_COLON_SIZE * strlen(path) + 2, MEMF_ANY)))
		return NULL;
	strcpy(command, start);
	out = command + strlen(start);
	for (const char *p = path + 1; *p; p++)
	{
		if (*p == ':')
		{
			memcpy(out, HOSTNAME_COLON_UTF8, HOSTNAME_COLON_SIZE);
			out += HOSTNAME_COLON_SIZE;
			continue;
		}
		if (*p == '{')
			*out++ = '{';
		else if (*p == '*' || *p == '"')
			*out++ = '*';
		*out++ = *p;
	}
	*out++ = '"';
	*out = 0;
	return command;
}

/* Runs a command of DOpus as the Execute Command dialog does */
static void remote_run(char *text)
{
	Cfg_Function *function;

	if ((function = new_default_function(text, global_memory_pool)))
	{
		function->function.flags2 |= FUNCF2_FREE_FUNCTION;
		function_launch_quick(FUNCTION_RUN_FUNCTION, function, 0);
	}
}

static void remote_proc(void)
{
	DialogHost *host = NULL;
	char program[512], *text = AllocVec(REMOTE_TEXT_MAX, MEMF_ANY);
	int event, kind;
	BOOL wait;

	if (text && linux_dialog_program(program, sizeof(program)))
		host = dialoghost_remote(program);

	ObtainSemaphore(&remote_lock);
	wait = host && !remote_quit;
	remote_host = wait ? host : NULL;
	ReleaseSemaphore(&remote_lock);

	while (wait && (event = dialoghost_read(host, -1, &kind, text, REMOTE_TEXT_MAX)) != DIALOGHOST_GONE)
	{
		char *command;

		if (event != DIALOGHOST_REMOTE)
			continue;
		if (kind == REMOTE_COMMAND)
			remote_run(text);
		else if ((command = remote_scandir(text, kind == REMOTE_SHOW)))
		{
			remote_run(command);
			FreeVec(command);
		}
	}

	ObtainSemaphore(&remote_lock);
	remote_host = NULL;
	ReleaseSemaphore(&remote_lock);
	dialoghost_stop(host);
	FreeVec(text);
	__atomic_store_n(&remote_state, 2, __ATOMIC_RELEASE);
}

void remote_init(void)
{
	InitSemaphore(&remote_lock);
	__atomic_store_n(&remote_state, 1, __ATOMIC_RELEASE);
	if (!CreateNewProcTags(NP_Entry, (IPTR)remote_proc, NP_Name, (IPTR) "dopus_remote", NP_StackSize, 16384, TAG_END))
		__atomic_store_n(&remote_state, 0, __ATOMIC_RELEASE);
}

void remote_cleanup(void)
{
	if (__atomic_load_n(&remote_state, __ATOMIC_ACQUIRE) != 1)
		return;
	ObtainSemaphore(&remote_lock);
	remote_quit = TRUE;
	dialoghost_disconnect(remote_host);
	ReleaseSemaphore(&remote_lock);
	for (short i = 0; i < 100 && __atomic_load_n(&remote_state, __ATOMIC_ACQUIRE) == 1; i++)
		Delay(1);
}
