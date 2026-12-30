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
#include "string_hook.h"
#include "clipboard.h"

#ifdef DOPUS_AXRT
	#include <graphics/utf8text.h>

// The text is UTF-8: the cursor keys move over whole characters, and a
// position moved by a page or a word lands on the start of a character
static short string_hook_boundary(const char *text, struct SGWork *work, short pos)
{
	return pos > 0 ? UTF8Start(text, work->StringInfo->NumChars, pos) : pos;
}
#endif

// Room for the text and its end. A secure field has asterisks in the first
// half of its buffer and the real text in the second half
static short string_hook_size(HookData *hook, struct SGWork *work)
{
	return (hook->flags & OBJECTF_SECURE) ? work->StringInfo->MaxChars >> 1 : work->StringInfo->MaxChars;
}

// The text before the key
static char *string_hook_text(HookData *hook, struct SGWork *work)
{
	return (char *)work->PrevBuffer + ((hook->flags & OBJECTF_SECURE) ? work->StringInfo->MaxChars >> 1 : 0);
}

// How much of text goes into size bytes with its end
static short string_hook_fit(const char *text, short size)
{
	size_t length = strlen(text);

	if (size < 1)
		return 0;
	if (length < (size_t)size)
		return length;
#ifdef DOPUS_AXRT
	return UTF8Cut(text, size - 1);
#else
	return size - 1;
#endif
}

// Put another text in the field, with the cursor at its end
static void string_hook_set_text(struct SGWork *work, const char *text)
{
	short length = string_hook_fit(text, work->StringInfo->MaxChars);

	memmove(work->WorkBuffer, text, length);
	work->WorkBuffer[length] = 0;
	work->NumChars = length;
	work->BufferPos = length;
	work->Actions |= SGA_REDISPLAY;
}

// The real text of a secure field has a new length: show it as asterisks
static void string_hook_mask(struct SGWork *work, char *real, short length)
{
	real[length] = 0;
	memset(work->WorkBuffer, '*', length);
	work->WorkBuffer[length] = 0;
	work->NumChars = length;
}

// A key changed the asterisks of a secure field: change the real text in the
// same way. typed bytes at start took the place of what was there
static void string_hook_secure_edit(struct SGWork *work, char *real, short start, short typed)
{
	const char *text = (const char *)work->WorkBuffer + start;
	short length = work->StringInfo->NumChars;
	short end = start + typed + length - work->NumChars;

#ifdef DOPUS_AXRT
	// An asterisk is one byte: whole characters go, and no text comes inside one
	const short first = UTF8Start(real, length, start), last = UTF8Start(real, length, end);

	if (end == start)
		end = first;
	else if (last < end)
		end = last + UTF8Char(real + last, length - last);
	start = first;
#endif

	memmove(real + start + typed, real + end, length - end);
	memcpy(real + start, text, typed);
	string_hook_mask(work, real, start + typed + length - end);
	work->BufferPos = start + typed;
}

// A character that the field does not take
BOOL string_edit_refused(ULONG flags, unsigned char ch)
{
	if (flags & OBJECTF_PATH_FILTER && (ch == '/' || ch == ':'))
		return TRUE;
	return flags & OBJECTF_INTEGER && (ch < '0' || ch > '9') && ch != '-' && ch != '+';
}

// Paste the clipboard, in place of the text or at the cursor. Returns FALSE
// if there is nothing to paste
static BOOL string_hook_paste(HookData *hook, struct SGWork *work, BOOL insert)
{
	ClipData data = {0};
	char *text = string_hook_text(hook, work), *work_text = (char *)work->WorkBuffer;
	short size = string_hook_size(hook, work), head = 0, tail = 0, length;

	// Read more than fits, so that the cut comes between two characters
	data.length = size + 4;
	if (size < 1 || !(data.string = AllocVec(data.length, MEMF_CLEAR)))
		return FALSE;

	L_IPC_Command(launcher_ipc, CLIP_GETSTRING, 0, &data, 0, REPLY_NO_PORT_IPC);
	if (data.result)
	{
		// Strip from the first character that does not belong here
		for (length = 0; data.string[length] && !string_edit_refused(hook->flags, data.string[length]); length++)
			;
		data.string[length] = 0;

		// Keep the old text on both sides of the cursor
		if (insert)
		{
			head = work->StringInfo->BufferPos;
			tail = work->StringInfo->NumChars - head;
		}
		length = string_hook_fit(data.string, size - head - tail);
		memmove(work_text + head + length, text + head, tail);
		memmove(work_text, text, head);
		memcpy(work_text + head, data.string, length);
		work->NumChars = head + length + tail;
		work->BufferPos = head + length;
		work_text[work->NumChars] = 0;
		work->Actions |= SGA_REDISPLAY;

		if (hook->flags & OBJECTF_SECURE)
		{
			memcpy(text, work_text, work->NumChars);
			string_hook_mask(work, text, work->NumChars);
		}
	}

	FreeVec(data.string);
	return data.result != 0;
}

HookData *LIBFUNC L_GetEditHook(REG(d0, ULONG type), REG(d1, ULONG flags), REG(a0, struct TagItem *tags))
{
	HookData *hook;

	// Allocate hook
	if ((hook = AllocVec(sizeof(HookData), MEMF_ANY)))
	{
// Fill out hook
#if defined(__AROS__) || defined(__MORPHOS__)
		hook->hook.h_Entry = (HOOKFUNC)HookEntry;
		hook->hook.h_SubEntry = (HOOKFUNC)string_edit_hook;
#else
		hook->hook.h_Entry = (ULONG(*)())string_edit_hook;
#endif
		hook->type = type;
		hook->flags = flags;

		// Get data from tags
		hook->history = (Att_List *)GetTagData(GTCustom_History, 0, tags);
		hook->change_task = (struct Task *)GetTagData(GTCustom_ChangeSigTask, 0, tags);
		hook->change_bit = GetTagData(GTCustom_ChangeSigBit, 0, tags);
		hook->change_copy = (char *)GetTagData(GTCustom_ChangeCopy, 0, tags);
		hook->change_copy_size = GetTagData(GTCustom_ChangeCopySize, 0, tags);
		hook->change_lock = (struct SignalSemaphore *)GetTagData(GTCustom_ChangeLock, 0, tags);
	}

	return hook;
}

void LIBFUNC L_FreeEditHook(REG(a0, APTR hook))
{
	FreeVec(hook);
}

char *LIBFUNC L_GetSecureString(REG(a0, struct Gadget *gadget))
{
	struct StringInfo *info;
	char *ptr;
	short size;

	// Get StringInfo pointer
	if (!gadget || !(info = (struct StringInfo *)gadget->SpecialInfo))
		return 0;

	// Get pointer to real string
	size = info->MaxChars >> 1;
	ptr = info->Buffer + size;

	// Make sure string is null-terminated, inside its half of the buffer
	if (size > 0)
		ptr[(info->NumChars < size) ? info->NumChars : size - 1] = 0;

	// Return pointer to 'real' string
	return ptr;
}

ULONG ASM string_edit_hook(REG(a0, HookData *hook), REG(a2, struct SGWork *work), REG(a1, ULONG *msg))
{
	ULONG ret = 1;
	short buffer_pos;
	BOOL signal = 0;
#ifdef DOPUS_AXRT
	const char *text = string_hook_text(hook, work);
#endif

	// Cache buffer position
	buffer_pos = work->StringInfo->BufferPos;

	// Key press?
	while (*msg == SGH_KEY)
	{
		// If this is a hotkey field, we grab stuff UNLESS capslock is down or return pressed
		if (hook->flags & OBJECTF_HOTKEY && !(work->IEvent->ie_Qualifier & IEQUALIFIER_CAPSLOCK) &&
			work->IEvent->ie_Code != 0x44)
		{
			// Ignore key up and repeats
			if (!(work->IEvent->ie_Code & IECODE_UP_PREFIX) && !(work->IEvent->ie_Qualifier & IEQUALIFIER_REPEAT))
			{
				// Ignore qualifier keys
				if (work->IEvent->ie_Code != 0x63 && work->IEvent->ie_Code != 0x60 && work->IEvent->ie_Code != 0x64 &&
					work->IEvent->ie_Code != 0x66 && work->IEvent->ie_Code != 0x67 && work->IEvent->ie_Code != 0x65 &&
					work->IEvent->ie_Code != 0x61)
				{
					// Convert string
					L_IPC_Command(launcher_ipc,
								  STRING_CONVERT_KEY,
								  (work->IEvent->ie_Code << 16) | work->IEvent->ie_Qualifier,
								  work->WorkBuffer,
								  0,
								  REPLY_NO_PORT_IPC);

					// Same as last time?
					if (strcmp(work->WorkBuffer, work->PrevBuffer) == 0)
					{
						// Was this backspace or delete?
						if (work->IEvent->ie_Code == 0x41 || work->IEvent->ie_Code == 0x46)
						{
							// Clear buffer
							*work->WorkBuffer = 0;
						}
					}

					// Fix settings
					work->NumChars = strlen(work->WorkBuffer);
					work->BufferPos = strlen(work->WorkBuffer);
					work->Actions |= SGA_REDISPLAY;

					// Set flag to signal
					signal = 1;
					break;
				}
			}

			// Don't use
			work->Actions &= ~SGA_USE;
			break;
		}

		// Hotkey field with capslock?
		if (hook->flags & OBJECTF_HOTKEY)
		{
			char *ptr;

			// Old character position
			ptr = work->WorkBuffer + work->StringInfo->BufferPos;

			// Change to lowercase
			if (*ptr >= 'A' && *ptr <= 'Z')
				*ptr += ('a' - 'A');
		}

		// Uppercase string
		else if (hook->flags & OBJECTF_UPPERCASE)
		{
			char *ptr;

			// Old character position
			ptr = work->WorkBuffer + work->StringInfo->BufferPos;

			// Change to uppercase
			if (*ptr >= 'a' && *ptr <= 'z')
				*ptr -= ('a' - 'A');
		}

		// What happened?
		switch (work->EditOp)
		{
		// Return pressed?
		case EO_ENTER:

			// Shift pressed?
			if (work->IEvent->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
			{
				// Activate previous gadget
				work->Actions &= ~SGA_USE;
				work->Actions |= SGA_END | SGA_PREVACTIVE;
			}

			// Otherwise
			else
			{
				// Deactivate
				work->Actions &= ~SGA_USE;
				work->Actions |= SGA_END;

				// Not read only?
				if (!(hook->flags & OBJECTF_READ_ONLY))
				{
					// Want next gadget?
					if (!(hook->flags & OBJECTF_NO_SELECT_NEXT))
					{
						struct Gadget *gadget;

						// Don't want to wrap around, so see if there are any others
						for (gadget = work->Gadget->NextGadget; gadget; gadget = gadget->NextGadget)
						{
							// Not disabled?
							if (!(DOPUS_ATOMIC_LOAD(gadget->Flags) & GFLG_DISABLED))
							{
								// Tab cycle set?
								if (DOPUS_ATOMIC_LOAD(gadget->Flags) & GFLG_TABCYCLE)
								{
									// Activate next gadget
									work->Actions |= SGA_NEXTACTIVE;
									break;
								}
							}
						}
					}
				}
			}
			break;

		// Clear/undo
		case EO_CLEAR:
		case EO_UNDO:

			// Read-only?
			if (hook->flags & OBJECTF_READ_ONLY)
				work->Actions &= ~SGA_USE;

			// Set flag for signal
			else
				signal = 1;
			break;

		// Real character typed
		case EO_INSERTCHAR:
		case EO_REPLACECHAR:

			// Right-Amiga held down?
			if (work->IEvent->ie_Qualifier & IEQUALIFIER_RCOMMAND)
			{
				// What key was pressed?
				switch (work->Code)
				{
				// Copy to clipboard
				case 'c':
				case 'C': {
					ClipData data;

					// Get string and length
					data.string = string_hook_text(hook, work);
					data.length = work->StringInfo->NumChars;

					// Clip string
					L_IPC_Command(launcher_ipc, CLIP_PUTSTRING, 0, &data, 0, REPLY_NO_PORT_IPC);

					// Don't use
					work->Actions &= ~SGA_USE;
				}
				break;

				// Paste from clipboard
				case 'v':
				case 'V':

					// Don't use if read only
					if (hook->flags & OBJECTF_READ_ONLY)
						work->Actions &= ~SGA_USE;

					// Set flag to signal
					else if (string_hook_paste(hook, work, work->Code == 'V'))
						signal = 1;
					else
					{
						// Don't use
						work->Actions &= ~SGA_USE;
						work->Actions |= SGA_BEEP;
					}
					break;

				// Something else
				default:

					// Read-only?
					if (hook->flags & OBJECTF_READ_ONLY)
						work->Actions &= ~SGA_USE;

					// Set flag to signal
					signal = 1;
					break;
				}
				break;
			}

			// Read-only?
			if (hook->flags & OBJECTF_READ_ONLY && work->Code != 0x1b)
			{
				work->Actions &= ~SGA_USE;
				break;
			}

			// Look at key
			switch (work->Code)
			{
			// Control U or Q (undo)
			case 0x11:
			case 0x15:

				// Copy undo string back
				CopyMem(work->StringInfo->UndoBuffer, work->PrevBuffer, work->StringInfo->MaxChars);

				// Copy to work buffer
				string_hook_set_text(work, (char *)work->PrevBuffer);

				// Set flag to signal
				signal = 1;
				break;

			// Control X (clear)
			case 0x18:

				// Copy to undo buffer
				CopyMem(work->PrevBuffer, work->StringInfo->UndoBuffer, work->StringInfo->MaxChars);

				// Clear work buffer
				*work->WorkBuffer = 0;
				work->NumChars = 0;
				work->BufferPos = 0;
				work->Actions |= SGA_REDISPLAY;

				// Set flag to signal
				signal = 1;
				break;

			// Escape deactivates gadget
			case 0x1b:
				work->Actions &= ~SGA_USE;
				work->Actions |= SGA_END;
				work->Code = 0x45;
				break;

			// Some key
			default:

				// Not a character for this field, or no room in the half of a secure field?
				if (string_edit_refused(hook->flags, work->Code) ||
					(hook->flags & OBJECTF_SECURE && work->NumChars >= string_hook_size(hook, work)))
				{
					// Fail
					work->Actions &= ~SGA_USE;
					work->Actions |= SGA_BEEP;
					break;
				}

				// Hiding string?
				if (hook->flags & OBJECTF_SECURE)
					string_hook_secure_edit(work,
											string_hook_text(hook, work),
											work->StringInfo->BufferPos,
											work->BufferPos - work->StringInfo->BufferPos);

				// Set flag for signal
				signal = 1;
				break;
			}
			break;

		// Character deleted backwards or forwards
		case EO_DELBACKWARD:
		case EO_DELFORWARD:

			// Read-only?
			if (hook->flags & OBJECTF_READ_ONLY)
			{
				work->Actions &= ~SGA_USE;
				break;
			}

			// Perform delete in real string
			if (hook->flags & OBJECTF_SECURE)
				string_hook_secure_edit(work, string_hook_text(hook, work), work->BufferPos, 0);

			// Set flag for signal
			signal = 1;
			break;

		// Raw key press
		default:

			// Handle cursor keys
			switch (work->IEvent->ie_Code)
			{
			// Left
			case CURSORLEFT:

				// Not at start of line?
				if (buffer_pos > 0)
				{
					// Control = page left
					if (work->IEvent->ie_Qualifier & IEQUALIFIER_CONTROL)
					{
						if (buffer_pos == work->StringInfo->NumChars &&
							work->StringInfo->NumChars > work->StringInfo->DispCount)
							buffer_pos -= work->StringInfo->DispCount - 1;
						else if (buffer_pos == work->StringInfo->DispPos)
							buffer_pos -= work->StringInfo->DispCount;
						else
							buffer_pos = work->StringInfo->DispPos;
					}

					// Alt = word left
					else if (work->IEvent->ie_Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
					{
						short a;

						// Find next word break
						for (a = buffer_pos - 2; a >= 0; a--)
							if (work->PrevBuffer[a] == ' ')
								break;

						// Store new position
						buffer_pos = a + 1;
					}

					// Shift = full left
					else if (work->IEvent->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
						buffer_pos = 0;

					// Normal one character left
					else
#ifdef DOPUS_AXRT
						buffer_pos = UTF8Previous(text, buffer_pos);
					buffer_pos = string_hook_boundary(text, work, buffer_pos);
#else
						--buffer_pos;
#endif

					// Store new buffer position
					if (buffer_pos < 0)
						work->BufferPos = 0;
					else
						work->BufferPos = buffer_pos;
				}
				break;

			// Right
			case CURSORRIGHT:

				// Not at end of line?
				if (buffer_pos < work->StringInfo->NumChars)
				{
					// Control = page right
					if (work->IEvent->ie_Qualifier & IEQUALIFIER_CONTROL)
					{
						if (work->StringInfo->NumChars <= work->StringInfo->DispCount)
							buffer_pos = work->StringInfo->NumChars;
						else if (buffer_pos == work->StringInfo->DispPos + work->StringInfo->DispCount - 1)
							buffer_pos += work->StringInfo->DispCount;
						else
							buffer_pos = work->StringInfo->DispPos + work->StringInfo->DispCount - 1;
					}

					// Alt = word right
					else if (work->IEvent->ie_Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
					{
						short a, flag = 0;

						// Find next word break
						for (a = buffer_pos; a < work->StringInfo->NumChars; a++)
							if (work->PrevBuffer[a] == ' ')
								flag = 1;
							else if (flag)
								break;

						// Store new position
						buffer_pos = a;
					}

					// Shift = full right
					else if (work->IEvent->ie_Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
						buffer_pos = work->StringInfo->NumChars;

					// Normal one character right
					else
#ifdef DOPUS_AXRT
						buffer_pos += UTF8Char(text + buffer_pos, work->StringInfo->NumChars - buffer_pos);
					buffer_pos = string_hook_boundary(text, work, buffer_pos);
#else
						++buffer_pos;
#endif

					// Store new buffer position
					if (buffer_pos > work->StringInfo->NumChars)
						work->BufferPos = work->StringInfo->NumChars;
					else
						work->BufferPos = buffer_pos;
				}
				break;

			// History
			case CURSORUP:
			case CURSORDOWN: {
				Att_Node *node = 0;

				// No history?
				if (!hook->history)
					break;

				// Lock history list
				L_LockAttList(hook->history, FALSE);

				// Move up?
				if (work->IEvent->ie_Code == CURSORUP)
				{
					// If no current node, get last
					if (!hook->history->current)
						node = (Att_Node *)hook->history->list.lh_TailPred;

					// Otherwise, get previous
					else if (hook->history->current->node.ln_Pred && hook->history->current->node.ln_Pred->ln_Pred)
						node = (Att_Node *)hook->history->current->node.ln_Pred;
				}

				// Move down
				else
				{
					// If no current node, get first
					if (!hook->history->current)
						node = (Att_Node *)hook->history->list.lh_Head;

					// Otherwise, get next
					else if (hook->history->current->node.ln_Succ && hook->history->current->node.ln_Succ->ln_Succ)
						node = (Att_Node *)hook->history->current->node.ln_Succ;
				}

				// Valid node?
				if (node && node->node.ln_Succ && node->node.ln_Pred && node->node.ln_Name)
				{
					// Copy string
					string_hook_set_text(work, node->node.ln_Name);

					// Store node
					hook->history->current = node;

					// Set flag to signal
					signal = 1;
				}

				// Unlock history list
				L_UnlockAttList(hook->history);
			}
			break;
			}
			break;
		}

		break;
	}

	// Unknown?
	if (*msg != SGH_CLICK)
		ret = 0;

	if (signal)
		string_edit_notify(hook, work);

	return ret;
}

void string_edit_notify(HookData *hook, struct SGWork *work)
{
	// Copy of the new text for the task: Intuition writes the gadget's own
	// buffer from the input task while the task may be reading it
	if (hook->change_copy && hook->change_copy_size && hook->change_lock)
	{
		ObtainSemaphore(hook->change_lock);
		stccpy(hook->change_copy, (char *)work->WorkBuffer, hook->change_copy_size);
		ReleaseSemaphore(hook->change_lock);
	}

	// Task to signal?
	if (hook->change_task)
		Signal(hook->change_task, 1 << hook->change_bit);
}
