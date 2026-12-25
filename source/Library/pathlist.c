/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

#include "dopuslib.h"

// Places to look for a path
static const char FAR *const path_places[] =
	{"Workbench", "Initial CLI", "Shell Process", "New_WShell", "Background CLI", 0};

#ifndef __amigaos3__
	#pragma pack(2)
#endif

typedef struct
{
	BPTR next;
	BPTR lock;
} PathListEntry;

#ifndef __amigaos3__
	#pragma pack()
#endif

// A new entry with lock at the end of the path list *head, whose last entry
// is *last; without memory the lock is unlocked
static void pathlist_add(BPTR *head, PathListEntry **last, BPTR lock)
{
	PathListEntry *entry;

	if (!lock)
		return;
	if (!(entry = AllocVec(sizeof(PathListEntry), 0)))
	{
		UnLock(lock);
		return;
	}
	entry->next = 0;
	entry->lock = lock;
	if (*last)
		(*last)->next = MKBADDR(entry);
	else
		*head = MKBADDR(entry);
	*last = entry;
}

static BPTR pathlist_cli(struct Task *task)
{
	struct CommandLineInterface *cli;

	if (!task || task->tc_Node.ln_Type != NT_PROCESS)
		return 0;
	cli = (struct CommandLineInterface *)BADDR(((struct Process *)task)->pr_CLI);
	return cli ? cli->cli_CommandDir : 0;
}

// Only borrow another CLI where Forbid() stops its owner. AxRuntime opens
// a Workbench screen without a Workbench CLI and runs tasks in parallel.
#if !defined(DOPUS_AXRT) && !defined(__AROSEXEC_SMP__)
// Queue DupLock's packet before the owner can queue UnLock on the same
// handler. Both the list entries and the original locks are borrowed.
static ULONG pathlist_send_copies(BPTR list, struct StandardPacket *packets, struct MsgPort *reply)
{
	PathListEntry *path;
	ULONG count = 0;

	for (path = (PathListEntry *)BADDR(list); path; path = (PathListEntry *)BADDR(path->next))
	{
		struct FileLock *lock = (struct FileLock *)BADDR(path->lock);
		struct StandardPacket *packet;

		if (!lock || !lock->fl_Task)
			continue;
		packet = &packets[count++];
		packet->sp_Msg.mn_Node.ln_Name = (char *)&packet->sp_Pkt;
		packet->sp_Msg.mn_Length = sizeof(*packet);
		packet->sp_Pkt.dp_Link = &packet->sp_Msg;
		packet->sp_Pkt.dp_Type = ACTION_COPY_DIR;
		packet->sp_Pkt.dp_Arg1 = (IPTR)path->lock;
		SendPkt(&packet->sp_Pkt, lock->fl_Task, reply);
	}
	return count;
}

static struct StandardPacket *pathlist_request_copies(struct MsgPort *reply, ULONG *count)
{
	struct StandardPacket *packets = 0;
	ULONG capacity = 0;

	*count = 0;
	FOREVER
	{
		BPTR list = 0;
		PathListEntry *path;
		ULONG num = 0;
		short place;

		Forbid();
		for (place = 0; !list && path_places[place]; place++)
			list = pathlist_cli(FindTask(path_places[place]));
		for (path = (PathListEntry *)BADDR(list); path; path = (PathListEntry *)BADDR(path->next))
			num++;
		if (num <= capacity)
		{
			*count = pathlist_send_copies(list, packets, reply);
			Permit();
			return packets;
		}
		Permit();

		// Allocation can wait. Look up and measure the current list again
		// before using any of its entries.
		FreeVec(packets);
		if (num > ~(ULONG)0 / sizeof(*packets) ||
			!(packets = AllocVec(num * sizeof(*packets), MEMF_PUBLIC | MEMF_CLEAR)))
			return 0;
		capacity = num;
	}
}

static BPTR pathlist_from_other_cli(void)
{
	struct MsgPort *reply;
	struct StandardPacket *packets;
	PathListEntry *last = 0;
	BPTR list = 0;
	ULONG num, count;

	if (!(reply = CreateMsgPort()))
		return 0;
	packets = pathlist_request_copies(reply, &count);

	// Each handler may finish independently. Drain replies before using the
	// results in the original search order.
	for (num = 0; num < count; num++)
		while (!GetMsg(reply))
			WaitPort(reply);
	DeleteMsgPort(reply);
	for (num = 0; num < count; num++)
		pathlist_add(&list, &last, (BPTR)packets[num].sp_Pkt.dp_Res1);
	FreeVec(packets);
	return list;
}
#endif

// Get a usable path list
BPTR LIBFUNC L_GetDosPathList(REG(a0, BPTR copy_list))
{
	PathListEntry *last_entry = 0, *path;
	BPTR new_path = 0;
	APTR file;

	// See if path environment variable exists
	if ((file = L_OpenBuf("env:dopus/paths", MODE_OLDFILE, 4096)))
	{
		char buf[300];

		// Read paths from file
		while (L_ReadBufLine(file, buf, sizeof(buf) - 1) > 0)
			pathlist_add(&new_path, &last_entry, Lock(buf, ACCESS_READ));

		// Close file, if we got a path then return it
		L_CloseBuf(file);
		if (new_path)
			return new_path;
	}

	// The caller owns copy_list or holds path_lock for it. Our own CLI
	// also stays valid while DupLock waits for the file system.
	if (!copy_list)
		copy_list = pathlist_cli(FindTask(0));
#if !defined(DOPUS_AXRT) && !defined(__AROSEXEC_SMP__)
	if (!copy_list)
		return pathlist_from_other_cli();
#endif
	for (path = (PathListEntry *)BADDR(copy_list); path; path = (PathListEntry *)BADDR(path->next))
		if (path->lock)
			pathlist_add(&new_path, &last_entry, DupLock(path->lock));

	// Return new path (if we got one)
	return new_path;
}

// Update our path list
void LIBFUNC L_UpdatePathList(REG(a6, struct MyLibrary *libbase))
{
	struct LibData *data;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Get library data
	data = (struct LibData *)libbase->ml_UserData;

	// Lock path list
	L_GetSemaphore(&data->path_lock, SEMF_EXCLUSIVE, 0);

	// Free path list
	L_FreeDosPathList(data->path_list);

	// Get new path list
	data->path_list = L_GetDosPathList(0);

	// Unlock path list
	L_FreeSemaphore(&data->path_lock);

	// Send command to launcher to reset it
	L_IPC_Command(launcher_ipc, IPC_RESET, 0, 0, 0, NO_PORT_IPC);
}

// Update a process path list
void LIBFUNC L_UpdateMyPaths(REG(a6, struct MyLibrary *libbase))
{
	BPTR pathlist;
	struct Process *proc;
	struct LibData *data;
	struct CommandLineInterface *cli;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Get library data
	data = (struct LibData *)libbase->ml_UserData;

	// Get this process
	proc = (struct Process *)FindTask(0);

	// Get CLI structure
	if (!(cli = (struct CommandLineInterface *)BADDR(proc->pr_CLI)))
		return;

	// Lock path list
	L_GetSemaphore(&data->path_lock, SEMF_SHARED, 0);

	// Get path list copy
	pathlist = L_GetDosPathList(data->path_list);

	// Unlock path list
	L_FreeSemaphore(&data->path_lock);

	// Got valid path list?
	if (pathlist)
	{
		// Publish the replacement before UnLock can let another task read our CLI.
		BPTR old_path = cli->cli_CommandDir;
		cli->cli_CommandDir = pathlist;
		L_FreeDosPathList(old_path);
	}
}

// Free a path list
void LIBFUNC L_FreeDosPathList(REG(a0, BPTR list))
{
	PathListEntry *path;

	// Valid list?
	if (!(path = (PathListEntry *)BADDR(list)))
		return;

	// Go through list
	for (; path;)
	{
		PathListEntry *next = (PathListEntry *)BADDR(path->next);

		// Unlock this lock
		UnLock(path->lock);

		// Free this entry
		FreeVec(path);

		// Get next
		path = next;
	}
}

// Copy local environment variables to current process
void LIBFUNC L_CopyLocalEnv(REG(a0, struct Library *DOSBase))
{
	short num;
	struct Process *proc = 0;
	struct LocalVar *var;

	// Go through all possible places
	for (num = 0;; num++)
	{
		// Any variables set?
		if (proc && !(IsListEmpty((struct List *)&proc->pr_LocalVars)))
		{
			// Better forbid for this
			Forbid();

			// Go through variable list
			for (var = (struct LocalVar *)proc->pr_LocalVars.mlh_Head; var->lv_Node.ln_Succ;
				 var = (struct LocalVar *)var->lv_Node.ln_Succ)
			{
				// Is this a variable?
				if (var->lv_Node.ln_Type == LV_VAR)
				{
					// Copy this variable
					SetVar(var->lv_Node.ln_Name, var->lv_Value, var->lv_Len, var->lv_Flags | GVF_LOCAL_ONLY);
				}
			}

			// Enable multitasking
			Permit();
			break;
		}

		// Nowhere else to look?
		if (!path_places[num])
			break;

		// Find next process
		else
			proc = (struct Process *)FindTask(path_places[num]);
	}
}

// Get a copy of the Opus path list
BPTR LIBFUNC L_GetOpusPathList(REG(a6, struct MyLibrary *libbase))
{
	BPTR copy;
	struct LibData *data;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Get library data
	data = (struct LibData *)libbase->ml_UserData;

	// Lock path list
	L_GetSemaphore(&data->path_lock, SEMF_SHARED, 0);

	// Copy it
	copy = L_GetDosPathList(data->path_list);

	// Unlock path list
	L_FreeSemaphore(&data->path_lock);

	return copy;
}
