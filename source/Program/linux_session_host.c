/*

Directory Opus 5
AxRT (Linux) port: signals and mounts of the Linux session

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; linux_session.c sees these functions through
 * linux_session_host.h. The session manager ends programs with SIGTERM at
 * logout, and a terminal sends SIGINT. The handler only writes the signal
 * number into a pipe (async-signal-safe); a DOpus task reads it and asks the
 * main process to quit the usual way. The same task learns about mounted and
 * unmounted media: /proc/self/mounts reports a change of the mount table to
 * poll() as POLLPRI.
 */

#define _GNU_SOURCE /* pipe2 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "linux_session_host.h"

static int fds[2] = {-1, -1};
static int mounts_fd = -1;

static void handler(int sig)
{
	int saved = errno;
	unsigned char b = (unsigned char)sig;
	ssize_t r = write(fds[1], &b, 1);

	(void)r;
	errno = saved;
}

int session_host_init(void)
{
	static const int sigs[] = {SIGTERM, SIGINT, SIGHUP};
	struct sigaction sa;
	unsigned int i;

	if (pipe2(fds, O_CLOEXEC) != 0)
		return -1;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
		sigaction(sigs[i], &sa, 0);
	mounts_fd = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
	return 0;
}

int session_host_wait(int timeout_ms)
{
	unsigned char b;

	for (;;)
	{
		struct pollfd p[2] = {{fds[0], POLLIN, 0}, {mounts_fd, POLLPRI, 0}};
		int ready = poll(p, (mounts_fd >= 0) ? 2 : 1, timeout_ms);

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			return 0;
		}
		if (ready == 0)
			return SESSION_HOST_TIMEOUT;
		if (p[0].revents)
		{
			ssize_t r = read(fds[0], &b, 1);
			if (r == 1)
				return b;
			if (r < 0 && errno == EINTR)
				continue;
			return 0;
		}
		// the kernel re-arms the event once poll() has reported it
		if (mounts_fd >= 0 && p[1].revents & (POLLPRI | POLLERR))
			return SESSION_HOST_MOUNTS;
	}
}

void session_host_stop(void)
{
	unsigned char b = 0;
	ssize_t r = write(fds[1], &b, 1);

	(void)r;
}
