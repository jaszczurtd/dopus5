/* AxRuntime probe: Forbid() waiters queue by ln_Pri, ln_Pri as thread nice
   (when the runtime maps it, a thread must also come back from it).
   Usage: priority (DISPLAY must be set, as for every AxRT program) */
#include <proto/exec.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>
#include <unistd.h>

static int fails;
static struct Task *mainTask;
static char order[8];
static volatile int order_len;
static volatile int done_count;
static volatile int nice_val[8];

static void result(const char *name, int ok, const char *detail)
{
	printf("%-30s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

/* Host sleep: Delay()/Wait() would let go of the Forbid() lock */
static void host_sleep_ms(int ms)
{
	struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
	nanosleep(&ts, NULL);
}

static void done(void)
{
	__atomic_add_fetch(&done_count, 1, __ATOMIC_SEQ_CST);
	Signal(mainTask, SIGBREAKF_CTRL_F);
}

static void wait_all(int n)
{
	while (__atomic_load_n(&done_count, __ATOMIC_SEQ_CST) < n)
		Wait(SIGBREAKF_CTRL_F);
	done_count = 0;
	SetSignal(0, SIGBREAKF_CTRL_F);
}

/* Takes the Forbid() lock and notes its letter (the task name) */
static void enter_forbid(void)
{
	struct Task *me = FindTask(NULL);

	Forbid();
	order[order_len++] = me->tc_Node.ln_Name[0];
	Permit();
	done();
}

static struct Task *task(void (*entry)(void), const char *name, LONG pri)
{
	return NewCreateTask(TASKTAG_PC, (IPTR)entry, TASKTAG_NAME, (IPTR)name, TASKTAG_PRI, pri, TAG_END);
}

static void queue_test(const char *label, const char *first, LONG pri1, const char *second, LONG pri2,
					   const char *expect)
{
	char detail[64];

	order_len = 0;
	memset(order, 0, sizeof(order));
	Forbid();
	task(enter_forbid, first, pri1);
	host_sleep_ms(300); /* first one queues */
	task(enter_forbid, second, pri2);
	host_sleep_ms(300);
	Permit();
	wait_all(2);
	snprintf(detail, sizeof(detail), "order %s, expected %s", order, expect);
	result(label, !strcmp(order, expect), detail);
}

/* Reports its own nice value each time main sends CTRL_E */
static void nice_reporter(void)
{
	int i;

	nice_val[0] = getpriority(PRIO_PROCESS, 0);
	done();
	for (i = 1; i < 5; i++)
	{
		Wait(SIGBREAKF_CTRL_E);
		nice_val[i] = getpriority(PRIO_PROCESS, 0);
		done();
	}
}

static int clamp19(int v)
{
	return v > 19 ? 19 : v;
}

int main(void)
{
	char detail[128];
	struct Task *t;
	struct rlimit rl;
	int base, on, i;
	static const LONG pris[5] = {-3, -5, 0, -25, 4};
	int expect[5];

	mainTask = FindTask(NULL);
	setvbuf(stdout, NULL, _IOLBF, 0);

	queue_test("higher ln_Pri first", "Low", -5, "High", 5, "HL");
	queue_test("same ln_Pri in arrival order", "A", 0, "B", 0, "AB");
	queue_test("lower ln_Pri waits", "High", 3, "Low", -3, "HL");

	/* nice mapping: the runtime turns it on only when a thread can come back
	   to the start value (RLIMIT_NICE, or root with CAP_SYS_NICE); the nice
	   value at task start tells which way it went */
	base = getpriority(PRIO_PROCESS, 0);
	t = task(nice_reporter, "Nice", pris[0]);
	wait_all(1);
	for (i = 1; i < 5; i++)
	{
		SetTaskPri(t, pris[i]);
		Signal(t, SIGBREAKF_CTRL_E);
		wait_all(1);
	}
	on = nice_val[0] != base;
	if (getrlimit(RLIMIT_NICE, &rl) != 0)
		rl.rlim_cur = 0;
	printf("start nice %d, euid %d, RLIMIT_NICE %ld, mapping %s\n", base, (int)geteuid(), (long)rl.rlim_cur,
		   on ? "on" : "off");
	for (i = 0; i < 5; i++)
		expect[i] = on ? clamp19(base + (pris[i] < 0 ? -pris[i] : 0)) : base;
	for (i = 0; i < 5; i++)
	{
		snprintf(detail, sizeof(detail), "ln_Pri %ld: nice %d, expected %d", (long)pris[i], nice_val[i], expect[i]);
		result(i == 0 ? "nice at task start" : "nice after SetTaskPri", nice_val[i] == expect[i], detail);
	}
	snprintf(detail, sizeof(detail), "nice %d", getpriority(PRIO_PROCESS, 0));
	result("main thread untouched", getpriority(PRIO_PROCESS, 0) == base, detail);

	printf("result: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}
