/*

Directory Opus 5
AxRT (Linux) port: the skins with the scroll bars of the GTK theme

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include "dopus.h"
#include <intuition/extensions.h>
#include "linux_skin.h"
#include "linux_mime_host.h"
#include "../Library/linux_scrollbar_theme.h"

#define HOST_ROOT "ROOT:"
#define PATH_SIZE 600

static struct SignalSemaphore skin_lock;
static char newest[PATH_SIZE];	// host path of the newest skins; "": they are not ours to change
static BOOL waiting;			// the main process has not seen the newest skins yet
static char shown[PATH_SIZE];	// AmigaDOS path of the skin in use; main process only

void linux_skin_init(void)
{
	const char *start = getenv("AXRT_THEME");

	InitSemaphore(&skin_lock);
	if (!getenv("DOPUS_SKIN_SOURCE") || !start || strncmp(start, HOST_ROOT, sizeof(HOST_ROOT) - 1))
		return;
	stccpy(shown, start, sizeof(shown));
	lsprintf(newest, "/%s", shown + sizeof(HOST_ROOT) - 1);
}

// The AmigaDOS path of <file> in the newest skins; FALSE without them
static BOOL skin_path(const char *file, char *path, ULONG size)
{
	int length;

	ObtainSemaphoreShared(&skin_lock);
	length = newest[0] ? snprintf(path, size, HOST_ROOT "%s%s", newest + 1, file) : 0;
	ReleaseSemaphore(&skin_lock);
	return length > 0 && length < (int)size;
}

BOOL linux_skin_colours(char *path, ULONG size)
{
	return skin_path("/" SCROLLBAR_THEME_GTK "/System/Config", path, size);
}

BOOL linux_skin_show(void)
{
	char path[PATH_SIZE];

	DOPUS_ATOMIC_STORE(waiting, FALSE);
	if (!skin_path((environment->env->env_flags & ENVF_LINUX_GTK) ? "/" SCROLLBAR_THEME_GTK : "", path, sizeof(path)) ||
		!strcmp(path, shown) || !ChangeWindowSkin(path))
		return FALSE;
	strcpy(shown, path);
	return TRUE;
}

void linux_skin_poll(void)
{
	const char *source = getenv("DOPUS_SKIN_SOURCE");
	char made[PATH_SIZE];

	if (mimehost_gtk_theme_changed() && newest[0] && source && mimehost_make_skin(source, newest, made, sizeof(made)) &&
		strcmp(made, newest))
	{
		ObtainSemaphore(&skin_lock);
		strcpy(newest, made);
		ReleaseSemaphore(&skin_lock);
		DOPUS_ATOMIC_STORE(waiting, TRUE);
	}
	if (DOPUS_ATOMIC_LOAD(waiting))
		IPC_Command(&main_ipc, MAINCMD_NEW_SKIN, 0, 0, 0, 0);
}

// Closed windows take the skin when display_open() opens them; during the
// start the session task asks again
void linux_skin_change(void)
{
	ULONG toolbar[] = {CONFIG_CHANGE_LIST_TOOLBAR, 0};

	if (!(GUI->flags & GUIF_OPEN) || !(GUI->flags & GUIF_DONE_STARTUP) || !linux_skin_show())
		return;
	lister_look_open();
	if (lister_look_drawn())
		main_handle_reset(toolbar, 0);
	IPC_ListCommand(&GUI->lister_list, LISTER_NEW_SKIN, 0, 0, FALSE);
}
