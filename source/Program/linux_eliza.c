/*

Directory Opus 5
AxRT (Linux) port: Eliza of the CLI in a console of the Linux desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * The CLI of DOpus (function_cli.c) reads and writes a CON: window, which
 * Linux has not. Its Eliza talks here in a console of the dialog helper
 * instead (linux_dialog_console.c): it shows the banner of the CLI and the
 * wake line as if typed in it, and then takes the lines typed after the
 * prompt "> " as the CLI does in eliza mode (eliza_cli_line()). A line for
 * no one gets the answer of the CLI to an unknown command, "quit" closes the
 * console.
 */

#include "dopus.h"
#include "eliza.h"
#include "linux_eliza.h"
#include <dopus/linux_frames.h>
#include "../Library/linux_dialog.h"
#include "../Library/linux_dialog_host.h"

#define ELIZA_PROMPT "> "
#define ELIZA_TITLE "DOpus 5 CLI"

typedef struct
{
	struct eliza_data eliza;
	char output[2048];	// the answer to one line
	size_t used;
	char line[1024];  // a line from the console (it sends at most 255 bytes)
} ElizaConsole;

static void console_print(void *data, const char *text)
{
	ElizaConsole *console = data;
	size_t length = strlen(text), room = sizeof(console->output) - 1 - console->used;

	if (length > room)
		length = room;
	memcpy(console->output + console->used, text, length);
	console->used += length;
	console->output[console->used] = 0;
}

// The answer to a line entered in the console, then the prompt; FALSE when
// the console is to close
static BOOL console_line(ElizaConsole *console, short *state)
{
	if (stricmp(console->line, "quit") == 0)
		return FALSE;
	if (console->line[0] && !eliza_cli_line(&console->eliza, state, console->line))
	{
		console_print(console, GetString(&locale, MSG_CLI_BAD_CMD));
		console_print(console, "\n");
	}
	console_print(console, ELIZA_PROMPT);
	return TRUE;
}

void linux_eliza(IPCData *ipc)
{
	ElizaConsole *console;
	DialogHost *dialog = NULL;
	char program[512];
	short state = ELIZA_ASLEEP;

	if (!(console = AllocVec(sizeof(ElizaConsole), MEMF_CLEAR)))
		return;
	if (!linux_dialog_program(program, sizeof(program)) || !init_eliza(&console->eliza))
	{
		free_eliza(&console->eliza);
		FreeVec(console);
		DisplayBeep(GUI->screen_pointer);
		return;
	}
	console->eliza.print = console_print;
	console->eliza.print_data = console;

	// The CLI as it looks after the wake line (UTF-8 copyright sign)
	console_print(console, ELIZA_CLI_BANNER("\xc2\xa9") ELIZA_PROMPT ELIZA_CLI_WAKE "\n");
	eliza_cli_line(&console->eliza, &state, ELIZA_CLI_WAKE);
	console_print(console, ELIZA_PROMPT);
	if (!(dialog = dialoghost_console(program, ELIZA_TITLE, console->output, linux_fonts_on())))
		DisplayBeep(GUI->screen_pointer);

	BOOL shown = FALSE, quit = !dialog;
	int idle = 0;
	while (!quit)
	{
		IPCMessage *msg;
		while ((msg = (IPCMessage *)GetMsg(ipc->command_port)))
		{
			if (msg->command == IPC_QUIT || msg->command == IPC_ABORT)
				quit = TRUE;
			else if (msg->command == IPC_HIDE)
				dialoghost_hide(dialog);
			else if (msg->command == IPC_SHOW || msg->command == IPC_ACTIVATE)
				dialoghost_activate(dialog);
			IPC_Reply(msg);
		}
		if (quit || (DOPUS_ATOMIC_LOAD(GUI->flags) & GUIF_PENDING_QUIT))
			break;

		int value;
		int event = dialoghost_read(dialog, 100, &value, console->line, sizeof(console->line));
		if (event == DIALOGHOST_SHOWN)
			shown = TRUE;
		else if (event == DIALOGHOST_LINE)
		{
			console->used = 0;
			if (!console_line(console, &state) || !dialoghost_console_text(dialog, console->output))
				break;
		}
		// The console must come up within 10 s; a closed one gives CODE
		else if (event != DIALOGHOST_NONE || (!shown && ++idle >= LINUX_DIALOG_SHOW_POLLS))
			break;
	}

	dialoghost_stop(dialog);
	free_eliza(&console->eliza);
	FreeVec(console);
}
