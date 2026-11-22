/* AxRuntime probe: GetSysTime() and GetUpTime() never go back while the
   timer tick updates the time in its own thread. Four tasks read both in a
   loop for 10 s and count readings older than the one before. */
#include <proto/exec.h>
#include <proto/timer.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <stdio.h>
#include <time.h>
#include <string.h>

struct Device *TimerBase;
static struct Task *mainTask;
static volatile int done_count;
static volatile long back_sys, back_up, reads;

static double now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static int older(struct timeval *a, struct timeval *b)
{
	return a->tv_secs < b->tv_secs || (a->tv_secs == b->tv_secs && a->tv_micro < b->tv_micro);
}

static void reader(void)
{
	struct timeval last_sys, last_up, tv;
	double stop = now() + 10.0;
	long n = 0;

	memset(&last_sys, 0, sizeof(last_sys));
	memset(&last_up, 0, sizeof(last_up));

	while (now() < stop)
	{
		GetSysTime(&tv);
		if (older(&tv, &last_sys))
			__atomic_add_fetch(&back_sys, 1, __ATOMIC_RELAXED);
		last_sys = tv;
		GetUpTime(&tv);
		if (older(&tv, &last_up))
			__atomic_add_fetch(&back_up, 1, __ATOMIC_RELAXED);
		last_up = tv;
		n++;
	}
	__atomic_add_fetch(&reads, n, __ATOMIC_RELAXED);
	__atomic_add_fetch(&done_count, 1, __ATOMIC_SEQ_CST);
	Signal(mainTask, SIGBREAKF_CTRL_F);
}

int main(void)
{
	struct MsgPort *port = CreateMsgPort();
	struct timerequest *tr = (struct timerequest *)CreateIORequest(port, sizeof(*tr));
	int i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	mainTask = FindTask(NULL);
	if (!tr || OpenDevice("timer.device", UNIT_MICROHZ, &tr->tr_node, 0))
		return 20;
	TimerBase = tr->tr_node.io_Device;
	for (i = 0; i < 4; i++)
		NewCreateTask(TASKTAG_PC, (IPTR)reader, TASKTAG_NAME, (IPTR)"time-reader", TAG_END);
	while (__atomic_load_n(&done_count, __ATOMIC_SEQ_CST) < 4)
		Wait(SIGBREAKF_CTRL_F);
	printf("reads %ld, GetSysTime back %ld, GetUpTime back %ld\n", reads, back_sys, back_up);
	printf("result: %s\n", (back_sys || back_up) ? "FAIL" : "PASS");
	CloseDevice(&tr->tr_node);
	DeleteIORequest((struct IORequest *)tr);
	DeleteMsgPort(port);
	return (back_sys || back_up) ? 1 : 0;
}
