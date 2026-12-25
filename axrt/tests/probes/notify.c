/* AxRuntime probe for RemoveNotifyRequest() on a shared port. A sender
   waiting in another process must get a reply even after the mask changes.
   Messages for other requests must survive identical masks and user data. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define WAIT_TICKS (5 * 50)

struct Library *DOpusBase;
static struct Task *main_task;
static BYTE done_signal = -1;
static int fails;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		fails++;
}

static void waiting_sender(void)
{
	SendNotifyMsg(DN_DOS_ACTION, 0, DNF_DOS_CREATEDIR, TRUE, (char *)"waited", 0);
	Signal(main_task, 1UL << done_signal);
}

static int port_count(struct MsgPort *port)
{
	struct Node *node;
	int count = 0;

	Forbid();
	for (node = port->mp_MsgList.lh_Head; node->ln_Succ; node = node->ln_Succ)
		count++;
	Permit();
	return count;
}

// wait_ticks: ticks until test() holds, up to WAIT_TICKS
static int wait_ticks(int (*test)(struct MsgPort *), struct MsgPort *port)
{
	int ticks;

	for (ticks = 0; ticks < WAIT_TICKS && !test(port); ticks++)
		Delay(1);
	return ticks;
}

static int has_one(struct MsgPort *port)
{
	return port_count(port) >= 1;
}

static int sender_done(struct MsgPort *port)
{
	(void)port;
	return (SetSignal(0, 0) & (1UL << done_signal)) != 0;
}

static int check_waiting_sender(struct MsgPort *port, int change_mask)
{
	struct Message *msg;
	APTR action_req, flush_req;
	int done;

	SetSignal(0, 1UL << done_signal);
	action_req = AddNotifyRequest(DN_DOS_ACTION, 0, port);
	flush_req = AddNotifyRequest(DN_FLUSH_MEM, 0, port);
	if (!action_req || !flush_req ||
		!CreateNewProcTags(NP_Entry, (IPTR)waiting_sender, NP_Name, (IPTR) "notify sender", TAG_DONE))
	{
		check("create requests and sender", 0);
		RemoveNotifyRequest(action_req);
		RemoveNotifyRequest(flush_req);
		return 1;
	}
	check("the waited message reaches the port", wait_ticks(has_one, port) < WAIT_TICKS);
	SendNotifyMsg(DN_DOS_ACTION, 0, DNF_DOS_DELETEFILE, FALSE, (char *)"unwaited", 0);
	SendNotifyMsg(DN_FLUSH_MEM, 0, 0, FALSE, 0, 0);
	check("three messages are in the port", port_count(port) == 3);

	if (change_mask)
		SetNotifyRequest(action_req, 0, DN_DOS_ACTION);
	RemoveNotifyRequest(action_req);
	done = wait_ticks(sender_done, port) < WAIT_TICKS;
	check(change_mask ? "sender gets its reply after clearing the mask" : "the waiting sender gets its reply", done);
	check("only the message of the other request stays", port_count(port) == 1);
	msg = GetMsg(port);
	check("that is the DN_FLUSH_MEM message", msg && ((DOpusNotify *)msg)->dn_Type == DN_FLUSH_MEM);
	if (msg)
		ReplyFreeMsg(msg);
	RemoveNotifyRequest(flush_req);
	while ((msg = GetMsg(port)))
		ReplyFreeMsg(msg);
	return done;
}

static void check_overlap(struct MsgPort *port, ULONG second_data)
{
	APTR first = AddNotifyRequest(DN_DOS_ACTION, 1, port);
	APTR second = AddNotifyRequest(DN_DOS_ACTION, second_data, port);
	struct FileInfoBlock fib = {0};
	DOpusNotify *msg;

	check("create two requests with the same mask", first && second);
	if (first && second)
	{
		fib.fib_Size = 123;
		SendNotifyMsg(DN_DOS_ACTION, 0, DNF_DOS_DELETEFILE, FALSE, (char *)"file", &fib);
		check("both requests received a message", port_count(port) == 2);
		RemoveNotifyRequest(first);
		first = 0;
		check(second_data == 1 ? "one message survives identical user data" : "only one message survives removal",
			  port_count(port) == 1);
		msg = (DOpusNotify *)GetMsg(port);
		check("the surviving message belongs to the second request", msg && msg->dn_UserData == second_data);
		check("the surviving message keeps its name", msg && !strcmp(msg->dn_Name, "file"));
		check("the file info is aligned and complete",
			  msg && msg->dn_Fib && (IPTR)msg->dn_Fib % __alignof__(struct FileInfoBlock) == 0 &&
				  msg->dn_Fib->fib_Size == 123);
		if (msg)
			ReplyFreeMsg((struct Message *)msg);
	}
	RemoveNotifyRequest(first);
	RemoveNotifyRequest(second);
}

int main(void)
{
	struct MsgPort *port;
	BPTR lock;
	int done;

	setvbuf(stdout, NULL, _IOLBF, 0);
	main_task = FindTask(0);
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock("DOpus5", lock))
	{
		printf("result: FAIL (no DOpus5 directory here)\n");
		return 1;
	}
	if (!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)) || (done_signal = AllocSignal(-1)) < 0 ||
		!(port = CreateMsgPort()))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	check_overlap(port, 2);
	check_overlap(port, 1);
	done = check_waiting_sender(port, FALSE) && check_waiting_sender(port, TRUE);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	fflush(stdout);

	// A sender still waiting would keep the process from ending
	if (!done)
		_exit(1);
	DeleteMsgPort(port);
	FreeSignal(done_signal);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	return fails != 0;
}
