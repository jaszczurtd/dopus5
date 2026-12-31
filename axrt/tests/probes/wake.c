/* The process that waits for descriptors of Linux on behalf of the listers
   (Program/linux_wake.c): a task gets the signal of its port, without a
   message, as soon as something came in on its descriptor, for each time
   something came and for no other descriptor, until it no longer waits. */
#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include "../../../source/Program/linux_wake.h"

// glibc: a descriptor that has something to read from each write on
extern int eventfd(unsigned int count, int flags);
extern int eventfd_write(int fd, unsigned long count);
extern int close(int fd);

static int failures;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

// Ticks until the port has its signal, which is taken; 50 without one
static int signalled(struct MsgPort *port)
{
	int ticks = 0;

	while (!(SetSignal(0, 1 << port->mp_SigBit) & (1 << port->mp_SigBit)) && ticks < 50)
	{
		Delay(1);
		++ticks;
	}
	return ticks;
}

int main(void)
{
	struct MsgPort *port = CreateMsgPort(), *other = CreateMsgPort();
	struct LinuxWake wake = {0}, other_wake = {0};
	int fd = eventfd(0, 0), other_fd = eventfd(0, 0);
	int in_time = 0;

	check(!linux_wake_add(&wake, fd, port), "without the process nobody waits");
	linux_wake_remove(&wake);

	linux_wake_init();
	check(FindTask("dopus_wake") != NULL, "the process runs");
	check(!linux_wake_add(&wake, -1, port), "a descriptor that is none is refused");
	check(linux_wake_add(&wake, fd, port) && linux_wake_add(&other_wake, other_fd, other), "two tasks wait");
	// The descriptors take bytes from the start
	signalled(port);
	signalled(other);
	check(signalled(port) == 50, "no signal while nothing comes in");

	for (int n = 0; n < 5; ++n)
	{
		eventfd_write(fd, 1);
		in_time += signalled(port) < 10;
	}
	printf("%d of 5 in time\n", in_time);
	check(in_time == 5, "the signal comes at once, each time something came in");
	check(!GetMsg(port), "it comes without a message");
	check(signalled(other) == 50, "the other port gets none");

	linux_wake_remove(&wake);
	eventfd_write(fd, 1);
	eventfd_write(other_fd, 1);
	check(signalled(other) < 10 && signalled(port) == 50, "a task that no longer waits gets no signal");
	linux_wake_remove(&other_wake);

	linux_wake_cleanup();
	Delay(5);
	check(!FindTask("dopus_wake"), "the process ends");
	check(!linux_wake_add(&wake, fd, port), "nobody waits after it");
	close(fd);
	close(other_fd);
	DeleteMsgPort(port);
	DeleteMsgPort(other);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures ? RETURN_FAIL : RETURN_OK;
}
