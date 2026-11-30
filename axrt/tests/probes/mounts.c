/* AxRuntime probe: the mounts of the Linux file system as DOpus reads them
   (Include/dopus/linux_mounts.h: the device list, Disk Info, Format). For
   each AxRT name in MOUNTS_NAMES (separated by "|") the probe prints
   "<name>|<host path>|<type>|<source>|<mount point>" of the mount the name
   is on (RAM Disk: through dopus/LinuxRamDisk, set from AXRT_RAM_DIR as
   DOpus sets it); run-tests.sh compares the lines with findmnt. Ends with
   "result: PASS" when every name had a mount. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOPUS_AXRT 1
#include <dopus/linux_mounts.h>

int main(void)
{
	const char *names = getenv("MOUNTS_NAMES");
	char list[1024], *name, *next;
	int ok = 1;

	if (!names)
	{
		printf("result: FAIL (no MOUNTS_NAMES)\n");
		return 1;
	}
	// As DOpus does at its start (Program/linux_places.c)
	if (getenv("AXRT_RAM_DIR"))
		SetVar("dopus/LinuxRamDisk", getenv("AXRT_RAM_DIR"), -1, GVF_GLOBAL_ONLY);
	strncpy(list, names, sizeof(list) - 1);
	list[sizeof(list) - 1] = 0;
	for (name = list; name && *name; name = next)
	{
		char full[256], host[256], type[32], source[128], point[256];
		BPTR lock;

		if ((next = strchr(name, '|')))
			*next++ = 0;
		host[0] = type[0] = source[0] = point[0] = 0;
		if ((lock = Lock((STRPTR)name, ACCESS_READ)) && NameFromLock(lock, full, sizeof(full)) &&
			linux_mount_host_path(full, host, sizeof(host)) &&
			linux_mount_of(host, source, sizeof(source), type, sizeof(type), point, sizeof(point)))
			printf("%s|%s|%s|%s|%s\n", name, host, type, source, point);
		else
		{
			printf("%s|none\n", name);
			ok = 0;
		}
		if (lock)
			UnLock(lock);
	}
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
