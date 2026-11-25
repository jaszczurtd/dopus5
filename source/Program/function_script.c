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

#include "dopus.h"
#ifdef DOPUS_AXRT
	#include "linux_launch.h"
	#include "linux_launch_host.h"
#endif

static void function_script_finished(FunctionHandle *handle);
#ifdef DOPUS_AXRT
static void function_run_shell(FunctionHandle *handle, int run_okay);
#endif

// A new key for the temporary files of a script
static void function_new_key(FunctionHandle *handle)
{
	ULONG micros, secs;

	handle->temp_key = (IPTR)handle->ipc;
	CurrentTime(&secs, &micros);
	if (micros)
		handle->temp_key *= micros;
	handle->temp_key += secs;
}

// A line of the AmigaDOS script
static void function_script_line(FunctionHandle *handle, char *line)
{
	WriteBuf(handle->script_file, line, -1);
	WriteBuf(handle->script_file, "\n", 1);
}

// Open script file
int function_open_script(FunctionHandle *handle)
{
	unsigned short a;

	// If script file is already open, return
	if (handle->script_file)
		return 1;

	// Get temporary key
	function_new_key(handle);

	// Create a temporary script file; try up to 99 times
	for (a = 0; a < 99; a++)
	{
		// Build script name
		lsprintf(handle->script_name, "T:dopus-%lx-tmp", handle->temp_key + a);

		// Try to open file
		if ((handle->script_file = OpenBuf(handle->script_name, MODE_NEWFILE, 2048)))
			break;
	}

	// If we failed to create script file, return
	if (!handle->script_file)
		return 0;

	// Make sure script bit is set
	SetProtection(handle->script_name, FIBF_SCRIPT);

	// CD source?
	if (handle->func_parameters.flags & FUNCF_CD_SOURCE)
		strcpy(handle->temp_buffer + 4, handle->source_path);

	// CD destination?
	else if (handle->func_parameters.flags & FUNCF_CD_DESTINATION)
		strcpy(handle->temp_buffer + 4, handle->dest_path);

	// No CD
	else
		handle->temp_buffer[4] = 0;

	// Directory to CD to?
	if (handle->temp_buffer[4])
	{
		// Fill out command
		handle->temp_buffer[0] = 'c';
		handle->temp_buffer[1] = 'd';
		handle->temp_buffer[2] = ' ';
		handle->temp_buffer[3] = '\"';
		strcat(handle->temp_buffer, "\"");

		// Write command
		function_script_line(handle, handle->temp_buffer);
	}

	// Write stack line
	lsprintf(handle->temp_buffer, "stack %ld", environment->env->default_stack);
	function_script_line(handle, handle->temp_buffer);
	return 1;
}

#ifdef DOPUS_AXRT
// The directory the script of the Linux shell goes to: the destination with
// CD destination, otherwise the source ("" without one). The names alone in
// its command lines are relative to it (function_build_instruction())
char *function_shell_dir(FunctionHandle *handle)
{
	ULONG flags = handle->func_parameters.flags;

	return (!(flags & FUNCF_CD_SOURCE) && (flags & FUNCF_CD_DESTINATION)) ? handle->dest_path : handle->source_path;
}

	// The script of the Linux shell that the AmigaDOS instructions of a function
	// write (function_build_instruction() makes them command lines of the
	// shell). It removes itself when it starts, goes to function_shell_dir(),
	// and with output to a file (and the function not run async) writes
	// everything there. A directory or file it cannot name ends it there
	#define SHELL_LINE_MAX (1024 * 4 + 64)
static int function_open_shell(FunctionHandle *handle)
{
	ULONG flags = handle->func_parameters.flags;
	char *line, *host, *path;
	short start;
	BOOL closed;

	if (handle->shell_file)
		return 1;
	function_new_key(handle);
	lsprintf(handle->shell_name, "T:dopus-%lx-sh", handle->temp_key);
	if (!(line = AllocVec(SHELL_LINE_MAX + 1 + 1024, MEMF_CLEAR)))
		return 0;
	if (!(handle->shell_file = OpenBuf(handle->shell_name, MODE_NEWFILE, 2048)))
	{
		FreeVec(line);
		return 0;
	}
	host = line + SHELL_LINE_MAX + 1;
	WriteBuf(handle->shell_file, "rm -f -- \"$0\"\n", -1);

	// (a quoted host path takes at most four times its length)
	path = function_shell_dir(handle);
	if (path[0])
	{
		strcpy(line, "cd ");
		if (linux_host_name(path, host, 1024) &&
			linux_shell_quote(line, SHELL_LINE_MAX - 16, host, &start, &closed) > 0)
			strcat(line, " || exit 1\n");
		else
			strcpy(line, "exit 1\n");
		WriteBuf(handle->shell_file, line, -1);
	}
	if ((flags & FUNCF_OUTPUT_FILE) && !(flags & FUNCF_RUN_ASYNC))
	{
		lsprintf(line, "%s-out", handle->shell_name);
		if (linux_host_name(line, host, 1024))
		{
			strcpy(line, "exec >");
			if (linux_shell_quote(line, SHELL_LINE_MAX - 16, host, &start, &closed) > 0)
				strcat(line, " 2>&1\n");
			else
				strcpy(line, "exit 1\n");
		}
		else
			strcpy(line, "exit 1\n");
		WriteBuf(handle->shell_file, line, -1);
	}
	FreeVec(line);
	return 1;
}
#endif

static char const *const script_type_intro[] = {
	0,					   // INST_COMMAND
	0,					   // INST_AMIGADOS
	"DOpus5:C/dopusrt5 ",  // INST_WORKBENCH
	"execute ",			   // INST_SCRIPT
	"rx ",				   // INST_AREXX
};

// Write a line to the script file
int function_write_script(FunctionHandle *handle, char *script_line, short type)
{
#ifdef DOPUS_AXRT
	// An AmigaDOS instruction is a command line of the Linux shell
	if (type == INST_AMIGADOS)
	{
		if (!(function_open_shell(handle)))
			return 0;
		WriteBuf(handle->shell_file, script_line, -1);
		WriteBuf(handle->shell_file, "\n", 1);
		return 1;
	}
#endif

	// Check script file is open
	if (!(function_open_script(handle)))
		return 0;

	// Write type introducer
	if (script_type_intro[type])
	{
		// Kludge to handle async workbench stuff
		if (type == INST_WORKBENCH && strnicmp(script_line, "run ", 4) == 0)
		{
			// Async workbench
			script_line += 4;
			WriteBuf(handle->script_file, "run >nil: <nil: ", -1);
		}
		WriteBuf(handle->script_file, script_type_intro[type], -1);
	}

	/*
	D(bug("> "));
	if (script_type_intro[type]) D(bug("%s",script_type_intro[type]));
	D(bug("%s\n",script_line));
	*/

	// Write line to script file
	WriteBuf(handle->script_file, script_line, -1);

	// Write newline
	WriteBuf(handle->script_file, "\n", 1);

	return 1;
}

// Close script file and run function
void function_close_script(FunctionHandle *handle, int run_okay)
{
	// Is script file open?
	if (handle->script_file)
	{
		BPTR output = 0, input;

		// Was function successful?
		if (run_okay)
		{
			// Click to close?
			if (handle->func_parameters.flags & FUNCF_WAIT_CLOSE)
			{
				// Write command
				function_script_line(handle, "echo \"\"");
				lsprintf(handle->temp_buffer, "echo \"%s\" noline", GetString(&locale, MSG_PRESS_MOUSE_BUTTON));
				function_script_line(handle, handle->temp_buffer);
			}
		}

		// Close script
		CloseBuf(handle->script_file);
		handle->script_file = 0;

		// Run function?
		if (run_okay)
		{
			short need_window = 0;

			// Open an output file?
			if (handle->func_parameters.flags & FUNCF_OUTPUT_FILE)
			{
				// If async, change to window
				if (handle->func_parameters.flags & FUNCF_RUN_ASYNC)
					need_window = 1;

				// Otherwise
				else
				{
					// Build output filename
					lsprintf(handle->temp_name, "t:dopus-%lx-out", handle->temp_key);

					// Open output file
					if (!(output = Open(handle->temp_name, MODE_NEWFILE)))
					{
						// Will change to output window if this fails
						handle->temp_name[0] = 0;
						need_window = 1;
					}
				}
			}

			// Open an output window?
			if (handle->func_parameters.flags & FUNCF_OUTPUT_WINDOW || need_window == 1)
			{
				// Copy handle
				strcpy(handle->work_buffer, handle->output_handle);

				// Close button?
				if (handle->func_parameters.flags & FUNCF_WAIT_CLOSE)
				{
					char *ptr;

					// If there's a /SCREEN option, we must insert before it
					if ((ptr = strstri(handle->work_buffer, "/SCREEN ")))
					{
						// Copy remainder of string to temporary buffer
						strcpy(handle->work_buffer + 512, ptr);

						// Copy close string
						strcpy(ptr, "/CLOSE/WAIT");

						// Copy /SCREEN back onto end of string
						strcat(ptr, handle->work_buffer + 512);
					}

					// Otherwise, just tack it on to the end
					else
						strcat(handle->work_buffer, "/CLOSE/WAIT");
				}

				// Open window
				output = Open(handle->work_buffer, MODE_OLDFILE);
			}

			// No output, get nil
			if (!output)
				output = Open("nil:", MODE_OLDFILE);

			// Build command to run script
			lsprintf(handle->temp_buffer, "execute %s\n", handle->script_name);

			// See if output handle is interactive
			if (IsInteractive(output))
			{
				// Run script file with input/output channels
				input = output;
				output = 0;
			}

			// Otherwise, run with output and nil: input
			else
				input = Open("nil:", MODE_OLDFILE);

			// Launch script
			if (CLI_Launch(handle->temp_buffer,
						   (struct Screen *)-1,
						   0,
						   input,
						   output,
						   (!(handle->func_parameters.flags & FUNCF_RUN_ASYNC)) | LAUNCHF_USE_STACK,
						   environment->env->default_stack))
			{
				// Not run async?
				if (!(handle->func_parameters.flags & FUNCF_RUN_ASYNC))
				{
					// Delete script file
					DeleteFile(handle->script_name);
					function_script_finished(handle);
				}
			}
		}
	}

#ifdef DOPUS_AXRT
	// Then the script of the Linux shell. After a command line that could not
	// be built (a name without a host path, or too long) none of it runs:
	// part of the selection would be done without a word
	if (handle->shell_file)
		function_run_shell(handle, run_okay && !handle->shell_refused);
	if (handle->shell_refused)
	{
		handle->shell_refused = FALSE;
		DisplayBeep(GUI->screen_pointer);
	}
#endif
}

// A script of the function has ended: the listers to read again, and its
// output to read (temp_name)
static void function_script_finished(FunctionHandle *handle)
{
	Att_List *list;
	Att_Node *node;
	struct read_startup *startup;

	// Rescan source?
	if (handle->func_parameters.flags & FUNCF_RESCAN_SOURCE)
	{
		PathNode *path = function_path_current(&handle->source_paths);
		if (path)
			path->flags |= LISTNF_RESCAN;
	}

	// Rescan destination?
	if (handle->func_parameters.flags & FUNCF_RESCAN_DEST)
	{
		PathNode *path = function_path_current(&handle->dest_paths);
		if (path)
			path->flags |= LISTNF_RESCAN;
	}

	// View temporary file (if any)
	if (!handle->temp_name[0])
		return;

	// Create list
	if ((list = Att_NewList(0)))
	{
		// Add node with filename
		if ((node = Att_NewNode(list, handle->temp_name, 0, 0)))
		{
			// Set flag to indicate delete file
			node->node.ln_Pri = 1;

			// Allocate startup
			if ((startup = AllocVec(sizeof(struct read_startup), MEMF_CLEAR)))
			{
				// Read file
				startup->files = (struct List *)list;
				startup->wheel_scroll_lines = environment->env->env_wheel_scroll_lines;
				if (misc_startup("dopus_read", FUNC_READ, 0, startup, FALSE))
				{
					handle->temp_name[0] = 0;
					return;
				}
				FreeVec(startup);
			}
		}

		// Failed
		Att_RemList(list, 0);
	}

	// Failed to read; delete file
	DeleteFile(handle->temp_name);
	handle->temp_name[0] = 0;
}

#ifdef DOPUS_AXRT
// Runs the script of the Linux shell: in a terminal with output window (or
// output to a file when run async, as with the AmigaDOS script), which stays
// open with wait for close; otherwise in the background. Unless run async
// DOpus waits for its end, then reads the listers again and shows the
// output written to a file
static void function_run_shell(FunctionHandle *handle, int run_okay)
{
	ULONG flags = handle->func_parameters.flags;
	char *buf, *script, *source, *dest, *vars[3], program[80];
	BOOL terminal, wait, keep_open;
	int err = 1;

	CloseBuf(handle->shell_file);
	handle->shell_file = 0;
	if (run_okay && (buf = AllocVec(1024 * 5 + 64, MEMF_CLEAR)))
	{
		script = buf;
		source = buf + 1024;
		dest = buf + 2048;
		if (linux_host_name(handle->shell_name, script, 1024))
		{
			if (!handle->source_path[0] || !linux_host_name(handle->source_path, source, 1024))
				source[0] = 0;
			if (!handle->dest_path[0] || !linux_host_name(handle->dest_path, dest, 1024))
				dest[0] = 0;
			linux_command_vars(vars, buf + 3072, source, dest);
			terminal = (flags & FUNCF_OUTPUT_WINDOW) || ((flags & FUNCF_OUTPUT_FILE) && (flags & FUNCF_RUN_ASYNC));
			wait = !(flags & FUNCF_RUN_ASYNC);
			// the terminal of the settings; wait for close keeps it open
			linux_terminal_setting(program, sizeof(program), &keep_open);
			if (!(err = launchhost_script(program, script, vars, terminal, (flags & FUNCF_WAIT_CLOSE) != 0, wait)) &&
				wait)
			{
				// The output written to a file goes to the reader
				if ((flags & FUNCF_OUTPUT_FILE) && !terminal)
					lsprintf(handle->temp_name, "%s-out", handle->shell_name);
				else
					handle->temp_name[0] = 0;
				function_script_finished(handle);
			}
		}
		FreeVec(buf);
	}

	// Not started: the script did not remove itself
	if (err)
	{
		DeleteFile(handle->shell_name);
		if (run_okay)
			DisplayBeep(GUI->screen_pointer);
	}
}
#endif
