/* Directory Opus 5, AxRT (Linux) port. */
#include "dopus.h"
#include <dopus/lister_priority.h>
#include "linux_wake.h"
#include "linux_wake_host.h"

static struct SignalSemaphore wake_lock;
static struct MinList wakes;
static int wake_state;	// 0 off, 1 the process waits, 2 it ended

static void wake_proc(void)
{
	void *news;

	while ((news = wakehost_wait()))
	{
		// A waiter that went away in the meantime is no longer in the list
		ObtainSemaphoreShared(&wake_lock);
		for (struct LinuxWake *wake = (struct LinuxWake *)wakes.mlh_Head; wake->node.mln_Succ;
			 wake = (struct LinuxWake *)wake->node.mln_Succ)
			if (wake == news)
				Signal(wake->port->mp_SigTask, 1 << wake->port->mp_SigBit);
		ReleaseSemaphore(&wake_lock);
	}
	__atomic_store_n(&wake_state, 2, __ATOMIC_RELEASE);
}

void linux_wake_init(void)
{
	InitSemaphore(&wake_lock);
	NewList((struct List *)&wakes);
	if (!wakehost_start())
		return;
	__atomic_store_n(&wake_state, 1, __ATOMIC_RELEASE);
	if (!CreateNewProcTags(NP_Entry,
						   (IPTR)wake_proc,
						   NP_Name,
						   (IPTR) "dopus_wake",
						   NP_StackSize,
						   16384,
						   NP_Priority,
						   LISTER_PRI_LINUX,
						   TAG_END))
		__atomic_store_n(&wake_state, 0, __ATOMIC_RELEASE);
}

void linux_wake_cleanup(void)
{
	if (__atomic_load_n(&wake_state, __ATOMIC_ACQUIRE) != 1)
		return;
	wakehost_stop();
	for (short tries = 0; tries < 100 && __atomic_load_n(&wake_state, __ATOMIC_ACQUIRE) == 1; ++tries)
		Delay(1);
}

BOOL linux_wake_add(struct LinuxWake *wake, int fd, struct MsgPort *port)
{
	BOOL added;

	if (fd < 0 || __atomic_load_n(&wake_state, __ATOMIC_ACQUIRE) != 1)
		return FALSE;
	wake->fd = fd;
	wake->port = port;
	ObtainSemaphore(&wake_lock);
	if ((added = wakehost_add(fd, wake)))
		AddTail((struct List *)&wakes, (struct Node *)&wake->node);
	else
		wake->port = NULL;
	ReleaseSemaphore(&wake_lock);
	return added;
}

void linux_wake_remove(struct LinuxWake *wake)
{
	if (!wake->port)
		return;
	ObtainSemaphore(&wake_lock);
	wakehost_remove(wake->fd);
	Remove((struct Node *)&wake->node);
	wake->port = NULL;
	ReleaseSemaphore(&wake_lock);
}
