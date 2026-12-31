#ifndef DOPUS_LISTER_PRIORITY_H
#define DOPUS_LISTER_PRIORITY_H

#ifdef DOPUS_AXRT
	/* Linux: the priority of every lister, busy or not, of the function that
	   locks it (its locker), of the processes they start (IPC_Launch()) and
	   of the one that tells them of news from their helpers (linux_wake.c),
	   whatever the Environment says; DOpus gives no other process as much.
	   The highest below input.device (20), which feeds the listers their
	   input. AxRT queues the waiters of Forbid() by priority, and a priority
	   below 0 would make the thread nicer (exec_hostpri.c of AxRT) */
	#define LISTER_PRI_LINUX 19

	/* Linux: a priority of the main process, below the listers */
	#define BELOW_LISTER_PRI(pri) ((pri) < LISTER_PRI_LINUX ? (pri) : LISTER_PRI_LINUX - 1)
#endif

#endif
