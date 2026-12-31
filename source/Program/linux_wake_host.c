/* Directory Opus 5, AxRT (Linux) port. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
#include "linux_wake_host.h"

static int epoll_fd = -1;
static int stop_fd = -1;

int wakehost_start(void)
{
	struct epoll_event stop = {.events = EPOLLIN, .data.ptr = NULL};

	epoll_fd = epoll_create1(EPOLL_CLOEXEC);
	stop_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	return epoll_fd >= 0 && stop_fd >= 0 && epoll_ctl(epoll_fd, EPOLL_CTL_ADD, stop_fd, &stop) == 0;
}

void wakehost_stop(void)
{
	uint64_t one = 1;
	ssize_t written = write(stop_fd, &one, sizeof(one));

	(void)written;
}

int wakehost_add(int fd, void *waiter)
{
	struct epoll_event event = {.events = EPOLLIN | EPOLLOUT | EPOLLET, .data.ptr = waiter};

	return epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) == 0;
}

void wakehost_remove(int fd)
{
	epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
}

void *wakehost_wait(void)
{
	struct epoll_event event;
	int ready;

	do
		ready = epoll_wait(epoll_fd, &event, 1, -1);
	while (ready < 0 && errno == EINTR);
	return ready > 0 ? event.data.ptr : NULL;
}

unsigned long wakehost_now_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
