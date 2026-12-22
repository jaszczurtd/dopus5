/* AxRT 109: skipping separators in an empty shortcut must stop at NUL.
   The next string would make ParseIX report trailing tokens. */
#include <proto/exec.h>
#include <proto/commodities.h>
#include <stdio.h>

struct Library *CxBase;

int main(void)
{
	IX ix;
	int ok = 0;

	CxBase = OpenLibrary("commodities.library", 0);
	if (CxBase)
	{
		ok = ParseIX("\0a b", &ix) == 0 && ix.ix_Code == 0 && ParseIX(" ,\t\0a b", &ix) == 0 && ix.ix_Code == 0 &&
			 ParseIX("  f1", &ix) == 0 && ix.ix_Code == 0x50 && ParseIX("f1 f2", &ix) == -1;
		CloseLibrary(CxBase);
	}
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
