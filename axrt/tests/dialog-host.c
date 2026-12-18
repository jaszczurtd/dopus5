/* dialog-host: checks the names that Library/linux_dialog_host.c hands to
   the GTK helper and takes back from it. AmigaDOS has each ':' of a Linux
   name as U+F03A (<dos/hostnames.h>); the helper is a program of Linux, so
   the text it gets shows ':' (a title, a text field, the lines of the
   progress window), and of its answers an unchanged text field comes back
   as DOpus gave it, a file field gets U+F03A for each ':' after the volume
   and a changed text field stays as it is. The helper here is this program
   again, through a link named "helper" in a new temporary directory: it
   writes the lines it gets to helper.out and answers as the real helper
   would. Prints "result: PASS" when every check passes. */
#define _GNU_SOURCE
#include <dos/hostnames.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_dialog_host.h"
#include "linux_filechooser_protocol.h"

#define C HOSTNAME_COLON_UTF8

/* The answers of the fake helper to a form: field 0 as given (shown with
   ':'), field 1 a path with ':' after the volume, field 2 a new text */
static void answer_form(void)
{
	char hex[256];

	printf("shown\n");
	chooser_encode(hex, "a:b");
	printf("field 0 %s\n", hex);
	chooser_encode(hex, "ROOT:tmp/c:d");
	printf("field 1 %s\n", hex);
	chooser_encode(hex, "s:t");
	printf("field 2 %s\n", hex);
}

/* The fake helper: every line to <program>.out; a form answered, a line of
   a progress window with a button, so the test knows it arrived */
static int helper(const char *program)
{
	char out[1024], line[4096];
	int progress = 0;
	FILE *f;

	snprintf(out, sizeof(out), "%s.out", program);
	if (!(f = fopen(out, "a")))
		return 1;
	while (fgets(line, sizeof(line), stdin))
	{
		fputs(line, f);
		fflush(f);
		if (!strncmp(line, "progress ", 9))
			progress = 1;
		else if (!strcmp(line, "show\n") && !progress)
			answer_form();
		if (!strncmp(line, "progress-state ", 15) || (!strcmp(line, "show\n") && !progress))
		{
			printf("button 0\n");
			fflush(stdout);
		}
	}
	fclose(f);
	return 0;
}

/* The word after skip words that follow key in the lines the helper got,
   decoded from hex into text; "" when there is none */
static const char *sent_word(const char *out, const char *key, int skip, char *text, size_t size)
{
	const char *line = strstr(path_text(out), key);
	char hex[1024];

	text[0] = 0;
	if (line)
	{
		line += strlen(key);
		while (skip-- > 0)
			line += strcspn(line, " \n") + 1;
		snprintf(hex, sizeof(hex), "%.*s", (int)strcspn(line, " \n"), line);
		if (!chooser_decode(text, hex, size))
			text[0] = 0;
	}
	return text;
}

/* Waits for an event of the helper; DIALOGHOST_NONE when none came in 5 s */
static int next_event(DialogHost *d, int *value, char *path, unsigned long capacity)
{
	return dialoghost_read(d, 5000, value, path, capacity);
}

static void check_progress(const char *program, const char *out)
{
	struct DialogProgress progress = {"Copy", "link" C "to", "From 'c" C "d' to 'e'", "", "", 50, 50, 1, 2};
	DialogHost *d = dialoghost_progress(program, "Copying " C "x", 0, 1, 1, 0, 0);
	char text[512];
	int value = 0, event;

	check(d != NULL, "the progress window starts");
	if (!d)
		return;
	check(dialoghost_progress_update(d, &progress), "a progress update is sent");
	while ((event = next_event(d, &value, text, sizeof(text))) != DIALOGHOST_NONE && event != DIALOGHOST_GONE &&
		   event != DIALOGHOST_BUTTON)
		;
	dialoghost_stop(d);
	check(strstr(path_text(out), "title Copying :x\n") != NULL, "the title of the progress window shows ':'");
	// "progress-state <file %> <total %> <title> <file name> <info> ..."
	check_got(!strcmp(sent_word(out, "progress-state ", 3, text, sizeof(text)), "link:to"),
			  "the file name in the progress window shows ':'",
			  text);
	check_got(!strcmp(sent_word(out, "progress-state ", 4, text, sizeof(text)), "From 'c:d' to 'e'"),
			  "the line of the progress window shows ':'",
			  text);
}

static void check_form(const char *program, const char *out)
{
	const char *buttons[] = {"OK"};
	struct DialogField fields[] = {
		{.page = "", .label = "Name", .text = "a" C "b", .kind = DIALOG_FIELD_TEXT},
		{.page = "", .label = "File", .text = "ROOT:tmp", .kind = DIALOG_FIELD_FILE},
		{.page = "", .label = "Other", .text = "q" C "r", .kind = DIALOG_FIELD_TEXT},
	};
	struct DialogForm form = {.title = "Form",
							  .buttons = buttons,
							  .fields = fields,
							  .button_count = 1,
							  .field_count = 3,
							  .default_button = 0,
							  .cancel_button = -1};
	char path[512], got[3][512] = {{0}}, text[512];
	DialogHost *d;
	int value = 0, event;

	unlink(out);
	d = dialoghost_form(program, &form);
	check(d != NULL, "the form starts");
	if (!d)
		return;
	while ((event = next_event(d, &value, path, sizeof(path))) != DIALOGHOST_NONE && event != DIALOGHOST_GONE &&
		   event != DIALOGHOST_BUTTON)
		if (event == DIALOGHOST_FIELD && value >= 0 && value < 3)
			strcpy(got[value], path);
	dialoghost_stop(d);
	check_got(!strcmp(sent_word(out, "value ", 0, text, sizeof(text)), "a:b"), "a text field shows ':'", text);
	check_got(!strcmp(got[0], "a" C "b"), "an unchanged text field comes back as DOpus gave it", got[0]);
	check_got(!strcmp(got[1], "ROOT:tmp/c" C "d"), "a file field has U+F03A for a ':' after the volume", got[1]);
	check_got(!strcmp(got[2], "s:t"), "a changed text field stays as it is", got[2]);
}

/* A path GTK chose, as DOpus gets it: ROOT: for the initial slash, each
   ':' as U+F03A, three bytes */
static void check_fits(void)
{
	check(chooser_path_fits("/tmp/a:b.txt", 512, 0), "a chosen path may hold ':'");
	check(chooser_path_fits("/ab:c", 12, 0) && !chooser_path_fits("/ab:c", 11, 0),
		  "each ':' of a chosen path counts three bytes");
	check(!chooser_path_fits("tmp/a", 512, 0), "a chosen path starts at the root");
}

int main(int argc, char **argv)
{
	char program[PATH_MAX], out[PATH_MAX], self[PATH_MAX];
	ssize_t n;

	if (argc > 0 && !strcmp(basename(argv[0]), "helper"))
		return helper(argv[0]);
	if ((n = readlink("/proc/self/exe", self, sizeof(self) - 1)) <= 0)
		return 1;
	self[n] = 0;
	snprintf(work, sizeof(work), "/tmp/dialog-host-XXXXXX");
	if (!mkdtemp(work))
		return 1;
	strcpy(program, at("helper"));
	strcpy(out, at("helper.out"));
	if (symlink(self, program))
		return 1;

	check_fits();
	check_progress(program, out);
	check_form(program, out);

	unlink(out);
	unlink(program);
	rmdir(work);
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
