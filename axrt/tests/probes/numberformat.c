/* DOpus formats with one IPTR per argument (lsprintf(), LSprintf() of
   dopus/common.h). A number of 64 bits must keep its upper half (a lister
   handle passed to a script, the size of a file over 4 GB), and whatever
   follows a number must come from its own argument. */
#define DOPUS_AXRT
#include <dopus/common.h>
#include <stdio.h>
#include <string.h>

static int failed;

static void check(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);

	printf("%s %s: \"%s\"%s%s%s\n",
		   ok ? "PASS" : "FAIL",
		   what,
		   got,
		   ok ? "" : ", expected \"",
		   ok ? "" : want,
		   ok ? "" : "\"");
	failed |= !ok;
}

int main(void)
{
	static const IPTR handle = 0x7f1234567890;
	char out[600], format[400], want[600];
	IPTR args[] = {5, (IPTR) "of", 0x1234567890a};

	lsprintf(out, "%lu", handle);
	check("a lister handle", out, "139716164221072");
	lsprintf(out, "%lx", handle);
	check("its hexadecimal form", out, "7F1234567890");
	lsprintf(out, "%ld %s", 5000000000L, "tail");
	check("a size over 4 GB and a string", out, "5000000000 tail");
	lsprintf(out, "%ld %s", (LONG)-5, "tail");
	check("a negative LONG and a string", out, "-5 tail");
	lsprintf(out, "%lc%lc|%s", 'a', 'b', "tail");
	check("characters and a string", out, "ab|tail");
	lsprintf(out, "[%-6ld|%06lu|%.3s|%4s] 100%%", 42, 7, "abcdef", "x");
	check("widths, limits and a percent sign", out, "[42    |000007|abc|   x] 100%");
	lsprintf(out, "%d %s", 3, "tail");
	check("a number without a size and a string", out, "3 tail");

	LSprintf(out, "%ld %s %lx", args);
	check("an array of arguments", out, "5 of 1234567890A");

	// Longer than the room on the stack for the format
	memset(format, 'x', 300);
	strcpy(format + 300, " %lu %s");
	memset(want, 'x', 300);
	strcpy(want + 300, " 139716164221072 tail");
	lsprintf(out, format, handle, "tail");
	check("a long format", out, want);

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return 0;
}
