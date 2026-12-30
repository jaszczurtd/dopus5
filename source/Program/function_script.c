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

static BOOL function_launch_script(FunctionHandle *handle);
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

// A script could not be opened or written: with a part of its lines missing
// it does not run. Keeps the first reason
static void function_script_failed(FunctionHandle *handle)
{
	if (!handle->script_error && !(handle->script_error = IoErr()))
		handle->script_error = ERROR_DISK_FULL;
}

// Write text to a script
static void function_script_write(FunctionHandle *handle, APTR file, const char *text)
{
	if (WriteBuf(file, (char *)text, -1) < 0)
		function_script_failed(handle);
}

// A line of the AmigaDOS script
static void function_script_line(FunctionHandle *handle, const char *line)
{
	function_script_write(handle, handle->script_file, line);
	function_script_write(handle, handle->script_file, "\n");
}

// Close a script; FALSE if there is none
static BOOL function_script_end(FunctionHandle *handle, APTR file)
{
	if (!file)
		return FALSE;
	if (CloseBuf(file) < 0)
		function_script_failed(handle);
	return TRUE;
}

// Open script file
int function_open_script(FunctionHandle *handle)
{
	unsigned short a;
	const char *drawer = NULL;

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
	{
		function_script_failed(handle);
		return 0;
	}

	// Make sure script bit is set
	SetProtection(handle->script_name, FIBF_SCRIPT);

	// CD source?
	if (handle->func_parameters.flags & FUNCF_CD_SOURCE)
		drawer = handle->source_path;

	// CD destination?
	else if (handle->func_parameters.flags & FUNCF_CD_DESTINATION)
		drawer = handle->dest_path;

	// Directory to CD to?
	if (drawer && *drawer)
	{
		function_script_write(handle, handle->script_file, "cd \"");
		function_script_write(handle, handle->script_file, drawer);
		function_script_line(handle, "\"");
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
	{
		handle->script_error = ERROR_NO_FREE_STORE;
		return 0;
	}
	if (!(handle->shell_file = OpenBuf(handle->shell_name, MODE_NEWFILE, 2048)))
	{
		function_script_failed(handle);
		FreeVec(line);
		return 0;
	}
	host = line + SHELL_LINE_MAX + 1;
	function_script_write(handle, handle->shell_file, "rm -f -- \"$0\"\n");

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
		function_script_write(handle, handle->shell_file, line);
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
		function_script_write(handle, handle->shell_file, line);
	}
	FreeVec(line);
	return 1;
}
#endif

static char const *const script_type_intro[] = {
	0,	// INST_COMMAND
	0,	// INST_AMIGADOS
#ifdef DOPUS_AXRT
	"DOpus5:DOpusRT5 ",	 // INST_WORKBENCH, installed beside DirectoryOpus
#else
	"DOpus5:C/dopusrt5 ",  // INST_WORKBENCH
#endif
	"execute ",	 // INST_SCRIPT
	"rx ",		 // INST_AREXX
};

// Write a line to the script file; 0 when the script failed
int function_write_script(FunctionHandle *handle, char *script_line, short type)
{
#ifdef DOPUS_AXRT
	// An AmigaDOS instruction is a command line of the Linux shell
	if (type == INST_AMIGADOS)
	{
		if (!(function_open_shell(handle)))
			return 0;
		function_script_write(handle, handle->shell_file, script_line);
		function_script_write(handle, handle->shell_file, "\n");
		return !handle->script_error;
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
			function_script_write(handle, handle->script_file, "run >nil: <nil: ");
		}
		function_script_write(handle, handle->script_file, script_type_intro[type]);
	}

	/*
	D(bug("> "));
	if (script_type_intro[type]) D(bug("%s",script_type_intro[type]));
	D(bug("%s\n",script_line));
	*/

	// Write line to script file
	function_script_line(handle, script_line);

	return !handle->script_error;
}

// Close script files and run function. When a script is not complete none of
// them runs and the result is 0, otherwise run_okay
int function_close_script(FunctionHandle *handle, int run_okay)
{
	BOOL script;

	// Click to close?
	if (run_okay && handle->script_file && handle->func_parameters.flags & FUNCF_WAIT_CLOSE)
	{
		// Write command
		function_script_line(handle, "echo \"\"");
		lsprintf(handle->temp_buffer, "echo \"%s\" noline", GetString(&locale, MSG_PRESS_MOUSE_BUTTON));
		function_script_line(handle, handle->temp_buffer);
	}

	script = function_script_end(handle, handle->script_file);
	handle->script_file = 0;
#ifdef DOPUS_AXRT
	// After a command line that could not be built (a name without a host
	// path, or too long) nothing runs either: part of the selection would be
	// done without a word
	BOOL shell = function_script_end(handle, handle->shell_file);
	handle->shell_file = 0;

	if (handle->shell_refused)
	{
		handle->shell_refused = FALSE;
		run_okay = 0;
		DisplayBeep(GUI->screen_pointer);
	}
#endif
	if (handle->script_error)
	{
		function_error_text(handle, handle->script_error);
		handle->script_error = 0;
		run_okay = 0;
		DisplayBeep(GUI->screen_pointer);
	}

	// Run function? If not, its files go
	if (script && !(run_okay && function_launch_script(handle)))
	{
		DeleteFile(handle->script_name);
		if (handle->temp_name[0])
			DeleteFile(handle->temp_name);
		handle->temp_name[0] = 0;
	}

#ifdef DOPUS_AXRT
	// Then the script of the Linux shell
	if (shell)
		function_run_shell(handle, run_okay);
#endif
	return run_okay;
}

// The output of the AmigaDOS script: a file, a window, or 0 for none
static BPTR function_script_output(FunctionHandle *handle)
{
	BPTR output = 0;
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

	return output;
}

// Run the AmigaDOS script; FALSE if it could not be launched
static BOOL function_launch_script(FunctionHandle *handle)
{
	BPTR output, input;

	// No output, get nil
	if (!(output = function_script_output(handle)))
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
	if (!CLI_Launch(handle->temp_buffer,
					(struct Screen *)-1,
					0,
					input,
					output,
					(!(handle->func_parameters.flags & FUNCF_RUN_ASYNC)) | LAUNCHF_USE_STACK,
					environment->env->default_stack))
		return FALSE;

	// Not run async?
	if (!(handle->func_parameters.flags & FUNCF_RUN_ASYNC))
	{
		// Delete script file
		DeleteFile(handle->script_name);
		function_script_finished(handle);
	}
	return TRUE;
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

	if (run_okay && (buf = AllocVec(DOPUS_PATH_SIZE * 5 + 64, MEMF_CLEAR)))
	{
		script = buf;
		source = buf + DOPUS_PATH_SIZE;
		dest = source + DOPUS_PATH_SIZE;
		if (linux_host_name(handle->shell_name, script, DOPUS_PATH_SIZE))
		{
			if (!handle->source_path[0] || !linux_host_name(handle->source_path, source, DOPUS_PATH_SIZE))
				source[0] = 0;
			if (!handle->dest_path[0] || !linux_host_name(handle->dest_path, dest, DOPUS_PATH_SIZE))
				dest[0] = 0;
			linux_command_vars(vars, dest + DOPUS_PATH_SIZE, source, dest);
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
