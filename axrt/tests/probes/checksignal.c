/* AxRuntime probe: CheckSignal() must not drop signals outside its mask that
   Signal() sets from another task at the same time. The main task spins in
   CheckSignal(CTRL_C) and acknowledges every CTRL_D it finds; a sender task
   sends CTRL_D and waits up to 50 ms for the acknowledgement; it stops after
   ROUNDS signals or 30 s. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <stdio.h>
#include <time.h>

#define ROUNDS 20000

static struct Task *mainTask;
static volatile int acks, lost, sent, sender_done;

static double now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void sender(void)
{
	double stop = now() + 30.0;

	for (sent = 0; sent < ROUNDS && now() < stop; sent++)
	{
		int before = __atomic_load_n(&acks, __ATOMIC_ACQUIRE);
		double end = now() + 0.05;

		Signal(mainTask, SIGBREAKF_CTRL_D);
		while (__atomic_load_n(&acks, __ATOMIC_ACQUIRE) == before)
			if (now() > end)
			{
				lost++;
				break;
			}
	}
	__atomic_store_n(&sender_done, 1, __ATOMIC_RELEASE);
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	mainTask = FindTask(NULL);
	SetSignal(0, SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D);
	NewCreateTask(TASKTAG_PC, (IPTR)sender, TASKTAG_NAME, (IPTR)"ctrl-d-sender", TAG_END);
	while (!__atomic_load_n(&sender_done, __ATOMIC_ACQUIRE))
	{
		CheckSignal(SIGBREAKF_CTRL_C);
		if (SetSignal(0, SIGBREAKF_CTRL_D) & SIGBREAKF_CTRL_D)
			__atomic_add_fetch(&acks, 1, __ATOMIC_RELEASE);
	}
	printf("CTRL_D sent %d, acknowledged %d, lost %d\n", sent, acks, lost);
	printf("result: %s\n", lost ? "FAIL" : "PASS");
	return lost ? 1 : 0;
}
