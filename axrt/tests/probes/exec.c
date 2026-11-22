/* AxRuntime exec probe: parallel list changes, message and timer
   races, task lookup and stack size, and the global Forbid() lock.
   Each test prints PASS or FAIL; the last line is the summary. */
#define _GNU_SOURCE /* pthread_getattr_np */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <exec/semaphores.h>
#include <exec/resident.h>
#include <devices/timer.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>

static int fails;
static struct Task *mainTask;

static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void busy_ms(int ms)
{
	long long end = now_ms() + ms;
	while (now_ms() < end)
		;
}

static void result(const char *name, int ok, const char *detail)
{
	printf("%-28s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	fflush(stdout);
	if (!ok)
		fails++;
}

/* Start a process and wait until all workers signalled CTRL_F when done */
static struct Task *start(void (*entry)(void), const char *name, IPTR stack)
{
	if (stack)
		return (struct Task *)CreateNewProcTags(NP_Entry, (IPTR)entry, NP_Name, (IPTR)name, NP_StackSize, stack, TAG_END);
	return (struct Task *)CreateNewProcTags(NP_Entry, (IPTR)entry, NP_Name, (IPTR)name, TAG_END);
}


static volatile int done_count;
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

static int list_ok(struct List *l, int *count)
{
	struct Node *n, *prev = (struct Node *)&l->lh_Head;
	int c = 0;
	for (n = l->lh_Head; n->ln_Succ; n = n->ln_Succ)
	{
		if (n->ln_Pred != prev || ++c > 100000)
			return 0;
		prev = n;
	}
	if (l->lh_TailPred != prev)
		return 0;
	*count = c;
	return 1;
}

/* ---- T1 ports ---- */
#define ITER 20000
static void port_worker(void)
{
	char name[32];
	int i;
	snprintf(name, sizeof(name), "probe.port.%p", (void *)FindTask(NULL));
	for (i = 0; i < ITER; i++)
	{
		struct MsgPort *p = CreateMsgPort();
		if (!p)
			continue;
		p->mp_Node.ln_Name = name;
		p->mp_Node.ln_Pri = 0;
		AddPort(p);
		if (FindPort(name) != p)
			__atomic_add_fetch(&fails, 1, __ATOMIC_SEQ_CST);
		RemPort(p);
		DeleteMsgPort(p);
	}
	done();
}

/* ---- T2 semaphores ---- */
static struct SignalSemaphore counter_sem;
static volatile long counter;
static void sem_worker(void)
{
	char name[32];
	struct SignalSemaphore s;
	int i;
	snprintf(name, sizeof(name), "probe.sem.%p", (void *)FindTask(NULL));
	memset(&s, 0, sizeof(s));
	s.ss_Link.ln_Name = name;
	for (i = 0; i < ITER; i++)
	{
		AddSemaphore(&s);
		if (FindSemaphore(name) != &s)
			__atomic_add_fetch(&fails, 1, __ATOMIC_SEQ_CST);
		RemSemaphore(&s);
		if (i & 1)
			ObtainSemaphore(&counter_sem);
		else
			ObtainSemaphoreShared(&counter_sem), ReleaseSemaphore(&counter_sem), ObtainSemaphore(&counter_sem);
		counter++;
		ReleaseSemaphore(&counter_sem);
	}
	done();
}

/* ---- T3 resources ---- */
static void res_worker(void)
{
	char name[32];
	struct Library lib;
	int i;
	snprintf(name, sizeof(name), "probe.res.%p", (void *)FindTask(NULL));
	memset(&lib, 0, sizeof(lib));
	lib.lib_Node.ln_Name = name;
	lib.lib_Node.ln_Type = NT_RESOURCE;
	for (i = 0; i < ITER; i++)
	{
		AddResource(&lib);
		if (OpenResource(name) != &lib)
			__atomic_add_fetch(&fails, 1, __ATOMIC_SEQ_CST);
		RemResource(&lib);
	}
	done();
}

/* ---- T4 message ping-pong ---- */
static struct MsgPort *volatile pong_port;
static void pong(void)
{
	struct MsgPort *p = CreateMsgPort();
	struct Message *m;
	int n = 0;
	pong_port = p;
	Signal(mainTask, SIGBREAKF_CTRL_E);
	while (n < 100000)
	{
		WaitPort(p);
		while ((m = GetMsg(p)))
		{
			n++;
			ReplyMsg(m);
		}
	}
	pong_port = NULL;
	DeleteMsgPort(p);
	done();
}

/* ---- T5 timer CheckIO/WaitIO ---- */
static int timer_test(char *detail)
{
	struct MsgPort *port = CreateMsgPort();
	struct timerequest *tr[4];
	int i, completed = 0, ok = 1;
	tr[0] = (struct timerequest *)CreateIORequest(port, sizeof(struct timerequest));
	if (OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)tr[0], 0))
	{
		strcpy(detail, "no timer.device");
		return 0;
	}
	for (i = 1; i < 4; i++)
	{
		tr[i] = (struct timerequest *)CreateIORequest(port, sizeof(struct timerequest));
		*tr[i] = *tr[0];
		tr[i]->tr_node.io_Message.mn_ReplyPort = port;
	}
	for (i = 0; i < 4; i++)
	{
		tr[i]->tr_node.io_Command = TR_ADDREQUEST;
		tr[i]->tr_time.tv_secs = 0;
		tr[i]->tr_time.tv_micro = 100 + i * 300;
		SendIO((struct IORequest *)tr[i]);
	}
	while (completed < 3000)
	{
		int any = 0;
		for (i = 0; i < 4; i++)
		{
			if (CheckIO((struct IORequest *)tr[i]))
			{
				WaitIO((struct IORequest *)tr[i]);
				completed++;
				any = 1;
				tr[i]->tr_time.tv_secs = 0;
				tr[i]->tr_time.tv_micro = 100 + (completed % 7) * 150;
				SendIO((struct IORequest *)tr[i]);
			}
		}
		if (!any)
			Wait(1 << port->mp_SigBit);
	}
	for (i = 0; i < 4; i++)
	{
		if (!CheckIO((struct IORequest *)tr[i]))
			AbortIO((struct IORequest *)tr[i]);
		WaitIO((struct IORequest *)tr[i]);
	}
	{
		int c = -1;
		if (!list_ok(&port->mp_MsgList, &c) || c != 0)
			ok = 0;
		sprintf(detail, "%d completions, %d left on port", completed, c);
	}
	CloseDevice((struct IORequest *)tr[0]);
	for (i = 0; i < 4; i++)
		DeleteIORequest((struct IORequest *)tr[i]);
	DeleteMsgPort(port);
	return ok;
}

/* ---- T6 FindTask of a running task ---- */
static volatile int spin_stop;
static void spinner(void)
{
	while (!spin_stop)
		;
	done();
}

/* ---- T7 NP_StackSize ---- */
static volatile size_t seen_stack;
static void stack_report(void)
{
	pthread_attr_t a;
	size_t sz = 0;
	pthread_getattr_np(pthread_self(), &a);
	pthread_attr_getstacksize(&a, &sz);
	pthread_attr_destroy(&a);
	seen_stack = sz;
	done();
}

/* ---- T8 Forbid ---- */
static struct MsgPort *volatile fport;
static volatile int phase;
static volatile long long t_mark;
static void forbid_waitport(void)
{
	struct MsgPort *p = CreateMsgPort();
	fport = p;
	Forbid();
	Signal(mainTask, SIGBREAKF_CTRL_E);
	WaitPort(p);
	GetMsg(p);
	Permit();
	fport = NULL;
	DeleteMsgPort(p);
	done();
}

static void forbid_nested(void)
{
	Forbid();
	Forbid();
	Signal(mainTask, SIGBREAKF_CTRL_E);
	Wait(SIGBREAKF_CTRL_C);
	t_mark = now_ms();
	busy_ms(200);
	Permit();
	busy_ms(200);
	Permit();
	done();
}

static void forbid_setsig(void)
{
	Forbid();
	SetSignal(SIGBREAKF_CTRL_D, SIGBREAKF_CTRL_D);
	Signal(mainTask, SIGBREAKF_CTRL_E);
	Wait(SIGBREAKF_CTRL_D);
	t_mark = now_ms();
	busy_ms(300);
	Permit();
	done();
}

static volatile int wakes;
static void forbid_waker_target(void)
{
	int i;
	for (i = 0; i < 2000; i++)
	{
		Signal(mainTask, SIGBREAKF_CTRL_E);
		Wait(SIGBREAKF_CTRL_C);
		wakes++;
	}
	done();
}

static void forbid_exit(void)
{
	Forbid();
	done();
	/* returns in Forbid() */
}

static struct List shared_list;
static volatile long list_ops;
static void forbid_list(void)
{
	struct Node n;
	int i;
	for (i = 0; i < 100000; i++)
	{
		Forbid();
		AddTail(&shared_list, &n);
		list_ops++;
		Remove(&n);
		Permit();
	}
	done();
}

int main(void)
{
	char detail[128];
	int i, c;
	long long t0;

	mainTask = FindTask(NULL);
	setvbuf(stdout, NULL, _IOLBF, 0);

	/* T1-T3 */
	for (i = 0; i < 4; i++)
		start(port_worker, "probe-port", 0);
	wait_all(4);
	c = -1;
	result("ports parallel", list_ok(&SysBase->PortList, &c) && fails == 0, NULL);

	InitSemaphore(&counter_sem);
	for (i = 0; i < 4; i++)
		start(sem_worker, "probe-sem", 0);
	wait_all(4);
	sprintf(detail, "counter %ld of %d", counter, 4 * ITER);
	result("semaphores parallel", list_ok(&SysBase->SemaphoreList, &c) && counter == 4 * ITER, detail);

	for (i = 0; i < 4; i++)
		start(res_worker, "probe-res", 0);
	wait_all(4);
	result("resources parallel", list_ok(&SysBase->ResourceList, &c), NULL);

	/* T4 */
	{
		struct MsgPort *reply = CreateMsgPort();
		struct Message msgs[3];
		int sent = 0, got = 0, j;
		start(pong, "probe-pong", 0);
		Wait(SIGBREAKF_CTRL_E);
		for (j = 0; j < 3; j++)
		{
			memset(&msgs[j], 0, sizeof(msgs[j]));
			msgs[j].mn_ReplyPort = reply;
			msgs[j].mn_Length = sizeof(struct Message);
			PutMsg(pong_port, &msgs[j]);
			sent++;
		}
		while (got < 100000)
		{
			struct Message *m;
			WaitPort(reply);
			while ((m = GetMsg(reply)))
			{
				if (m->mn_Node.ln_Type != NT_REPLYMSG)
					fails++;
				got++;
				if (sent < 100000)
				{
					PutMsg(pong_port, m);
					sent++;
				}
			}
		}
		wait_all(1);
		sprintf(detail, "%d replies", got);
		result("message ping-pong", list_ok(&reply->mp_MsgList, &c) && c == 0, detail);
		DeleteMsgPort(reply);
	}

	/* T5 */
	result("timer CheckIO/WaitIO", timer_test(detail), detail);

	/* T6 */
	spin_stop = 0;
	start(spinner, "probe-spinner", 0);
	Delay(10);
	{
		struct Task *t = FindTask("probe-spinner");
		spin_stop = 1;
		wait_all(1);
		result("FindTask running task", t != NULL, NULL);
	}

	/* T7 */
	start(stack_report, "probe-stack-big", 32 << 20);
	wait_all(1);
	sprintf(detail, "%zu bytes for 32 MiB", (size_t)seen_stack);
	result("NP_StackSize large", seen_stack >= (32u << 20), detail);
	start(stack_report, "probe-stack-small", 4096);
	wait_all(1);
	sprintf(detail, "%zu bytes for 4 KiB", (size_t)seen_stack);
	result("NP_StackSize small", seen_stack >= (1u << 20), detail);

	/* T8 Forbid */
	start(forbid_waitport, "probe-f-waitport", 0);
	Wait(SIGBREAKF_CTRL_E);
	Delay(5);
	t0 = now_ms();
	Forbid();
	Permit();
	sprintf(detail, "main Forbid() after %lld ms", now_ms() - t0);
	result("Forbid + WaitPort", now_ms() - t0 < 1000, detail);
	{
		struct Message m;
		memset(&m, 0, sizeof(m));
		PutMsg(fport, &m);
		wait_all(1);
	}

	start(forbid_nested, "probe-f-nested", 0);
	Wait(SIGBREAKF_CTRL_E);
	Signal(FindTask("probe-f-nested"), SIGBREAKF_CTRL_C);
	Delay(2);
	Forbid();
	t0 = now_ms();
	Permit();
	wait_all(1);
	sprintf(detail, "main got Forbid() %lld ms after the waker resumed", t0 - t_mark);
	result("nested Forbid after Wait", t0 - t_mark >= 350, detail);

	start(forbid_setsig, "probe-f-setsig", 0);
	Wait(SIGBREAKF_CTRL_E);
	Forbid();
	t0 = now_ms();
	Permit();
	wait_all(1);
	sprintf(detail, "main got Forbid() %lld ms after Wait() returned", t0 - t_mark);
	result("Wait with set signal", t0 - t_mark >= 250, detail);

	{
		struct Task *t = start(forbid_waker_target, "probe-f-waker", 0);
		for (i = 0; i < 2000; i++)
		{
			Wait(SIGBREAKF_CTRL_E);
			Forbid();
			Signal(t, SIGBREAKF_CTRL_C);
			if ((i % 100) == 0)
				busy_ms(1);
			Permit();
		}
		wait_all(1);
		sprintf(detail, "%d wakeups", wakes);
		result("Signal in Forbid", wakes == 2000, detail);
	}

	start(forbid_exit, "probe-f-exit", 0);
	wait_all(1);
	Delay(5);
	t0 = now_ms();
	Forbid();
	Permit();
	sprintf(detail, "%lld ms", now_ms() - t0);
	result("task ends in Forbid", now_ms() - t0 < 1000, detail);

	NEWLIST(&shared_list);
	for (i = 0; i < 4; i++)
		start(forbid_list, "probe-f-list", 0);
	wait_all(4);
	sprintf(detail, "%ld operations", list_ops);
	result("list under Forbid", list_ok(&shared_list, &c) && c == 0 && list_ops == 400000, detail);

	Permit(); /* without Forbid(): reported with AXRT_FORBID_DIAG */

	printf("result: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}
