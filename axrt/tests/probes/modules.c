/* AxRuntime probe: the library frame of the modules (Modules/module_libinit.c)
   in every module of the run directory. The probe assigns DOpus5: to
   DOPUS_DIR (the DOpus5 directory of the run directory, AxRT path), opens
   DOpus5:Libs/dopus5.library, which the modules open by name, and then each
   *.module of DOpus5:Modules twice in turn: OpenLibrary() runs LibInit,
   LibOpen and UserLibInit with the extra libraries of the module,
   Module_Identify(-1) gives its ModuleInfo, whose name is the file name in
   any case (configopus.module is a library without one), and CloseLibrary()
   runs UserLibCleanup, so the second round inits the module again after a
   full cleanup. Prints a line per module and "result: PASS" when every
   module passes. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <dos/dos.h>
#include <libraries/dopus5.h>
#include <libraries/module.h>
#include <proto/module.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *DOpusBase;
struct Library *ModuleBase;

static int fails, count;

// check_module: two rounds of open, identify and close; 1 when all pass
static int check_module(const char *name, char *detail, int len)
{
	char path[300];
	int round;

	snprintf(path, sizeof(path), "DOpus5:Modules/%s", name);
	for (round = 1; round <= 2; round++)
	{
		struct Library *base = OpenLibrary((STRPTR)path, 0);

		if (!base)
		{
			snprintf(detail, len, "(round %d: OpenLibrary failed)", round);
			return 0;
		}
		if (Stricmp((STRPTR)name, (STRPTR) "configopus.module"))
		{
			ModuleInfo *info;

			ModuleBase = base;
			info = Module_Identify(-1);
			if (!info || !info->name || Stricmp((STRPTR)info->name, (STRPTR)name))
			{
				snprintf(detail,
						 len,
						 "(round %d: Module_Identify gave \"%s\")",
						 round,
						 info && info->name ? info->name : "-");
				CloseLibrary(base);
				return 0;
			}
			snprintf(detail, len, "(%s, %lu functions)", info->name, (unsigned long)info->function_count);
		}
		else
			snprintf(detail, len, "(opened)");
		CloseLibrary(base);
	}
	return 1;
}

int main(void)
{
	const char *dir = getenv("DOPUS_DIR");
	struct FileInfoBlock *fib;
	BPTR lock, mods;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!dir || !(lock = Lock((STRPTR)dir, ACCESS_READ)) || !AssignLock("DOpus5", lock))
	{
		printf("result: FAIL (DOpus5: %s)\n", dir ? dir : "-");
		return 1;
	}
	if (!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (DOpus5:Libs/dopus5.library)\n");
		AssignLock("DOpus5", 0);
		return 1;
	}
	if ((mods = Lock("DOpus5:Modules", ACCESS_READ)) && (fib = AllocDosObject(DOS_FIB, NULL)))
	{
		if (Examine(mods, fib))
			while (ExNext(mods, fib))
			{
				char detail[160];
				size_t n = strlen(fib->fib_FileName);
				int ok;

				if (fib->fib_DirEntryType > 0 || n < 7 ||
					Stricmp((STRPTR)fib->fib_FileName + n - 7, (STRPTR) ".module"))
					continue;
				count++;
				ok = check_module(fib->fib_FileName, detail, sizeof(detail));
				printf("%-24s %s %s\n", fib->fib_FileName, ok ? "PASS" : "FAIL", detail);
				if (!ok)
					fails++;
			}
		FreeDosObject(DOS_FIB, fib);
	}
	if (mods)
		UnLock(mods);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	printf("modules: %d\n", count);
	printf("result: %s\n", fails || !count ? "FAIL" : "PASS");
	return fails || !count;
}
