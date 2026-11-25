/* AxRuntime probe: a process whose current directory is deleted (on Linux
   another program can delete a directory that a lock holds) can still start
   processes, which get a copy of that current directory. CreateNewProc() used
   to open the directory again by its path, failed, and started nothing; a
   DOpus lister on a deleted directory could then run no function. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <string.h>

static struct Task *parent;
static volatile int child_ran;

static void child(void)
{
	child_ran = 1;
	Signal(parent, SIGBREAKF_CTRL_F);
}

int main(void)
{
	char path[64];
	BPTR lock, old;
	struct Process *proc;
	int failed = 0, deleted;

	parent = FindTask(NULL);
	snprintf(path, sizeof(path), "T:curdir-probe-%lx", (unsigned long)(IPTR)parent);
	if (!(lock = CreateDir(path)))
	{
		printf("FAIL cannot make %s (IoErr %ld)\nresult: FAIL\n", path, (long)IoErr());
		return 20;
	}
	old = CurrentDir(lock);

	deleted = DeleteFile(path);
	printf(
		"%s the current directory is deleted (IoErr %ld)\n", deleted ? "PASS" : "FAIL", deleted ? 0L : (long)IoErr());
	if (!deleted)
		failed++;

	SetSignal(0, SIGBREAKF_CTRL_F);
	proc = CreateNewProcTags(NP_Entry, (IPTR)child, NP_Name, (IPTR) "curdir child", TAG_END);
	if (proc)
		Wait(SIGBREAKF_CTRL_F);
	printf("%s a new process starts with a copy of that current directory (IoErr %ld)\n",
		   (proc && child_ran) ? "PASS" : "FAIL",
		   proc ? 0L : (long)IoErr());
	if (!proc || !child_ran)
		failed++;

	UnLock(CurrentDir(old));
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed ? 10 : 0;
}
