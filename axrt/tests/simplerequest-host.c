/* simplerequest-host: checks the message of SimpleRequest() in
   Library/simplerequest_format.h, a host program. Every argument is one IPTR
   (SimpleRequestTags()), which LSprintf() reads whole on a 64-bit system; the
   text buffer holds what the format and its arguments can give. Prints
   "result: PASS" when every check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "host-fixture.h"
#include "simplerequest_format.h"

static void rooms(void)
{
	static char path[301];
	const char *name = "rexx text";
	uintptr_t iptrs[3];
	char what[100];
	unsigned long room;

	memset(path, 'p', 300);

	iptrs[0] = (uintptr_t)path;
	room = simple_format_room("Button bank '%s'\ncould not be opened.", iptrs);
	snprintf(what, sizeof(what), "a long path takes its length (%lu)", room);
	check(room == strlen("Button bank ''\ncould not be opened.") + 300 + 1, what);

	iptrs[0] = 3;
	iptrs[1] = 7;
	room = simple_format_room("%ld of %ld", iptrs);
	snprintf(what, sizeof(what), "two numbers take 21 each (%lu)", room);
	check(room == 4 + 21 + 21 + 1, what);

	iptrs[0] = 5;
	iptrs[1] = (uintptr_t)name;
	room = simple_format_room("%ld: %s", iptrs);
	snprintf(what, sizeof(what), "a string after an IPTR number is the second IPTR (%lu)", room);
	check(room == 21 + 2 + strlen(name) + 1, what);

	iptrs[0] = 7;
	room = simple_format_room("%d %s", iptrs);
	snprintf(what, sizeof(what), "so is a string after a %%d without a size (%lu)", room);
	check(room == 21 + 1 + strlen(name) + 1, what);

	iptrs[0] = (uintptr_t) "ab";
	room = simple_format_room("[%30s]", iptrs);
	snprintf(what, sizeof(what), "a width wider than the text counts (%lu)", room);
	check(room == 2 + 30 + 1, what);

	room = simple_format_room("100%% of %s", 0);
	snprintf(what, sizeof(what), "without arguments nothing is read (%lu)", room);
	check(room == strlen("100 of ") + 1 + 0 + 1, what);
}

int main(void)
{
	rooms();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
