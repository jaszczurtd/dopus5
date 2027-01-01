/* Get sizes counts the entries of a drawer before it scans them, for its
   progress bar (getsizes_count_entries() in Program/function_getsizes.c): an
   abort ends the counting at the next entry. The source of the program is
   compiled into the probe; the functions that this does not reach stay
   unresolved. */
#include "../../../source/Program/dopus.h"
#include <stdio.h>
#include <string.h>

#define FILES 50

// Data of the program
struct Library *DOpusBase;
struct DOpusLocale locale;
GUI_Glue *GUI;
Cfg_Environment *environment;

static char drawer[32];
static int asked, abort_at, failures;

#define function_check_abort(handle) (++asked == abort_at)
#define function_build_source(handle, entry, buffer) (strcpy(buffer, drawer) != 0)
#include "../../../source/Program/function_getsizes.c"

static void check(int ok, const char *what, long value)
{
	printf("%s %s (%ld)\n", ok ? "PASS" : "FAIL", what, value);
	failures += !ok;
}

// The entries counted with an abort at that question; 0 is no abort
static long count_entries(FunctionHandle *handle, int at)
{
	asked = 0;
	abort_at = at;
	return getsizes_count_entries(handle, 0);
}

int main(int argc, char **argv)
{
	static FunctionHandle handle;
	char name[64];
	long count;
	int file;

	handle.s_info = AllocVec(sizeof(FileInfoBlock64), MEMF_CLEAR);
	snprintf(drawer, sizeof(drawer), "T:getsizes-%lx", (unsigned long)(IPTR)FindTask(0));
	UnLock(CreateDir(drawer));
	for (file = 0; file < FILES; file++)
	{
		snprintf(name, sizeof(name), "%s/%d", drawer, file);
		Close(Open(name, MODE_NEWFILE));
	}

	count = count_entries(&handle, 0);
	check(count == FILES, "the entries of a drawer", count);
	count = count_entries(&handle, 3);
	check(count < 5, "an abort while they are counted", count);

	for (file = 0; file < FILES; file++)
	{
		snprintf(name, sizeof(name), "%s/%d", drawer, file);
		DeleteFile(name);
	}
	DeleteFile(drawer);
	FreeVec(handle.s_info);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
