/* AxRT 091: GetVar() reports a variable of ENV: that opens but cannot be
   read with -1 and the read error in IoErr(), and does not look for it in
   ENVARC:. Before, it went on to ENVARC: and ended with
   ERROR_OBJECT_NOT_FOUND, or with an older copy ENVARC: had. The variable
   is a soft link to /proc/self/mem: it opens, and reading it at offset 0
   (an address no process maps) fails with EIO. */
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <stdio.h>

#define NAME "dopus-probe-091"

int main(void)
{
	char buffer[64] = "", check[8];
	BPTR file;
	LONG length, error, got = 0;
	int opened = 0, ok = 0;

	DeleteFile((CONST_STRPTR) "ENV:" NAME);
	if (!MakeLink((CONST_STRPTR) "ENV:" NAME, (APTR) "ROOT:proc/self/mem", TRUE))
	{
		printf("setup failed: no soft link in ENV: (IoErr %ld)\nresult: FAIL\n", (long)IoErr());
		return 1;
	}

	// The probe tests something only when the link opens and its read fails
	if ((file = Open((CONST_STRPTR) "ENV:" NAME, MODE_OLDFILE)))
	{
		opened = 1;
		got = Read(file, check, sizeof(check));
		Close(file);
	}
	if (!opened || got >= 0)
		printf("setup failed: the link opened=%d, read=%ld\n", opened, (long)got);
	else
	{
		length = GetVar((CONST_STRPTR)NAME, (STRPTR)buffer, sizeof(buffer), GVF_GLOBAL_ONLY);
		error = IoErr();
		printf("GetVar=%ld IoErr=%ld (not found is %d)\n", (long)length, (long)error, ERROR_OBJECT_NOT_FOUND);
		ok = length == -1 && error != 0 && error != ERROR_OBJECT_NOT_FOUND;
	}
	DeleteFile((CONST_STRPTR) "ENV:" NAME);
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
