/* AxRuntime probe: the task count DOpus5 shows on AxRT (dopus5.library
   L_GetStatistics(STATID_TASKCOUNT), read from ROOT:proc/self/status through
   the emul-handler) against the number of threads and of extra tasks. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-30s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

/* Same code as host_task_count() in dopus5.library */
static long host_task_count(void)
{
	char buf[2048], *p;
	LONG len = 0;
	BPTR file;

	if ((file = Open("ROOT:proc/self/status", MODE_OLDFILE)))
	{
		len = Read(file, buf, sizeof(buf) - 1);
		Close(file);
	}
	if (len <= 0)
		return 0;
	buf[len] = 0;
	return (p = strstr(buf, "\nThreads:")) ? atoi(p + 9) : 0;
}

/* The count once it stays the same for half a second: threads of the
   starting runtime may still end */
static long settled_task_count(void)
{
	long count = host_task_count(), now;
	int same = 0;

	for (int tries = 0; same < 5 && tries < 100; tries++)
	{
		Delay(5);
		now = host_task_count();
		same = now == count ? same + 1 : 0;
		count = now;
	}
	return count;
}

static volatile int stop;

static void idle_task(void)
{
	while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
		Delay(1);
}

int main(void)
{
	char detail[96];
	long before, during, after;
	int i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	before = settled_task_count();
	snprintf(detail, sizeof(detail), "%ld", before);
	result("count read", before > 1, detail);

	for (i = 0; i < 5; i++)
		NewCreateTask(TASKTAG_PC, (IPTR)idle_task, TASKTAG_NAME, (IPTR)"count-idle", TAG_END);
	during = settled_task_count();
	snprintf(detail, sizeof(detail), "%ld -> %ld", before, during);
	result("five more tasks", during == before + 5, detail);

	__atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
	after = settled_task_count();
	snprintf(detail, sizeof(detail), "%ld -> %ld", during, after);
	result("tasks ended", after == before, detail);

	printf("result: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}
