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

#define MAX_BUFFER 512

#ifndef __amigaos3__
	#pragma pack(2)
#endif

struct eliza_data
{
	char input_string_buffer[MAX_BUFFER + 4];
	char *input_string;
	char last_input_string[MAX_BUFFER];

	int *first_response;
	int *current_response;
	int *last_response;

	int n1, /* Number of elements in keywords (minus 1) */
		n2, /* Number of elements in wordin and wordout (minus 1) */
		key;

	int keyword_size, wordin_size, wordout_size;

	// Where the replies go: print(print_data, text), or print_string() when
	// print is not set
	void (*print)(void *print_data, const char *text);
	void *print_data;
};

#ifndef __amigaos3__
	#pragma pack()
#endif

// The CLI of DOpus: the banner (copyright is the copyright sign in the code
// page of the output) and the line that wakes Eliza
#define ELIZA_CLI_BANNER(copyright) \
	"\nDirectory Opus 5 Command Line Interpreter v0.04\n" copyright " Copyright 1998 by Jonathan Potter\n\n"
#define ELIZA_CLI_WAKE "help me eliza!"

// State of Eliza in a CLI: no Eliza (no memory for her), asleep, talking
enum { ELIZA_NONE, ELIZA_ASLEEP, ELIZA_TALKING };

short eliza_line(struct eliza_data *data, char *line);
BOOL init_eliza(struct eliza_data *);
void free_eliza(struct eliza_data *);

// The lines of a CLI that are for Eliza and Joshua: "joshua" at any time,
// ELIZA_CLI_WAKE while she is asleep, and every line while she talks (until
// she is told to shut up). FALSE for a line the CLI runs itself. data may
// be NULL when *state is ELIZA_NONE.
BOOL eliza_cli_line(struct eliza_data *data, short *state, char *line);
void print_string(char *);
