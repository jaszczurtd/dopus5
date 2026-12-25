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

// The name of every notify message. PutMsg() sets ln_Type to NT_MESSAGE, so
// a queued notify message is known by its name.
static char notify_msg_name[] = "DOpus notify";

// The mask can change after delivery and two requests may even have the same
// user data. Keep the request pointer after the variable-length payload. The
// tail can be unaligned, so copy the pointer in and out.
static BOOL notify_for_request(struct Message *msg, NotifyNode *node)
{
	NotifyNode *owner;

	if (msg->mn_Node.ln_Name != notify_msg_name || msg->mn_Length < sizeof(DOpusNotify) + sizeof(owner))
		return FALSE;
	CopyMem((UBYTE *)msg + msg->mn_Length - sizeof(owner), &owner, sizeof(owner));
	return owner == node;
}

// Add a notify request
APTR LIBFUNC L_AddNotifyRequest(REG(d0, ULONG type),
								REG(d1, ULONG userdata),
								REG(a0, struct MsgPort *port),
								REG(a6, struct MyLibrary *libbase))
{
	NotifyNode *node;
	struct LibData *data;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Allocate a new node
	if (!(node = AllocVec(sizeof(NotifyNode), MEMF_CLEAR)))
		return 0;

	// Fill in node
	node->port = port;
	node->userdata = userdata;
	node->type = type;

	// Get data pointer
	data = (struct LibData *)libbase->ml_UserData;

	// Lock notify list
	ObtainSemaphore(&data->notify_lock);

	// Add to list
	AddTail((struct List *)&data->notify_list, (struct Node *)node);

	// Unlock notify list
	ReleaseSemaphore(&data->notify_lock);
	return node;
}

// Remove a notify request
void LIBFUNC L_RemoveNotifyRequest(REG(a0, NotifyNode *node), REG(a6, struct MyLibrary *libbase))
{
	struct Message *msg;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Valid node?
	if (!node)
		return;

	// Lock notify list
	L_GetSemaphore(&((struct LibData *)libbase->ml_UserData)->notify_lock, SEMF_EXCLUSIVE, 0);

	// Remove node
	Remove((struct Node *)node);

	// Forbid to examine port
	Forbid();

	// Go through messages in port
	for (msg = (struct Message *)node->port->mp_MsgList.lh_Head; msg->mn_Node.ln_Succ;)
	{
		struct Message *next = (struct Message *)msg->mn_Node.ln_Succ;

		// Notify message? One with a reply port goes back to its sender,
		// which waits for it or counts it and frees it then
		if (notify_for_request(msg, node))
		{
			Remove((struct Node *)msg);
			L_ReplyFreeMsg(msg);
		}

		// Get next
		msg = next;
	}

	// Enable multitasking
	Permit();

	// Unlock notify list
	L_FreeSemaphore(&((struct LibData *)libbase->ml_UserData)->notify_lock);

	// Free node
	FreeVec(node);
}

// Send a notify message
void LIBFUNC L_SendNotifyMsg(REG(d0, ULONG type),
							 REG(d1, IPTR data),
							 REG(d2, ULONG flags),
							 REG(d3, short wait),
							 REG(a0, char *name),
							 REG(a1, struct FileInfoBlock *fib),
							 REG(a6, struct MyLibrary *libbase))
{
	send_notify_msg(type, data, flags, wait, name, fib, libbase, 0, 0);
}

static DOpusNotify *new_notify_msg(NotifyNode *node,
								   ULONG type,
								   IPTR data,
								   ULONG flags,
								   char *name,
								   struct FileInfoBlock *fib)
{
	DOpusNotify *msg;
	const IPTR fib_mask = __alignof__(struct FileInfoBlock) - 1;
	size_t name_len = name ? strlen(name) : 0;
	size_t size = sizeof(DOpusNotify) + name_len + sizeof(node);

	if (fib)
		size += sizeof(*fib) + fib_mask;
	// mn_Length is a UWORD and locates the private request pointer.
	if (size > 0xffff || !(msg = AllocVec(size, MEMF_CLEAR)))
		return 0;

	msg->dn_Msg.mn_Node.ln_Type = NT_DOPUS_NOTIFY;
	msg->dn_Msg.mn_Node.ln_Name = notify_msg_name;
	msg->dn_Msg.mn_Length = size;
	msg->dn_Type = type;
	msg->dn_Data = data;
	msg->dn_Flags = flags;
	msg->dn_UserData = node->userdata;
	if (name)
		CopyMem(name, msg->dn_Name, name_len + 1);
	if (fib)
	{
		IPTR ptr = (IPTR)(msg->dn_Name + name_len + 1);

		msg->dn_Fib = (struct FileInfoBlock *)((ptr + fib_mask) & ~fib_mask);
		CopyMem(fib, msg->dn_Fib, sizeof(*fib));
	}
	CopyMem(&node, (UBYTE *)msg + size - sizeof(node), sizeof(node));
	return msg;
}

// Send a notify message; without waiting, a non-NULL ack_port receives the
// replies and *ack_count counts the messages sent
void send_notify_msg(ULONG type,
					 IPTR data,
					 ULONG flags,
					 short wait,
					 char *name,
					 struct FileInfoBlock *fib,
					 struct MyLibrary *libbase,
					 struct MsgPort *ack_port,
					 long *ack_count)
{
	NotifyNode *node;
	struct Task *this_task = 0;
	struct MsgPort *reply_port = 0;
	ULONG count = 0;

#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Create a reply port if needed (a real one: a port built on the stack
	// lacks what the system initialises in CreateMsgPort())
	if (wait)
	{
		// Get current task
		this_task = FindTask(0);

		// No port, no waiting
		if (!(reply_port = CreateMsgPort()))
			wait = 0;
	}

	// Lock notify list
	L_GetSemaphore(&((struct LibData *)libbase->ml_UserData)->notify_lock, SEMF_SHARED, 0);

	// Go through notify list
	for (node = (NotifyNode *)((struct LibData *)libbase->ml_UserData)->notify_list.mlh_Head; node->node.mln_Succ;
		 node = (NotifyNode *)node->node.mln_Succ)
	{
		DOpusNotify *msg;

		if (!(DOPUS_ATOMIC_LOAD(node->type) & type))
			continue;
		if (!(msg = new_notify_msg(node, type, data, flags, name, fib)))
			continue;

		if (wait)
		{
			// Never wait for our own port.
			if (node->port->mp_SigTask != this_task)
			{
				msg->dn_Msg.mn_ReplyPort = reply_port;
				++count;
			}
		}
		else if (ack_port && ack_count)
		{
			msg->dn_Msg.mn_ReplyPort = ack_port;
			DOPUS_ATOMIC_ADD(*ack_count, 1);
#ifdef DOPUS_AXRT
			DOPUS_ATOMIC_ADD(((struct LibData *)libbase->ml_UserData)->app_acks_out, 1);
#endif
		}
		DOPUS_PUTMSG(node->port, (struct Message *)msg);
	}

	// Unlock notify list
	L_FreeSemaphore(&((struct LibData *)libbase->ml_UserData)->notify_lock);

	// Wait for replies?
	if (wait && count)
	{
		// While outstanding replies
		while (count > 0)
		{
			DOpusNotify *msg;

			// Get replies
			WaitPort(reply_port);
			while ((msg = (DOpusNotify *)GetMsg(reply_port)))
			{
				// Free message
				FreeVec(msg);

				// Decrement count
				--count;
			}
		}
	}

	if (reply_port)
		DeleteMsgPort(reply_port);
}

// Change notification flags
void LIBFUNC L_SetNotifyRequest(REG(a0, NotifyNode *node),
								REG(d0, ULONG new_flags),
								REG(d1, ULONG mask),
								REG(a6, struct MyLibrary *libbase))
{
#if defined(__amigaos4__) || defined(__AROS__)
	libbase = dopuslibbase_global;
#endif

	// Valid node?
	if (!node)
		return;

	// Set new flag values
	DOPUS_ATOMIC_MERGE(node->type, mask | new_flags, new_flags);
}
