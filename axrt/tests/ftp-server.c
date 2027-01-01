/*
 * ftp-server.c: a small FTP server for the tests (gui-ftp-transfer.sh).
 *
 *   ftp-server <directory> <log> [<delay>]
 *
 * Serves the directory on 127.0.0.1 to any user, in passive (EPSV, PASV) and
 * active mode (PORT), one process per connection. Each reply comes <delay> ms
 * late, as over a network. It logs every command, and
 * "done <command> <bytes> bytes <milliseconds> ms" after a transfer. The
 * commands of the data connection that the file <log>.refuse names get an
 * error. While the file <log>.cut exists, the data connection of RETR closes
 * after half of the file, and no reply follows, as on a network that fails.
 * While <log>.reset exists, it is reset there, and the reply reports success.
 * While <log>.stall exists, RETR stops there and STOR at its start until the
 * client closes the data connection.
 * The reply to RETR names the size, as that of most servers.
 * Prints "port <n>" once it listens and runs until it is killed.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct session
{
	int control;
	int listener;				// of passive mode, or -1
	struct sockaddr_in active;	// the address of PORT
	off_t rest;
	char cwd[PATH_MAX];	 // as the client sees it, "/" or "/a/b"
};

static const char *root;
static char refuse_path[PATH_MAX];
static const char *log_path;
static FILE *log_file;
static int delay;

static void reply(struct session *s, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void reply(struct session *s, const char *format, ...)
{
	char line[PATH_MAX + 64];
	va_list args;
	int length;

	va_start(args, format);
	length = vsnprintf(line, sizeof(line) - 2, format, args);
	va_end(args);
	if (length > (int)sizeof(line) - 3)
		length = sizeof(line) - 3;
	usleep(delay * 1000);
	dprintf(s->control, "%.*s\r\n", length, line);
}

// The path of the client in the file system; 0 for one that leads out of the directory
static int host_path(struct session *s, const char *arg, char *path)
{
	const char *dir = *arg == '/' ? "" : s->cwd;

	if (strstr(arg, ".."))
		return 0;
	return snprintf(path, PATH_MAX, "%s%s/%s", root, dir, arg) < PATH_MAX;
}

/******************************** Data ********************************/

static int listen_on(struct sockaddr_in *address)
{
	socklen_t length = sizeof(*address);
	int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);

	*address = (struct sockaddr_in){.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
	if (fd < 0 || bind(fd, (struct sockaddr *)address, sizeof(*address)) || listen(fd, 8) ||
		getsockname(fd, (struct sockaddr *)address, &length))
	{
		perror("ftp-server: listen");
		exit(1);
	}
	return fd;
}

static void passive(struct session *s, int extended)
{
	struct sockaddr_in address;
	int port;

	if (s->listener >= 0)
		close(s->listener);
	s->listener = listen_on(&address);
	port = ntohs(address.sin_port);
	if (extended)
		reply(s, "229 Extended passive mode (|||%d|)", port);
	else
		reply(s, "227 Passive mode (127,0,0,1,%d,%d)", port / 256, port % 256);
}

static void active(struct session *s, const char *arg)
{
	unsigned int n[6];

	if (sscanf(arg, "%u,%u,%u,%u,%u,%u", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5]) != 6)
	{
		reply(s, "501 Bad address");
		return;
	}
	s->active = (struct sockaddr_in){.sin_family = AF_INET,
									 .sin_port = htons(n[4] * 256 + n[5]),
									 .sin_addr.s_addr = htonl(n[0] << 24 | n[1] << 16 | n[2] << 8 | n[3])};
	reply(s, "200 OK");
}

static int data_connection(struct session *s)
{
	int fd;

	if (s->listener >= 0)
	{
		fd = accept4(s->listener, NULL, NULL, SOCK_CLOEXEC);
		close(s->listener);
		s->listener = -1;
		return fd;
	}
	fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (connect(fd, (struct sockaddr *)&s->active, sizeof(s->active)))
	{
		close(fd);
		return -1;
	}
	return fd;
}

static int write_all(int fd, const char *data, size_t length)
{
	while (length)
	{
		ssize_t done = write(fd, data, length);

		if (done <= 0)
			return 0;
		data += done;
		length -= done;
	}
	return 1;
}

// At most limit bytes from one side to the other; the bytes, or -1
static long long pump(int from, int to, long long limit)
{
	static char buffer[65536];
	long long total = 0;
	ssize_t got = 0;

	while (total < limit)
	{
		size_t room = sizeof(buffer);

		if (limit - total < (long long)room)
			room = limit - total;
		if ((got = read(from, buffer, room)) <= 0)
			break;
		if (!write_all(to, buffer, got))
			return -1;
		total += got;
	}
	return got < 0 ? -1 : total;
}

// Whether the test asks for that failure with the file <log>.<failure>
static int asked(const char *failure)
{
	char path[PATH_MAX];

	snprintf(path, sizeof(path), "%s.%s", log_path, failure);
	return !access(path, F_OK);
}

static void transfer(struct session *s, const char *command, const char *arg, int flags)
{
	char path[PATH_MAX];
	struct timespec start, end;
	long long total, limit = LLONG_MAX, size;
	int file, data;
	int storing = flags & O_CREAT;
	int cut = !storing && asked("cut");
	int reset = !storing && asked("reset");
	int stall = asked("stall");

	if (!host_path(s, arg, path) || (file = open(path, flags | O_CLOEXEC, 0644)) < 0)
	{
		reply(s, "550 %s: %s", arg, strerror(errno));
		return;
	}
	size = lseek(file, 0, SEEK_END);
	if (cut || reset || stall)
		limit = size / 2;
	lseek(file, s->rest, SEEK_SET);
	s->rest = 0;
	if (storing)
		reply(s, "150 Here it comes");
	else
		reply(s, "150 Here comes %s (%lld bytes)", arg, size);
	data = data_connection(s);
	clock_gettime(CLOCK_MONOTONIC, &start);
	total = storing ? pump(data, file, limit) : pump(file, data, limit);
	clock_gettime(CLOCK_MONOTONIC, &end);
	if (stall)
	{
		poll(&(struct pollfd){.fd = data, .events = POLLRDHUP}, 1, 60000);
		total = -1;
	}
	if (reset)
		setsockopt(data, SOL_SOCKET, SO_LINGER, &(struct linger){.l_onoff = 1}, sizeof(struct linger));
	close(file);
	close(data);
	if (cut)
	{
		fprintf(log_file, "cut %s\n", command);
		return;
	}
	fprintf(log_file,
			"done %s %lld bytes %lld ms\n",
			command,
			total,
			(end.tv_sec - start.tv_sec) * 1000LL + (end.tv_nsec - start.tv_nsec) / 1000000);
	reply(s, total < 0 ? "426 Transfer aborted" : "226 Done");
}

static void list(struct session *s)
{
	char path[PATH_MAX], date[32];
	struct dirent **names;
	int count = -1, data;

	if (host_path(s, "", path))
		count = scandir(path, &names, NULL, alphasort);
	if (count < 0)
	{
		reply(s, "550 No such directory");
		return;
	}
	reply(s, "150 Here it comes");
	data = data_connection(s);
	for (int i = 0; i < count; i++)
	{
		struct stat st;

		if (names[i]->d_name[0] != '.' && host_path(s, names[i]->d_name, path) && !stat(path, &st))
		{
			strftime(date, sizeof(date), "%b %e %H:%M", localtime(&st.st_mtime));
			dprintf(data,
					"%s 1 test test %lld %s %s\r\n",
					S_ISDIR(st.st_mode) ? "drwxr-xr-x" : "-rw-r--r--",
					(long long)st.st_size,
					date,
					names[i]->d_name);
		}
		free(names[i]);
	}
	free(names);
	close(data);
	reply(s, "226 Done");
}

/****************************** Commands ******************************/

static void change_dir(struct session *s, const char *arg)
{
	char path[PATH_MAX];
	struct stat st;

	if (!host_path(s, arg, path) || stat(path, &st) || !S_ISDIR(st.st_mode))
	{
		reply(s, "550 No such directory");
		return;
	}
	if (!realpath(path, s->cwd))
		strcpy(s->cwd, root);
	memmove(s->cwd, s->cwd + strlen(root), strlen(s->cwd + strlen(root)) + 1);
	reply(s, "250 OK");
}

static void parent_dir(struct session *s)
{
	char *slash = strrchr(s->cwd, '/');

	if (slash)
		*slash = 0;
	reply(s, "250 OK");
}

static void file_size(struct session *s, const char *arg)
{
	char path[PATH_MAX];
	struct stat st;

	if (host_path(s, arg, path) && !stat(path, &st) && S_ISREG(st.st_mode))
		reply(s, "213 %lld", (long long)st.st_size);
	else
		reply(s, "550 No such file");
}

static void delete_file(struct session *s, const char *arg)
{
	char path[PATH_MAX];

	if (host_path(s, arg, path) && !unlink(path))
		reply(s, "250 OK");
	else
		reply(s, "550 %s: %s", arg, strerror(errno));
}

// The commands with a fixed answer
static void simple_command(struct session *s, const char *command)
{
	static const char *const answers[][2] = {
		{"USER", "331 Password"},
		{"PASS", "230 Welcome"},
		{"SYST", "215 UNIX Type: L8"},
		{"TYPE", "200 OK"},
		{"NOOP", "200 OK"},
		{"ABOR", "226 Nothing to abort"},
	};

	for (size_t i = 0; i < sizeof(answers) / sizeof(answers[0]); i++)
		if (!strcmp(command, answers[i][0]))
		{
			reply(s, "%s", answers[i][1]);
			return;
		}
	reply(s, "502 Not here");
}

static int refused(const char *command)
{
	char name[8];
	FILE *names = fopen(refuse_path, "re");
	int found = 0;

	while (names && !found && fscanf(names, "%7s", name) == 1)
		found = !strcmp(name, command);
	if (names)
		fclose(names);
	return found;
}

// Commands of the data connection; 0 for another one
static int data_command(struct session *s, const char *command, const char *arg)
{
	if (refused(command))
		reply(s, "425 No data connection");
	else if (!strcmp(command, "EPSV") || !strcmp(command, "PASV"))
		passive(s, *command == 'E');
	else if (!strcmp(command, "PORT"))
		active(s, arg);
	else if (!strcmp(command, "LIST"))
		list(s);
	else if (!strcmp(command, "RETR"))
		transfer(s, command, arg, O_RDONLY);
	else if (!strcmp(command, "STOR"))
		transfer(s, command, arg, O_WRONLY | O_CREAT | (s->rest ? 0 : O_TRUNC));
	else
		return 0;
	return 1;
}

static void run_command(struct session *s, const char *command, const char *arg)
{
	if (data_command(s, command, arg))
		return;
	if (!strcmp(command, "CWD"))
		change_dir(s, arg);
	else if (!strcmp(command, "CDUP"))
		parent_dir(s);
	else if (!strcmp(command, "PWD"))
		reply(s, "257 \"%s\"", *s->cwd ? s->cwd : "/");
	else if (!strcmp(command, "SIZE"))
		file_size(s, arg);
	else if (!strcmp(command, "DELE"))
		delete_file(s, arg);
	else if (!strcmp(command, "REST"))
	{
		s->rest = atoll(arg);
		reply(s, "350 OK");
	}
	else
		simple_command(s, command);
}

static void serve(int control)
{
	struct session s = {.control = control, .listener = -1};
	FILE *in = fdopen(control, "r");
	char line[PATH_MAX];

	reply(&s, "220 Test server");
	while (in && fgets(line, sizeof(line), in))
	{
		char *arg;

		line[strcspn(line, "\r\n")] = 0;
		fprintf(log_file, "%s\n", line);
		if (!strcasecmp(line, "QUIT"))
			break;
		arg = line + strcspn(line, " ");
		if (*arg)
			*arg++ = 0;
		run_command(&s, line, arg);
	}
	reply(&s, "221 Bye");
}

int main(int argc, char **argv)
{
	struct sockaddr_in address;
	int listener, control;

	if (argc < 3 || argc > 4 || !(root = realpath(argv[1], NULL)) || !(log_file = fopen(argv[2], "ae")))
	{
		fprintf(stderr, "usage: ftp-server <directory> <log> [<delay>]\n");
		return 2;
	}
	if (argc == 4)
		delay = atoi(argv[3]);
	snprintf(refuse_path, sizeof(refuse_path), "%s.refuse", argv[2]);
	log_path = argv[2];
	setvbuf(log_file, NULL, _IOLBF, 0);
	signal(SIGCHLD, SIG_IGN);
	signal(SIGPIPE, SIG_IGN);
	listener = listen_on(&address);
	printf("port %d\n", ntohs(address.sin_port));
	fflush(stdout);
	while ((control = accept4(listener, NULL, NULL, SOCK_CLOEXEC)) >= 0)
	{
		if (!fork())
		{
			prctl(PR_SET_PDEATHSIG, SIGTERM);
			close(listener);
			serve(control);
			return 0;
		}
		close(control);
	}
	return 1;
}
