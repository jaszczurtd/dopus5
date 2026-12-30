/* AxRuntime probe of IPC_Launch and IPC_SafeCommand. A script must be
   able to distinguish an unsent command from a zero reply (WAIT QUICK). */
#include <proto/exec.h>
#include <proto/dos.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <dopus/stack.h>
#include <stdio.h>

struct Library *DOpusBase;
static struct ListLock workers;
static int fails;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		fails++;
}

static void reply_zero(void)
{
	IPCData *ipc = IPC_ProcStartup(NULL, NULL);
	IPCMessage *msg;

	if (!ipc)
		return;
	WaitPort(ipc->command_port);
	msg = (IPCMessage *)GetMsg(ipc->command_port);
	*(int *)msg->data = 1;
	msg->command = 0;
	// Removing the IPC needs the list exclusively before the reply.
	IPC_Free(ipc);
	IPC_Reply(msg);
}

static int launch(IPCData **ipc)
{
	return IPC_Launch(&workers, ipc, "ipc probe", (IPTR)reply_zero, STACK_DEFAULT, 0, (struct Library *)DOSBase);
}

static int take_signals(BYTE *signals)
{
	int count = 0;

	while (count < 32 && (signals[count] = AllocSignal(-1)) >= 0)
		count++;
	return count;
}

static void free_signals(BYTE *signals, int count)
{
	while (count)
		FreeSignal(signals[--count]);
}

static void no_reply_signal(void)
{
	BYTE signals[32];
	int count = take_signals(signals), started;
	IPCData *ipc;

	started = launch(&ipc);
	free_signals(signals, count);
	check("without a reply port the parent starts no worker", !started && !ipc && IsListEmpty(&workers.list));
}

static void unsent(void)
{
	IPCData ipc = {0};
	BYTE signals[32];
	int count;
	IPTR result;

	ipc.command_port = CreateMsgPort();
	if (!ipc.command_port)
	{
		check("command port", 0);
		return;
	}
	count = take_signals(signals);
	result = IPC_Command(&ipc, IPC_ACTIVATE, 0, NULL, NULL, REPLY_NO_PORT_IPC);
	free_signals(signals, count);
	check("without a reply port a command that wants one is not sent",
		  !result && IsListEmpty(&ipc.command_port->mp_MsgList));
	ipc.flags = IPCF_INVALID;
	AddTail(&workers.list, (struct Node *)&ipc.node);
	result = IPC_SafeCommand(&ipc, IPC_ACTIVATE, 0, NULL, NULL, REPLY_NO_PORT, &workers);
	check("listed but invalid IPC returns -1 before waiting", result == (IPTR)-1);
	check("an asynchronous send to that IPC fails", !IPC_Command(&ipc, IPC_ACTIVATE, 0, NULL, NULL, NULL));
	check("neither command reached the port", IsListEmpty(&ipc.command_port->mp_MsgList));
	Remove((struct Node *)&ipc.node);
	DeleteMsgPort(ipc.command_port);
}

int main(void)
{
	IPCData *ipc;
	BPTR lock;
	IPTR result;
	int received = 0;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock((STRPTR) "DOpus5", lock) ||
		!(DOpusBase = OpenLibrary((STRPTR) "DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	InitListLock(&workers, NULL);
	no_reply_signal();
	unsent();
	if (launch(&ipc))
	{
		result = IPC_SafeCommand(ipc, IPC_ACTIVATE, 0, &received, NULL, REPLY_NO_PORT, &workers);
		check("the worker can leave the list and reply with zero", received && !result && IsListEmpty(&workers.list));
	}
	else
		check("the worker starts with a reply port", 0);
	CloseLibrary(DOpusBase);
	AssignLock((STRPTR) "DOpus5", 0);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
