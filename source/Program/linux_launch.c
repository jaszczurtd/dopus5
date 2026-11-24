/*

Directory Opus 5
AxRT (Linux) port: starting Linux programs

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A double-click on a file that no DOpus filetype claims opens it the way a
 * Linux file manager does (linux_launch_host.c): a program or script the
 * user may run starts as a Linux process in the file's drawer, a document
 * goes to the desktop's program for its type. "Run" on a Linux program does
 * the same instead of LoadSeg(), which only loads AxRT programs. For a file
 * that the desktop has no program for, function_show.c asks as DOpus does
 * about a file it cannot identify. "Open With" offers the applications the
 * Linux desktop has for the file's type (linux_apps_host.c).
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_launch_host.h"
#include "linux_apps_host.h"
#include "linux_places_host.h"

#define LAUNCH_PATH_LEN 1024
#define OPENWITH_MAX 32
#define OPENWITH_ALL 256
#define OPENWITH_MORE "More applications..."

BOOL linux_host_path(const char *name, char *out, LONG len)
{
	char *buf;
	BPTR lock;
	BOOL ok = FALSE;

	if (!(buf = AllocVec(LAUNCH_PATH_LEN, 0)))
		return FALSE;

	// The Linux root is the volume ROOT:; assigns resolve to it. RAM Disk: is
	// a directory of the host when the runtime shares it with Linux programs
	if ((lock = Lock((STRPTR)name, ACCESS_READ)))
	{
		if (NameFromLock(lock, buf, LAUNCH_PATH_LEN))
		{
			if (!strnicmp(buf, "ROOT:", 5) && strlen(buf + 5) + 2 <= (size_t)len)
			{
				out[0] = '/';
				strcpy(out + 1, buf + 5);
				ok = TRUE;
			}
			else if (!strnicmp(buf, "RAM Disk:", 9) && placeshost_ram_dir(out, len) &&
					 strlen(out) + 1 + strlen(buf + 9) < (size_t)len)
			{
				if (buf[9])
					lsprintf(out + strlen(out), "/%s", buf + 9);
				ok = TRUE;
			}
		}
		UnLock(lock);
	}

	FreeVec(buf);
	return ok;
}

// Drawer of a host path ("/" for a file in the root)
static void host_drawer(const char *path, char *dir)
{
	char *slash;

	strcpy(dir, path);
	if ((slash = strrchr(dir, '/')))
		slash[(slash == dir) ? 1 : 0] = 0;
}

// Starts a Linux program in the drawer of the file, or xdg-open on it
static short linux_launch(const char *name, BOOL documents)
{
	char *path, *dir;
	char *argv[3];
	int kind;
	short ret = LINUX_OPEN_ELSEWHERE;

	if (!(path = AllocVec(LAUNCH_PATH_LEN * 2, 0)))
		return LINUX_OPEN_ELSEWHERE;
	dir = path + LAUNCH_PATH_LEN;

	if (linux_host_path(name, path, LAUNCH_PATH_LEN))
	{
		host_drawer(path, dir);

		kind = launchhost_kind(path);
		if (kind == LAUNCH_NATIVE)
		{
			argv[0] = path;
			argv[1] = 0;
			if (launchhost_spawn(dir, argv) == 0)
				ret = LINUX_OPEN_STARTED;
		}

		// xdg-open fails quietly when the desktop has no program for the
		// type; the caller asks what to do then
		else if (kind == LAUNCH_DOCUMENT && documents)
		{
			if (!appshost_opens(path))
				ret = LINUX_OPEN_UNKNOWN;
			else
			{
				argv[0] = "xdg-open";
				argv[1] = path;
				argv[2] = 0;
				if (launchhost_spawn(dir, argv) == 0)
					ret = LINUX_OPEN_STARTED;
			}
		}
	}

	FreeVec(path);
	return ret;
}

short linux_open_file(const char *name)
{
	return linux_launch(name, TRUE);
}

BOOL linux_run_native(const char *name)
{
	return linux_launch(name, FALSE) == LINUX_OPEN_STARTED;
}

// Is the entry in the Open With list?
static BOOL linux_open_with_listed(const char *entry)
{
	struct Node *node;
	BOOL found = FALSE;

	lock_listlock(&GUI->open_with_list, 0);
	for (node = GUI->open_with_list.list.lh_Head; node->ln_Succ && !found; node = node->ln_Succ)
		found = !stricmp(node->ln_Name, entry);
	unlock_listlock(&GUI->open_with_list);
	return found;
}

// Starts an application of the list on the file, in its drawer, and keeps it
// in the Open With list (once), as its desktop file
static void linux_open_with_start(const LinuxApp *app, const char *path, char *dir, char *history)
{
	host_drawer(path, dir);
	if (appshost_launch(app->desktop, dir, path) != 0)
		DisplayBeep(GUI->screen_pointer);
	else if (strlen(app->desktop) + 5 < LAUNCH_PATH_LEN)
	{
		lsprintf(history, "ROOT:%s", app->desktop + 1);
		if (!linux_open_with_listed(history))
			add_open_with(history);
	}
}

// A list of applications with extra entries after them, initial selected
// (-1: none); the number chosen, -1 when cancelled or nothing was chosen
static short linux_open_with_choose(struct Window *window,
									const char *title,
									const LinuxApp *apps,
									short count,
									const char *const *extra,
									short nextra,
									short initial)
{
	Att_List *list;
	short num, sel;

	if (!(list = Att_NewList(0)))
		return -1;
	for (num = 0; num < count; num++)
		Att_NewNode(list, (char *)apps[num].name, num, 0);
	for (num = 0; num < nextra; num++)
		Att_NewNode(list, (char *)extra[num], count + num, 0);
	sel = SelectionList(list,
						window,
						GUI->screen_pointer,
						(char *)title,
						initial,
						0,
						0,
						GetString(&locale, MSG_OKAY),
						GetString(&locale, MSG_CANCEL),
						0,
						0);
	Att_RemList(list, 0);
	return (sel >= 0) ? sel : -1;
}

short linux_open_with(struct Window *window, const char *name, const char *title)
{
	char *path, *dir, *history;
	const char *extra[2];
	LinuxApp *apps, *all;
	short count = 0, nall, sel, ret = LINUX_OPENWITH_OTHER;

	path = AllocVec(LAUNCH_PATH_LEN * 3, 0);
	apps = AllocVec(OPENWITH_MAX * sizeof(LinuxApp), 0);
	all = AllocVec(OPENWITH_ALL * sizeof(LinuxApp), 0);
	if (!path || !apps || !all || !linux_host_path(name, path, LAUNCH_PATH_LEN))
		goto done;
	dir = path + LAUNCH_PATH_LEN;
	history = dir + LAUNCH_PATH_LEN;

	// The applications the desktop has for the file's type, the default one
	// first; more of them or another program on request
	if ((count = appshost_for_file(path, apps, OPENWITH_MAX, 0, 0)) > 0)
	{
		extra[0] = OPENWITH_MORE;
		extra[1] = GetString(&locale, MSG_OPEN_WITH_MENU_OTHER);
		sel = linux_open_with_choose(window, title, apps, count, extra, 2, 0);
		if (sel >= 0 && sel < count)
		{
			linux_open_with_start(&apps[sel], path, dir, history);
			ret = LINUX_OPENWITH_DONE;
			goto done;
		}
		if (sel != count)
		{
			ret = (sel == count + 1) ? LINUX_OPENWITH_OTHER : LINUX_OPENWITH_DONE;
			goto done;
		}
	}

	// All the applications that open files, as a Linux file manager offers
	// them when none is meant for the type (or more were asked for); none of
	// them is a default, so none is selected
	if ((nall = appshost_all(all, OPENWITH_ALL, apps, count)) > 0)
	{
		extra[0] = GetString(&locale, MSG_OPEN_WITH_MENU_OTHER);
		sel = linux_open_with_choose(window, title, all, nall, extra, 1, -1);
		if (sel >= 0 && sel < nall)
			linux_open_with_start(&all[sel], path, dir, history);
		ret = (sel == nall) ? LINUX_OPENWITH_OTHER : LINUX_OPENWITH_DONE;
	}

done:
	FreeVec(all);
	FreeVec(apps);
	FreeVec(path);
	return ret;
}

BOOL linux_open_with_app(const char *program, const char *name)
{
	char *prog, *path, *dir, *argv[3];
	size_t len;
	BOOL ok = FALSE;

	if (!(prog = AllocVec(LAUNCH_PATH_LEN * 3, 0)))
		return FALSE;
	path = prog + LAUNCH_PATH_LEN;
	dir = path + LAUNCH_PATH_LEN;

	if (linux_host_path(program, prog, LAUNCH_PATH_LEN) && linux_host_path(name, path, LAUNCH_PATH_LEN))
	{
		host_drawer(path, dir);
		len = strlen(prog);

		// The desktop file of an application, or a Linux program
		if (len > 8 && !strcmp(prog + len - 8, ".desktop"))
			ok = (appshost_launch(prog, dir, path) == 0);
		else if (launchhost_kind(prog) == LAUNCH_NATIVE)
		{
			argv[0] = prog;
			argv[1] = path;
			argv[2] = 0;
			ok = (launchhost_spawn(dir, argv) == 0);
		}
	}

	FreeVec(prog);
	return ok;
}

char *linux_open_with_label(const char *program, APTR memory)
{
	char *path, *label = 0;
	size_t len;

	len = strlen(program);
	if (len <= 8 || strcmp(program + len - 8, ".desktop") || !(path = AllocVec(LAUNCH_PATH_LEN + 128, 0)))
		return 0;
	if (linux_host_path(program, path, LAUNCH_PATH_LEN) && appshost_desktop_name(path, path + LAUNCH_PATH_LEN, 128) &&
		(label = AllocMemH(memory, strlen(path + LAUNCH_PATH_LEN) + 1)))
		strcpy(label, path + LAUNCH_PATH_LEN);
	FreeVec(path);
	return label;
}
