/* WaitSelect() of bsdsocket.library, as the FTP module waits for a server: a
   signal outside the mask does not end it, a timeout takes its time and
   leaves empty sets, a signal of the mask and data end it at once. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/socket.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>

struct Library *SocketBase;
static int failures;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

static LONG ticks(void)
{
	struct DateStamp now;

	DateStamp(&now);
	return now.ds_Minute * 60 * TICKS_PER_SECOND + now.ds_Tick;
}

static struct
{
	int result, readable;
	ULONG signals;
	LONG ticks;
} wait;

// Wait for data or CTRL-D for at most a second
static void wait_a_second(int fd)
{
	struct timeval timeout = {0};
	fd_set readable;

	timeout.tv_secs = 1;
	FD_ZERO(&readable);
	FD_SET(fd, &readable);
	wait.signals = SIGBREAKF_CTRL_D;
	wait.ticks = ticks();
	wait.result = WaitSelect(fd + 1, &readable, NULL, NULL, &timeout, &wait.signals);
	wait.ticks = ticks() - wait.ticks;
	wait.readable = FD_ISSET(fd, &readable) != 0;
	printf("result %d, readable %d, signals 0x%x, %d ticks\n",
		   wait.result,
		   wait.readable,
		   (unsigned int)wait.signals,
		   (int)wait.ticks);
}

int main(void)
{
	struct sockaddr_in address;
	LONG length = sizeof(address);
	int fd;

	if (!(SocketBase = OpenLibrary("bsdsocket.library", 0)))
	{
		puts("no bsdsocket.library");
		return 1;
	}
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	check(fd >= 0 && !bind(fd, (struct sockaddr *)&address, sizeof(address)) &&
			  !getsockname(fd, (struct sockaddr *)&address, &length),
		  "a socket of the loopback address");

	wait_a_second(fd);
	check(!wait.result && wait.ticks >= TICKS_PER_SECOND * 9 / 10, "the timeout takes its time");
	check(!wait.readable, "and leaves an empty set");

	Signal(FindTask(NULL), SIGBREAKF_CTRL_F);
	wait_a_second(fd);
	check(!wait.result && wait.ticks >= TICKS_PER_SECOND * 9 / 10, "a signal outside the mask does not end the wait");
	check(!wait.signals && SetSignal(0, SIGBREAKF_CTRL_F) & SIGBREAKF_CTRL_F, "and stays set");

	Signal(FindTask(NULL), SIGBREAKF_CTRL_D);
	wait_a_second(fd);
	check(wait.signals == SIGBREAKF_CTRL_D && wait.ticks < TICKS_PER_SECOND / 2 && !wait.readable,
		  "a signal of the mask ends it");

	sendto(fd, "x", 1, 0, (struct sockaddr *)&address, sizeof(address));
	wait_a_second(fd);
	check(wait.result == 1 && wait.readable && !wait.signals && wait.ticks < TICKS_PER_SECOND / 2, "data ends it");

	CloseSocket(fd);
	CloseLibrary(SocketBase);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
