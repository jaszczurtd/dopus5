/*
Directory Opus 5
AxRT (Linux) port: folders and commands that other programs send to the
running DOpus, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

/*
 * Host code (glibc), used by the dialog helper (linux_dialog_remote.c) on
 * both sides of the socket; see linux_remote_host.h.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "linux_filechooser_protocol.h"
#include "linux_remote_host.h"

/* A line: the word, a space, the text as hex and the newline */
#define LINE_BYTES (16 + 2 * REMOTE_TEXT_MAX)

static const char *const words[] = {NULL, "open", "show", "command"};
#define WORDS ((int)(sizeof(words) / sizeof(words[0])))

/* The socket remotehost_listen() made last */
static dev_t listen_dev;
static ino_t listen_ino;

int remotehost_kind(const char *word)
{
	for (int kind = 1; kind < WORDS; kind++)
		if (!strcmp(word, words[kind]))
			return kind;
	return 0;
}

const char *remotehost_word(int kind)
{
	return kind > 0 && kind < WORDS ? words[kind] : NULL;
}

int remotehost_valid(int kind, const char *text)
{
	size_t len = strlen(text);

	if (!len || len >= REMOTE_TEXT_MAX || strchr(text, '\n'))
		return 0;
	if (kind == REMOTE_COMMAND)
		return 1;
	if ((kind != REMOTE_OPEN && kind != REMOTE_SHOW) || text[0] != '/')
		return 0;
	// Each part between slashes is a name: AmigaDOS reads "//" as the
	// parent, and the paths of other programs come without "." and ".."
	for (const char *part = text + 1; *part;)
	{
		size_t n = strcspn(part, "/");

		if (!n || (n == 1 && part[0] == '.') || (n == 2 && part[0] == '.' && part[1] == '.'))
			return 0;
		part += n;
		if (*part == '/')
			part++;
	}
	return 1;
}

int remotehost_socket_path(const char *dir, char *out, size_t size)
{
	struct sockaddr_un addr;
	char own[64];
	struct stat st;
	int n;

	if (!dir)
	{
		// run-dopus and DOpus make the same directory for the instance lock
		snprintf(own, sizeof(own), "/tmp/.linux-opus-%lu", (unsigned long)geteuid());
		if (mkdir(own, 0700) < 0 && errno != EEXIST)
			return 0;
		dir = own;
	}
	if (lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077))
		return 0;
	n = snprintf(out, size, "%s/remote", dir);
	return n > 0 && (size_t)n < size && (size_t)n < sizeof(addr.sun_path);
}

static int address(const char *path, struct sockaddr_un *addr)
{
	memset(addr, 0, sizeof(*addr));
	addr->sun_family = AF_UNIX;
	if (strlen(path) >= sizeof(addr->sun_path))
		return 0;
	strcpy(addr->sun_path, path);
	return 1;
}

/* Is the other end of the connection a program of this user? */
static int same_user(int fd)
{
	struct ucred cred;
	socklen_t len = sizeof(cred);

	return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) && len == sizeof(cred) && cred.uid == geteuid();
}

int remotehost_listen(const char *path)
{
	struct sockaddr_un addr;
	struct stat st;
	int fd;

	if (!address(path, &addr))
		return -1;
	if (!lstat(path, &st) && (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid() || unlink(path)))
		return -1;
	if ((fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)) < 0)
		return -1;
	// The directory is private already; the socket is too
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) || chmod(path, 0600) || lstat(path, &st) || listen(fd, 8))
	{
		close(fd);
		return -1;
	}
	listen_dev = st.st_dev;
	listen_ino = st.st_ino;
	return fd;
}

void remotehost_unlisten(const char *path)
{
	struct stat st;

	if (!lstat(path, &st) && S_ISSOCK(st.st_mode) && st.st_dev == listen_dev && st.st_ino == listen_ino)
		unlink(path);
}

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/* Waits up to the deadline for fd to be readable (POLLIN) or writable;
   0 when the time ran out or poll failed */
static int wait_for(int fd, short events, long deadline)
{
	for (;;)
	{
		struct pollfd p = {fd, events, 0};
		long left = deadline - now_ms();
		int ready;

		if (left <= 0)
			return 0;
		ready = poll(&p, 1, (int)left);
		if (ready > 0)
			return 1;
		if (ready == 0 || errno != EINTR)
			return 0;
	}
}

static int send_all(int fd, const char *data, size_t len, long deadline)
{
	while (len > 0)
	{
		ssize_t sent = send(fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);

		if (sent < 0 && (errno == EAGAIN || errno == EINTR))
		{
			if (!wait_for(fd, POLLOUT, deadline))
				return 0;
			continue;
		}
		if (sent <= 0)
			return 0;
		data += sent;
		len -= sent;
	}
	return 1;
}

/* The kind of a line "<word> <hex>" and its text (REMOTE_TEXT_MAX bytes),
   0 when it is not valid */
static int parse_line(char *line, char *text)
{
	char *hex = strchr(line, ' ');
	int kind;

	if (!hex)
		return 0;
	*hex++ = 0;
	if (!(kind = remotehost_kind(line)) || !chooser_decode(text, hex, REMOTE_TEXT_MAX) || !remotehost_valid(kind, text))
		return 0;
	return kind;
}

int remotehost_serve(int listen_fd, int timeout_ms, RemoteTake *take, void *data)
{
	long deadline = now_ms() + timeout_ms;
	char *buf, *text, answer[32];
	size_t used = 0;
	int fd, lines = 0, taken = 0, ended = 0;

	if ((fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK)) < 0)
		return -1;
	buf = malloc(LINE_BYTES);
	text = malloc(REMOTE_TEXT_MAX);
	if (!same_user(fd) || !buf || !text)
	{
		free(buf);
		free(text);
		close(fd);
		return -1;
	}
	while (lines < REMOTE_LINES_MAX)
	{
		char *end = memchr(buf, '\n', used);
		ssize_t got;

		if (end)
		{
			size_t len = end - buf + 1;
			int kind;

			*end = 0;
			lines++;
			if ((kind = parse_line(buf, text)))
			{
				take(data, kind, text);
				taken++;
			}
			memmove(buf, buf + len, used - len);
			used -= len;
			continue;
		}
		// The client ended, or sent a line too long for any text
		if (ended || used == LINE_BYTES)
			break;
		got = recv(fd, buf + used, LINE_BYTES - used, 0);
		if (got > 0)
			used += got;
		else if (got == 0)
			ended = 1;
		else if ((errno != EAGAIN && errno != EINTR) || !wait_for(fd, POLLIN, deadline))
			break;
	}
	snprintf(answer, sizeof(answer), "ok %d\n", taken);
	send_all(fd, answer, strlen(answer), deadline);
	close(fd);
	free(buf);
	free(text);
	return taken;
}

int remotehost_send(const char *path, const int *kinds, const char *const *texts, int count, int timeout_ms)
{
	long deadline = now_ms() + timeout_ms;
	struct sockaddr_un addr;
	char *line, answer[32];
	size_t used = 0;
	int fd, ok = 1, taken = -1;

	if (count < 1 || count > REMOTE_LINES_MAX || !address(path, &addr))
		return -1;
	for (int i = 0; i < count; i++)
		if (!remotehost_word(kinds[i]) || !remotehost_valid(kinds[i], texts[i]))
			return -1;
	if ((fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)) < 0)
		return -1;
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) || !same_user(fd) || !(line = malloc(LINE_BYTES)))
	{
		close(fd);
		return -1;
	}
	for (int i = 0; ok && i < count; i++)
	{
		const char *word = remotehost_word(kinds[i]);
		size_t len = strlen(word);

		memcpy(line, word, len);
		line[len++] = ' ';
		chooser_encode(line + len, texts[i]);
		len += 2 * strlen(texts[i]);
		line[len++] = '\n';
		ok = send_all(fd, line, len, deadline);
	}
	free(line);
	if (ok && !shutdown(fd, SHUT_WR))
	{
		// The answer: "ok <n>\n"
		while (used < sizeof(answer) - 1 && !memchr(answer, '\n', used))
		{
			ssize_t got;

			if (!wait_for(fd, POLLIN, deadline))
				break;
			got = recv(fd, answer + used, sizeof(answer) - 1 - used, 0);
			if (got < 0 && errno == EINTR)
				continue;
			if (got <= 0)
				break;
			used += got;
		}
		answer[used] = 0;
		if (!strncmp(answer, "ok ", 3) && strchr(answer, '\n'))
			taken = atoi(answer + 3);
	}
	close(fd);
	return taken;
}
