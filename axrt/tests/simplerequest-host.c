/* simplerequest-host: checks the message of SimpleRequest() in
   Library/simplerequest_format.h, a host program. On AROS every argument is
   one IPTR (SimpleRequestTags()), so the format reads each number as a whole
   IPTR; the text buffer holds what the format and its arguments can give,
   with RawDoFmt() taking the arguments one after the other at the size of
   their conversions. Prints "result: PASS" when every check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "host-fixture.h"
#include "simplerequest_format.h"

static void iptr_format(const char *format, const char *want)
{
	char out[128], what[200];

	simple_format_iptr(format, out);
	snprintf(what, sizeof(what), "\"%s\" reads its numbers as IPTRs", format);
	check_got(!strcmp(out, want), what, out);
}

static void iptr_formats(void)
{
	iptr_format("%ld of %ld", "%id of %id");
	iptr_format("Unable to open %s (%s)", "Unable to open %s (%s)");
	iptr_format("%ld %s", "%id %s");
	iptr_format("100%% done", "100%% done");
	iptr_format("%-10ld|%05lu|%.3s|%c|%lx|%X", "%-10id|%05iu|%.3s|%ic|%ix|%iX");
	iptr_format("%d", "%id");
	iptr_format("%p and %b", "%p and %b");
	iptr_format("end %", "end %");
}

static void rooms(void)
{
	static char path[301];
	const char *name = "rexx text";
	uintptr_t iptrs[3];
	unsigned char packed[16];
	uint32_t number = 7;
	uint16_t word = 3;
	char what[100];
	unsigned long room;

	memset(path, 'p', 300);

	/* one IPTR each, after simple_format_iptr() */
	iptrs[0] = (uintptr_t)path;
	room = simple_format_room("Button bank '%s'\ncould not be opened.", iptrs);
	snprintf(what, sizeof(what), "a long path takes its length (%lu)", room);
	check(room == strlen("Button bank ''\ncould not be opened.") + 300 + 1, what);

	iptrs[0] = 3;
	iptrs[1] = 7;
	room = simple_format_room("%id of %id", iptrs);
	snprintf(what, sizeof(what), "two numbers take 21 each (%lu)", room);
	check(room == 4 + 21 + 21 + 1, what);

	iptrs[0] = 5;
	iptrs[1] = (uintptr_t)name;
	room = simple_format_room("%id: %s", iptrs);
	snprintf(what, sizeof(what), "a string after an IPTR number is the second IPTR (%lu)", room);
	check(room == 21 + 2 + strlen(name) + 1, what);

	/* as RawDoFmt() reads the 32-bit stream of the Amiga: 4 bytes for %ld,
	   2 for %d, a pointer for %s */
	memcpy(packed, &number, 4);
	memcpy(packed + 4, &name, sizeof(name));
	room = simple_format_room("%ld %s", packed);
	snprintf(what, sizeof(what), "a string after a %%ld follows its 4 bytes (%lu)", room);
	check(room == 21 + 1 + strlen(name) + 1, what);

	memcpy(packed, &word, 2);
	memcpy(packed + 2, &name, sizeof(name));
	room = simple_format_room("%d %s", packed);
	snprintf(what, sizeof(what), "a string after a %%d follows its 2 bytes (%lu)", room);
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
	iptr_formats();
	rooms();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
