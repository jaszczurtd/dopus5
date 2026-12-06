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
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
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

int session_host_lister_path(const char *profile, char *path, char *temporary, size_t capacity)
{
	const char *file = strrchr(profile, '/');
	if (!file || !file[1])
		return 0;
	int length = snprintf(path, capacity, "%.*s/.sessions", (int)(file - profile), profile);
	if (length < 0 || (size_t)length + strlen(file) + 1 > capacity)
		return 0;
	if (temporary)
	{
		if (mkdir(path, 0700) < 0 && errno != EEXIST)
			return 0;
		if (snprintf(temporary, capacity, "%s/.pending-XXXXXX", path) >= (int)capacity)
			return 0;
		int fd = mkstemp(temporary);
		if (fd < 0)
			return 0;
		close(fd);
	}
	strcpy(path + length, file);
	return 1;
}

// IFFClose has no return value. Check the length it committed to the FORM
// header against the actual file before replacing the previous session.
int session_host_publish_listers(const char *temporary, const char *path, int complete)
{
	struct stat st;
	uint32_t length;
	int ok = 0;
	if (complete)
	{
		int fd = open(temporary, O_RDONLY | O_CLOEXEC);
		if (fd >= 0)
		{
			ok = pread(fd, &length, sizeof(length), 4) == sizeof(length) && fstat(fd, &st) == 0 && st.st_size >= 20 &&
				 st.st_size - 8 == ntohl(length) && fchmod(fd, 0600) == 0;
			close(fd);
		}
	}
	if (ok && rename(temporary, path) == 0)
		return 1;
	unlink(temporary);
	return 0;
}
