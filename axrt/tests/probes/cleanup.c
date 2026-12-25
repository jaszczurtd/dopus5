/* A directory without search permission must keep its position record. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../source/Modules/cleanup/cleanup_paths.h"

int main(void)
{
	const char *base = getenv("META_DIR");
	char dir[512], child[540];
	BPTR lock;
	int kept, missing;

	if (!base || snprintf(dir, sizeof(dir), "%s/Private", base) >= sizeof(dir))
		return 1;
	snprintf(child, sizeof(child), "%s/entry", dir);
	if (!(lock = CreateDir(dir)))
		return 1;
	UnLock(lock);
	if (!(lock = CreateDir(child)))
		return 1;
	UnLock(lock);
	if (!SetProtection(dir, FIBF_READ | FIBF_WRITE | FIBF_EXECUTE))
		return 1;
	lock = Lock(child, ACCESS_READ);
	kept = !lock && IoErr() == ERROR_READ_PROTECTED && !cleanup_stale(child, LDF_VOLUMES);
	if (lock)
		UnLock(lock);
	if (!SetProtection(dir, 0) || !DeleteFile(child))
		return 1;
	missing = cleanup_stale(child, LDF_VOLUMES);
	DeleteFile(dir);
	printf("inaccessible kept %d, missing discarded %d\n", kept, missing);
	printf("result: %s\n", kept && missing ? "PASS" : "FAIL");
	return !(kept && missing);
}
