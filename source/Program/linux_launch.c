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
 * goes to the desktop's program for its type. A Windows program starts with
 * Wine when it is installed. "Run" on a Linux or Windows program does the
 * same instead of LoadSeg(), which only loads AxRT programs. For a file
 * that the desktop has no program for, function_show.c asks as DOpus does
 * about a file it cannot identify. "Open With" offers the applications the
 * Linux desktop has for the file's type (linux_apps_host.c).
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_launch_host.h"
#include "linux_places.h"
#include <dopus/linux_mounts.h>
#include "linux_apps_host.h"
#include "linux_places_host.h"
#include "linux_mode_host.h"
#include "linux_trash.h"

#define LAUNCH_PATH_LEN DOPUS_PATH_SIZE
#define OPENWITH_MAX 32
#define OPENWITH_ALL 256
#define OPENWITH_MORE "More applications..."

// The Linux path of an AmigaDOS name (as NameFromLock() gives it): the Linux
// root is the volume ROOT:, assigns resolve to it; RAM Disk: is a directory
// of the host when the runtime shares it with Linux programs. Each U+F03A of
// the names goes back to ':' (linux_names.h)
static BOOL linux_launch_to_host(const char *name, char *out, LONG len)
{
	size_t dir;

	if (!strnicmp(name, "ROOT:", 5) && strlen(name + 5) + 2 <= (size_t)len)
	{
		out[0] = '/';
		HostNameFromAmiga(strcpy(out + 1, name + 5));
		return TRUE;
	}
	if (!strnicmp(name, "RAM Disk:", 9) && placeshost_ram_dir(out, len) &&
		(dir = strlen(out)) + 1 + strlen(name + 9) < (size_t)len)
	{
		if (name[9])
		{
			lsprintf(out + dir, "/%s", name + 9);
			HostNameFromAmiga(out + dir);
		}
		return TRUE;
	}
	return FALSE;
}

// Host path of what a lock names (NameFromLock())
static BOOL linux_host_path_of_lock(BPTR lock, char *buf, char *out, LONG len)
{
	return NameFromLock(lock, buf, LAUNCH_PATH_LEN) && linux_launch_to_host(buf, out, len);
}

// Host path of an existing object (<dopus/linux_mounts.h>: whole names of
// Linux below a volume or an assign, which NameFromLock() cuts)
BOOL linux_host_path(const char *name, char *out, LONG len)
{
	char *buf;
	BOOL ok;

	if (!(buf = AllocVec(LAUNCH_PATH_LEN, 0)))
		return FALSE;
	ok = linux_mount_object_path(name, buf, LAUNCH_PATH_LEN, out, len, linux_launch_to_host);
	FreeVec(buf);
	return ok;
}

int linux_full_name(BPTR dir, const char *dir_name, const char *name, IPTR position, char *out, LONG size)
{
	char *host, *buf;
	int result = -1;

	if (!name || strlen(name) != MAXFILENAMELENGTH - 1)
		return 0;
	if (!(host = AllocVec(LAUNCH_PATH_LEN * 2, 0)))
		return -1;
	buf = host + LAUNCH_PATH_LEN;

	// The host directory: from its name (whole names, as DOpus keeps them),
	// else from the lock
	if ((dir_name && *dir_name && linux_host_path(dir_name, host, LAUNCH_PATH_LEN)) ||
		(dir && NameFromLock(dir, buf, LAUNCH_PATH_LEN) && linux_host_path(buf, host, LAUNCH_PATH_LEN)))
		result = launchhost_full_name(host, name, position, out, size);

	FreeVec(host);
	return result;
}

int linux_whole_path(char *path, LONG size)
{
	char *colon = strchr(path, ':'), *host, *buf, *out, *full, *comp;
	BOOL ok = FALSE, slash;
	BPTR root;

	if (!colon || !linux_mount_cut_component(colon + 1))
		return 0;
	if (!(host = AllocVec(LAUNCH_PATH_LEN * 4, 0)))
		return -1;
	buf = host + LAUNCH_PATH_LEN;
	out = buf + LAUNCH_PATH_LEN;
	full = out + LAUNCH_PATH_LEN;

	// The host directory of the volume or assign
	stccpy(out, path, colon - path + 2);
	if ((root = Lock(out, ACCESS_READ)))
	{
		ok = linux_host_path_of_lock(root, buf, host, LAUNCH_PATH_LEN);
		UnLock(root);
	}

	// Name by name: one of 107 characters as its longer entry on the host;
	// host gets the names of Linux (linux_names.h), out those of AmigaDOS
	slash = (colon[1] && path[strlen(path) - 1] == '/');
	for (comp = colon + 1; ok && *comp;)
	{
		size_t n = strcspn(comp, "/");
		char *name = full;

		if (n == 0)
		{
			ok = FALSE;
			break;
		}
		stccpy(full, comp, n + 1);
		if (n == MAXFILENAMELENGTH - 1)
		{
			int match = launchhost_full_name(host, full, 0, buf, LAUNCH_PATH_LEN);

			if (match < 0)
			{
				ok = FALSE;
				break;
			}
			if (match > 0)
				name = buf;
		}
		if (strlen(host) + strlen(name) + 2 > LAUNCH_PATH_LEN || strlen(out) + strlen(name) + 2 > LAUNCH_PATH_LEN)
			ok = FALSE;
		else
		{
			if (host[strlen(host) - 1] != '/')
				strcat(host, "/");
			HostNameFromAmiga(strcpy(host + strlen(host), name));
			if (out[strlen(out) - 1] != ':')
				strcat(out, "/");
			strcat(out, name);
		}
		comp += n;
		if (*comp)
			comp++;
	}
	if (ok && slash)
	{
		if (strlen(out) + 2 > LAUNCH_PATH_LEN)
			ok = FALSE;
		else
			strcat(out, "/");
	}

	if (ok && strlen(out) < (size_t)size)
	{
		int changed = strcmp(out, path) != 0;

		strcpy(path, out);
		FreeVec(host);
		return changed;
	}

	FreeVec(host);
	return -1;
}

BOOL linux_existing_directory(const char *name)
{
	char *path = AllocVec(LAUNCH_PATH_LEN, 0);
	BOOL exists = path && linux_host_path(name, path, LAUNCH_PATH_LEN) && launchhost_directory_exists(path);

	FreeVec(path);
	return exists;
}
// Host path of a DOpus name: the host path of its drawer and its own name.
// A lock follows a soft link to its target, so the name of a link stays the
// link (rm on it removes the link), and a name that does not exist (yet) has
// one too. A name that ends with "/" keeps it; a volume or an assign alone
// is its host directory. No requester for a volume that is not there
BOOL linux_host_name(const char *name, char *out, LONG len)
{
	struct Process *proc = (struct Process *)FindTask(0);
	APTR window = proc->pr_WindowPtr;
	char *buf, *leaf;
	LONG n;
	BOOL ok, slash;

	if (!*name || !(buf = AllocVec(LAUNCH_PATH_LEN, 0)))
		return FALSE;
	stccpy(buf, name, LAUNCH_PATH_LEN);
	n = strlen(buf);
	slash = (n > 1 && buf[n - 1] == '/');
	if (slash)
		buf[--n] = 0;
	proc->pr_WindowPtr = (APTR)-1;
	leaf = (char *)FilePart(buf);
	if (leaf > buf && *leaf)
	{
		char keep = *leaf;

		*leaf = 0;
		ok = linux_host_path(buf, out, len);
		*leaf = keep;
		if (ok && strlen(out) + strlen(leaf) + 2 < (size_t)len)
		{
			if (out[strlen(out) - 1] != '/')
				strcat(out, "/");
			HostNameFromAmiga(strcpy(out + strlen(out), leaf));
		}
		else
			ok = FALSE;
	}
	else
		ok = linux_host_path(buf, out, len);
	proc->pr_WindowPtr = window;
	if (ok && slash && out[strlen(out) - 1] != '/' && strlen(out) + 2 < (size_t)len)
		strcat(out, "/");
	FreeVec(buf);
	return ok;
}

BOOL linux_set_mode(const char *name, UWORD mode)
{
	char *host = AllocVec(LAUNCH_PATH_LEN, 0);
	LONG error = ERROR_NO_FREE_STORE;
	int err;

	if (host)
	{
		if (!linux_host_name(name, host, LAUNCH_PATH_LEN))
			error = ERROR_OBJECT_NOT_FOUND;
		else if ((err = modehost_set(host, mode)))
			error = linux_host_error(err) ? linux_host_error(err) : ERROR_NOT_IMPLEMENTED;
		else
			error = 0;
		FreeVec(host);
	}
	SetIoErr(error);
	return !error;
}

#define SHELL_NESTING 32

// Where a command line of the shell is at its end: outside quotes (0), in
// '...' or in "...". A command substitution, $(...) or `...`, starts outside
// quotes again, also within "..."; so does a subshell within one, (...).
// Deeper nesting than SHELL_NESTING counts as outside quotes, where a name
// gets '...' and stays one word in any context but "..."
static short linux_shell_context(const char *line)
{
	char outer[SHELL_NESTING], close[SHELL_NESTING];
	short context = 0, depth = 0, lost = 0;

	for (; *line; line++)
	{
		if (context == '\'')
		{
			if (*line == '\'')
				context = 0;
		}
		else if (*line == '\\' && line[1])
			line++;
		else if ((*line == '$' && line[1] == '(') || *line == '`' || (context == 0 && *line == '('))
		{
			// the end of a `...` that is open
			if (*line == '`' && context == 0 && depth && close[depth - 1] == '`')
			{
				context = outer[--depth];
				continue;
			}
			if (depth < SHELL_NESTING)
			{
				outer[depth] = (char)context;
				close[depth++] = (*line == '`') ? '`' : ')';
			}
			else
				lost++;
			if (*line == '$')
				line++;
			context = 0;
		}
		else if (context == 0 && *line == ')' && (lost || (depth && close[depth - 1] == ')')))
		{
			if (lost)
				lost--;
			else
				context = outer[--depth];
		}
		else if (context == '"')
		{
			if (*line == '"')
				context = 0;
		}
		else if (*line == '\'' || *line == '"')
			context = *line;
	}
	return (lost) ? 0 : context;
}

int linux_shell_quote(char *buf, int max, const char *text, short *start, BOOL *closed)
{
	short context = linux_shell_context(buf);
	const char *p;
	int o, begin;

	begin = o = strlen(buf);
	if (context == 0)
	{
		if (o >= max)
			goto full;
		buf[o++] = '\'';
	}
	*start = o;
	for (p = text; *p; p++)
	{
		if (context == '"' ? (*p == '"' || *p == '\\' || *p == '$' || *p == '`') : (*p == '\''))
		{
			// "\x" in "..."; in '...' a ' closes, \' adds it, ' opens again
			if (context == '"')
			{
				if (o + 2 > max)
					goto full;
				buf[o++] = '\\';
			}
			else
			{
				if (o + 4 > max)
					goto full;
				buf[o++] = '\'';
				buf[o++] = '\\';
				buf[o++] = '\'';
			}
		}
		if (o + 1 > max)
			goto full;
		buf[o++] = *p;
	}
	*closed = (context == 0);
	if (context == 0)
	{
		if (o + 1 > max)
			goto full;
		buf[o++] = '\'';
	}
	buf[o] = 0;
	return o - begin;

full:
	buf[begin] = 0;
	return -1;
}

int linux_shell_add(char *buf, int max, const char *path, const char *name, BOOL slash, short *start, BOOL *closed)
{
	char *dopus, *host;
	const char *text;
	int n, added;

	if (!(dopus = AllocVec(LAUNCH_PATH_LEN * 2, MEMF_CLEAR)))
		return -2;
	host = dopus + LAUNCH_PATH_LEN;

	// The DOpus name
	if (path)
		stccpy(dopus, path, LAUNCH_PATH_LEN);
	if (name && strlen(dopus) + strlen(name) + 2 < LAUNCH_PATH_LEN)
		strcat(dopus, name);
	n = strlen(dopus);
	if (slash && n && dopus[n - 1] != '/' && dopus[n - 1] != ':')
		strcpy(dopus + n, "/");

	// With a drawer or a volume: the host path; a name alone stays relative
	// (its Linux name), with "./" before a "-" that would make it an option.
	// Nothing (an empty path) is no name: a lock on "" is the current directory
	if (!*dopus)
	{
		FreeVec(dopus);
		return -2;
	}
	if (path || strchr(dopus, ':'))
	{
		if (!linux_host_name(dopus, host, LAUNCH_PATH_LEN))
		{
			FreeVec(dopus);
			return -2;
		}
		text = host;
	}
	else
	{
		if (strlen(dopus) + 3 > LAUNCH_PATH_LEN)
		{
			FreeVec(dopus);
			return -1;
		}
		lsprintf(host, dopus[0] == '-' ? "./%s" : "%s", dopus);
		HostNameFromAmiga(host);
		text = host;
	}
	added = linux_shell_quote(buf, max, text, start, closed);
	FreeVec(dopus);
	return added;
}

// Drawer of a host path ("/" for a file in the root)
static void host_drawer(const char *path, char *dir)
{
	char *slash;

	strcpy(dir, path);
	if ((slash = strrchr(dir, '/')))
		slash[(slash == dir) ? 1 : 0] = 0;
}

enum LinuxLaunchMode { LINUX_LAUNCH_RUN, LINUX_LAUNCH_OPEN, LINUX_LAUNCH_VIDEO };

// Starts a Linux program (a Windows program with Wine) in the drawer of the
// file, or xdg-open on it
static short linux_launch(const char *name, enum LinuxLaunchMode mode)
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

		// A Windows program runs with Wine when it is installed; without
		// Wine it stays a document for the desktop
		if (kind == LAUNCH_WINDOWS && (mode == LINUX_LAUNCH_VIDEO || !launchhost_has_program("wine")))
			kind = LAUNCH_DOCUMENT;
		if (kind == LAUNCH_WINDOWS)
		{
			argv[0] = "wine";
			argv[1] = path;
			argv[2] = 0;
			if (launchhost_spawn(dir, argv) == 0)
				ret = LINUX_OPEN_STARTED;
		}
		else if (kind == LAUNCH_NATIVE && mode != LINUX_LAUNCH_VIDEO)
		{
			argv[0] = path;
			argv[1] = 0;
			if (launchhost_spawn(dir, argv) == 0)
				ret = LINUX_OPEN_STARTED;
		}

		// xdg-open fails quietly when the desktop has no program for the
		// type; the caller asks what to do then
		else if (kind == LAUNCH_DOCUMENT && mode != LINUX_LAUNCH_RUN &&
				 (mode == LINUX_LAUNCH_OPEN || appshost_is_video(path)))
		{
			if (mode == LINUX_LAUNCH_VIDEO)
				ret = LINUX_OPEN_UNKNOWN;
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
	return linux_launch(name, LINUX_LAUNCH_OPEN);
}

short linux_open_video(const char *name)
{
	return linux_launch(name, LINUX_LAUNCH_VIDEO);
}

BOOL linux_run_native(const char *name)
{
	return linux_launch(name, LINUX_LAUNCH_RUN) == LINUX_OPEN_STARTED;
}

// A directory rename updates the expanded path. A cache hit can leave
// a component cut to the size of a FileInfoBlock, so also use the full
// Linux path saved by read_dir.
const char *linux_buffer_dir(const DirBuffer *buffer, char *root)
{
	BOOL expanded;

	if (buffer->buf_CustomHandler[0] || (buffer->more_flags & DWF_TRASH))
		return "";
	strcpy(root, buffer->buf_ExpandedPath);
	expanded = linux_host_of_root(root);
	if (expanded && !linux_mount_cut_component(root))
		return root;
	if (buffer->buf_HostDir && buffer->buf_HostDir[0] == '/')
		return buffer->buf_HostDir;
	return expanded ? root : "";
}

// Results of linux_lister_dir()
#define LISTER_DIR_NONE 0	  // no such lister: the home directory serves
#define LISTER_DIR_HOST 1	  // dir is its directory on the host
#define LISTER_DIR_NO_HOST 2  // it shows something without a host path

// Host directory of the source (flag LISTERF_SOURCE) or destination lister,
// also of one that a function keeps busy
static short linux_lister_dir(ULONG flag, char *dir, LONG len)
{
	char *path;
	Lister *lister, *found = 0;
	IPCData *ipc;
	short result = LISTER_DIR_NONE;

	dir[0] = 0;
	if (!(path = AllocVec(LAUNCH_PATH_LEN, MEMF_CLEAR)))
		return LISTER_DIR_NO_HOST;

	// The lister may close meanwhile: take its path while it is listed
	lock_listlock(&GUI->lister_list, FALSE);
	if (!(found = lister_default(flag, 0)))
	{
		for (ipc = (IPCData *)GUI->lister_list.list.lh_Head; ipc->node.mln_Succ && !found;
			 ipc = (IPCData *)ipc->node.mln_Succ)
		{
			lister = IPCDATA(ipc);
			if (lister->flags & flag && !lister_dual_is_side(lister))
				found = lister;
		}
	}
	if (found)
	{
		result = LISTER_DIR_NO_HOST;
		if (found->cur_buffer && found->cur_buffer->buf_Path[0] && !found->cur_buffer->buf_CustomHandler[0])
			stccpy(path, found->cur_buffer->buf_Path, LAUNCH_PATH_LEN);
	}
	unlock_listlock(&GUI->lister_list);

	if (path[0] && linux_host_path(path, dir, len))
		result = LISTER_DIR_HOST;
	FreeVec(path);
	return result;
}

// Variables of a command line: DOPUS_SOURCE and DOPUS_DEST, the host
// directories of the source and the destination ("" without one). vars
// gets the list, ending with 0; buf holds the texts (2 * LAUNCH_PATH_LEN + 32)
void linux_command_vars(char **vars, char *buf, const char *source, const char *dest)
{
	vars[0] = buf;
	lsprintf(vars[0], "DOPUS_SOURCE=%s", source);
	vars[1] = vars[0] + strlen(vars[0]) + 1;
	lsprintf(vars[1], "DOPUS_DEST=%s", dest);
	vars[2] = 0;
}

void linux_terminal_setting(char *program, LONG len, BOOL *keep_open)
{
	stccpy(program, environment->env->output_device, len);
	*keep_open = !(environment->env->env_flags & ENVF_TERMINAL_CLOSE);
}

BOOL linux_execute(const char *command, BOOL terminal)
{
	char *dir, *dest, *buf, *vars[3], program[80];
	BOOL keep_open;
	int err = 1;

	if (!(dir = AllocVec(LAUNCH_PATH_LEN * 4 + 32, MEMF_CLEAR)))
		return FALSE;
	dest = dir + LAUNCH_PATH_LEN;
	buf = dest + LAUNCH_PATH_LEN;
	linux_terminal_setting(program, sizeof(program), &keep_open);

	// A source lister that shows no host directory (a RAM Disk: in memory,
	// an FTP site) runs nothing: the command must not run elsewhere
	if (linux_lister_dir(LISTERF_SOURCE, dir, LAUNCH_PATH_LEN) != LISTER_DIR_NO_HOST)
	{
		if (linux_lister_dir(LISTERF_DEST, dest, LAUNCH_PATH_LEN) != LISTER_DIR_HOST)
			dest[0] = 0;
		linux_command_vars(vars, buf, dir, dest);
		err = (terminal) ? launchhost_terminal(program, dir, command, 0, vars, keep_open)
						 : launchhost_shell(dir, command, 0, vars);
	}
	FreeVec(dir);
	if (err)
		DisplayBeep(GUI->screen_pointer);
	return (BOOL)(err == 0);
}

// Eject of a medium on the desktop: gio mount -e on its directory of the
// Linux file system (the desktop's way: unmount, then eject the drive)
static BOOL linux_eject_path(const char *device_name, char *path)
{
	return linux_host_path(device_name, path, LAUNCH_PATH_LEN) && places_media_dir(path);
}

BOOL linux_eject_available(const char *device_name)
{
	char path[LAUNCH_PATH_LEN];

	return linux_eject_path(device_name, path);
}

BOOL linux_eject(const char *device_name)
{
	char *path;
	BOOL ok = FALSE;

	if (!(path = AllocVec(LAUNCH_PATH_LEN, MEMF_CLEAR)))
		return FALSE;
	if (linux_eject_path(device_name, path))
	{
		char *argv[] = {"gio", "mount", "-e", path, 0};

		ok = (launchhost_spawn(0, argv) == 0);
	}
	FreeVec(path);
	return ok;
}

// A program of the desktop did not start: a requester naming it
static void linux_program_failed(const char *what, const char *program, int err)
{
	char msg[200];

	lsprintf(msg,
			 launchhost_missing(err) ? "%s (%s) is not installed." : "%s (%s) did not start.",
			 (IPTR)what,
			 (IPTR)program);
	super_request_args(GUI->window, msg, SRF_MOUSE_POS, (IPTR)GetString(&locale, MSG_OKAY), 0);
}

BOOL linux_terminal_available(Lister *lister)
{
	DirBuffer *buffer = lister->cur_buffer;
	char root[sizeof(buffer->buf_ExpandedPath)];

	return (buffer->flags & DWF_VALID) && !(buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST)) &&
		   *linux_buffer_dir(buffer, root);
}

BOOL linux_vscode_available(Lister *lister)
{
	return linux_terminal_available(lister) && launchhost_has_program("code");
}

void linux_open_vscode(Lister *lister)
{
	char root[sizeof(lister->cur_buffer->buf_ExpandedPath)], *argv[] = {"code", ".", 0};
	const char *dir = linux_buffer_dir(lister->cur_buffer, root);
	int err;

	if (*dir && (err = launchhost_spawn(dir, argv)))
		linux_program_failed("Visual Studio Code", argv[0], err);
}

BOOL linux_open_page(const char *name)
{
	char *path;
	int err = 1;

	if (!(path = AllocVec(LAUNCH_PATH_LEN, MEMF_CLEAR)))
		return FALSE;
	if (linux_host_path(name, path, LAUNCH_PATH_LEN))
	{
		char *argv[] = {"xdg-open", path, 0};

		if ((err = launchhost_spawn(0, argv)))
			linux_program_failed("The program that opens pages of the desktop", "xdg-open", err);
	}
	else
		DisplayBeep(GUI->screen_pointer);
	FreeVec(path);
	return (BOOL)(err == 0);
}

BOOL linux_print(const char *name)
{
	char *path;
	int err = 1, exit_ok = 0;

	if (!(path = AllocVec(LAUNCH_PATH_LEN, MEMF_CLEAR)))
		return FALSE;
	if (linux_host_path(name, path, LAUNCH_PATH_LEN))
	{
		char *argv[] = {"lp", "--", path, 0};

		if ((err = launchhost_spawn_wait(0, argv, &exit_ok)))
			linux_program_failed("The printing program of the desktop", "lp", err);
		else if (!exit_ok)
			super_request_args(GUI->window,
							   "The printing program (lp) could not submit the print job.",
							   SRF_MOUSE_POS,
							   (IPTR)GetString(&locale, MSG_OKAY),
							   0);
	}
	else
		DisplayBeep(GUI->screen_pointer);
	FreeVec(path);
	return (BOOL)(err == 0 && exit_ok);
}

short linux_disks(BOOL format, const char *device_name)
{
	char *path, *dev, *point;
	char *argv[5];
	short n = 0;
	int err;

	if (!(path = AllocVec(LAUNCH_PATH_LEN * 3, MEMF_CLEAR)))
		return 0;
	dev = path + LAUNCH_PATH_LEN;
	point = dev + LAUNCH_PATH_LEN;

	argv[n++] = "gnome-disks";
	if (device_name && linux_host_path(device_name, path, LAUNCH_PATH_LEN) && places_media_dir(path))
	{
		size_t len = strlen(path);

		while (len > 1 && path[len - 1] == '/')
			path[--len] = 0;
		// A directory under /mnt can still be on the system disk.
		if (linux_mount_of(path, dev, LAUNCH_PATH_LEN, 0, 0, point, LAUNCH_PATH_LEN) && strcmp(path, point) == 0 &&
			!strncmp(dev, "/dev/", 5))
		{
			argv[n++] = "--block-device";
			argv[n++] = dev;
			if (format)
				argv[n++] = "--format-device";
		}
	}
	argv[n] = 0;

	if ((err = launchhost_spawn(0, argv)))
		linux_program_failed("The disk program of the desktop", "gnome-disks", err);
	FreeVec(path);
	return (short)(err == 0);
}

// The terminal in the directory dir, 0 for that of the source lister
static BOOL start_terminal(const char *dir)
{
	char *source, *dest, *buf, *vars[3], program[80];
	BOOL keep_open;
	int err;

	if (!(source = AllocVec(LAUNCH_PATH_LEN * 4 + 32, MEMF_CLEAR)))
		return FALSE;
	dest = source + LAUNCH_PATH_LEN;
	buf = dest + LAUNCH_PATH_LEN;
	linux_terminal_setting(program, sizeof(program), &keep_open);

	// The variables of the listers as with linux_execute(); the terminal
	// starts in the directory of the source lister, in the home directory
	// when there is none or it shows no host directory (an FTP site)
	if (linux_lister_dir(LISTERF_SOURCE, source, LAUNCH_PATH_LEN) != LISTER_DIR_HOST)
		source[0] = 0;
	if (linux_lister_dir(LISTERF_DEST, dest, LAUNCH_PATH_LEN) != LISTER_DIR_HOST)
		dest[0] = 0;
	linux_command_vars(vars, buf, source, dest);
	if (!dir)
		dir = source[0] ? source : 0;
	err = launchhost_terminal(program, dir, 0, 0, vars, keep_open);
	FreeVec(source);
	if (err)
		DisplayBeep(GUI->screen_pointer);
	return (BOOL)(err == 0);
}

BOOL linux_new_shell(void)
{
	return start_terminal(0);
}

void linux_open_terminal(Lister *lister)
{
	char root[sizeof(lister->cur_buffer->buf_ExpandedPath)];
	const char *dir = linux_buffer_dir(lister->cur_buffer, root);

	if (*dir)
		start_terminal(dir);
}

// Frees a list of arguments of linux_entry_args()
static void linux_free_args(char **args)
{
	char **a;

	if (!args)
		return;
	for (a = args; *a; a++)
		FreeVec(*a);
	FreeVec(args);
}

// The selected entries of the function as arguments of a command line that
// runs in the source directory: their names there, "./" before a name that
// starts with "-" (no option), the host path of a device. A list ending
// with 0 (empty without entries); relative is set when a name needs the
// source directory. 0 when out of memory or a device has no host path:
// then the command must not run with part of the files
static char **linux_entry_args(FunctionHandle *handle, BOOL *relative)
{
	FunctionEntry *entry;
	char **args, *arg;
	int count = 0, max = 16;
	BOOL failed = FALSE;

	*relative = FALSE;
	if (!(args = AllocVec(sizeof(char *) * (max + 1), MEMF_CLEAR)))
		return 0;
	while (!failed && (entry = function_get_entry(handle)))
	{
		if (count == max)
		{
			char **more;

			if (!(more = AllocVec(sizeof(char *) * (max * 2 + 1), MEMF_CLEAR)))
				failed = TRUE;
			else
			{
				CopyMem(args, more, sizeof(char *) * count);
				FreeVec(args);
				args = more;
				max *= 2;
			}
		}
		if (failed)
			arg = 0;
		else if (entry->type == ENTRY_DEVICE)
		{
			if ((arg = AllocVec(LAUNCH_PATH_LEN, 0)) && !linux_host_path(entry->name, arg, LAUNCH_PATH_LEN))
			{
				FreeVec(arg);
				arg = 0;
			}
		}
		else if ((arg = AllocVec(strlen(entry->name) + 3, 0)))
		{
			lsprintf(arg, "%s%s", (entry->name[0] == '-') ? "./" : "", entry->name);
			*relative = TRUE;
		}
		if (!arg)
			failed = TRUE;
		else
			args[count++] = arg;
		function_end_entry(handle, entry, !failed);
	}
	if (failed)
	{
		linux_free_args(args);
		return 0;
	}
	return args;
}

// Linux internal command: [TERMINAL] <command line of the Linux shell>. It
// runs in the source directory, in the background, or with TERMINAL in a
// terminal that shows its output. The selected entries are the arguments of
// the command line, "$@" (or $1, $2 ...), and the host directories of the
// source and the destination are in $DOPUS_SOURCE and $DOPUS_DEST: no file
// or directory name reaches the shell as text, whatever characters it has.
// The line goes to the shell as DOpus gives it in args, with its codes
// replaced: names and host paths quoted for the shell, as in an AmigaDOS
// instruction (function_build_instruction()); the ReadArgs arguments keep
// them
DOPUS_FUNC(function_linux)
{
	char *text = args, *dir, *dest, *buf, *vars[3], **files, program[80];
	BOOL terminal = FALSE, relative, keep_open;
	int err = 1;

	// TERMINAL/S comes before the command line, as with ReadArgs
	while (*text == ' ')
		text++;
	if (!strnicmp(text, "TERMINAL", 8) && (text[8] == ' ' || !text[8]))
	{
		terminal = TRUE;
		for (text += 8; *text == ' '; text++)
			;
	}
	if (!*text && !terminal)
		return 1;

	if (!(dir = AllocVec(LAUNCH_PATH_LEN * 4 + 32, MEMF_CLEAR)))
		return 0;
	dest = dir + LAUNCH_PATH_LEN;
	buf = dest + LAUNCH_PATH_LEN;

	// A source that shows no host directory runs nothing (checked before
	// the entries, which stay selected then); without a source (a device
	// list) only devices, whose host paths are absolute, can be arguments
	if (!handle->source_path[0] || linux_host_path(handle->source_path, dir, LAUNCH_PATH_LEN))
	{
		if (!handle->dest_path[0] || !linux_host_path(handle->dest_path, dest, LAUNCH_PATH_LEN))
			dest[0] = 0;
		if ((files = linux_entry_args(handle, &relative)))
		{
			if (!relative || dir[0])
			{
				linux_command_vars(vars, buf, dir, dest);
				linux_terminal_setting(program, sizeof(program), &keep_open);
				err = (terminal) ? launchhost_terminal(program, dir, text, files, vars, keep_open)
								 : launchhost_shell(dir, text, files, vars);
			}
			linux_free_args(files);
		}
	}
	FreeVec(dir);
	if (err)
		DisplayBeep(GUI->screen_pointer);
	return 1;
}

// Checksum internal command: the MD5, SHA-1, SHA-256 and SHA-512 sums of the
// selected files in the Checksums window of dopus-dialog (--checksum), which
// runs in the source directory and reads the files there by their names
DOPUS_FUNC(function_checksum)
{
	char *dir, *helper, **files, **argv;
	BOOL relative;
	int count, err = 1, i;

	if (!(dir = AllocVec(LAUNCH_PATH_LEN * 2, MEMF_CLEAR)))
		return 0;
	helper = dir + LAUNCH_PATH_LEN;
	if (handle->source_path[0] && linux_host_path(handle->source_path, dir, LAUNCH_PATH_LEN) &&
		linux_host_path("DOpus5:dopus-dialog", helper, LAUNCH_PATH_LEN) &&
		(files = linux_entry_args(handle, &relative)))
	{
		for (count = 0; files[count]; count++)
			;
		if (count && (argv = AllocVec(sizeof(char *) * (count + 3), MEMF_CLEAR)))
		{
			argv[0] = helper;
			argv[1] = "--checksum";
			for (i = 0; i < count; i++)
				argv[i + 2] = files[i];
			err = launchhost_spawn_helper(dir, argv);
			FreeVec(argv);
		}
		linux_free_args(files);
	}
	FreeVec(dir);
	if (err)
		DisplayBeep(GUI->screen_pointer);
	return 1;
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
	else if (linux_root_path(history, LAUNCH_PATH_LEN, app->desktop))
	{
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
