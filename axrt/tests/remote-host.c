/* remote-host: checks Library/linux_remote_host.c and the program for
   folders of Library/linux_autostart_host.c, host programs. Other programs
   of the user send folders, files and commands to the running DOpus over
   a Unix socket in a private directory: lines "<kind> <hex>" answered with
   "ok <n>", only valid lines taken (absolute paths without empty, "." and
   ".." parts, commands of one line), a socket left behind replaced but no
   other file, nothing sent without a listener or an answer. Open folders
   of other programs makes the entry of the launcher the first default of
   inode/directory in the user's mimeapps.list (the entry of a run
   directory through a copy the menus do not show), keeps the value before
   and puts it back when turned off, the rest of the file as it was.
   Prints "result: PASS" when every check passes. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_autostart_host.h"
#include "linux_remote_host.h"

#define MAX_TAKEN 8

typedef struct
{
	int count, kind[MAX_TAKEN];
	char text[MAX_TAKEN][REMOTE_TEXT_MAX];
} Taken;

static void take(void *data, int kind, const char *text)
{
	Taken *taken = data;

	if (taken->count < MAX_TAKEN)
	{
		taken->kind[taken->count] = kind;
		snprintf(taken->text[taken->count], REMOTE_TEXT_MAX, "%s", text);
	}
	taken->count++;
}

/* Serves one connection of a child that runs client(); the lines taken
   and the exit status of the child */
static int serve_child(int fd, Taken *taken, int (*client)(void *), void *data, int *status)
{
	struct pollfd p = {fd, POLLIN, 0};
	pid_t pid = fork();
	int n = -2;

	if (pid == 0)
		_exit(client(data));
	memset(taken, 0, sizeof(*taken));
	if (poll(&p, 1, 3000) == 1)
		n = remotehost_serve(fd, 2000, take, taken);
	waitpid(pid, status, 0);
	*status = WIFEXITED(*status) ? WEXITSTATUS(*status) : -1;
	return n;
}

static const char *socket_path;

static int send_three(void *unused)
{
	static const int kinds[] = {REMOTE_OPEN, REMOTE_SHOW, REMOTE_COMMAND};
	static const char *const texts[] = {"/tmp/a dir/zażółć {x} \"q\" *", "/etc/hosts", "Set HIDDEN on"};

	(void)unused;
	return remotehost_send(socket_path, kinds, texts, 3, 3000);
}

/* Sends the raw text and returns the number in the answer, 99 for none */
static int send_raw(void *text)
{
	struct sockaddr_un addr = {.sun_family = AF_UNIX};
	struct timeval limit = {5, 0};
	char answer[32] = "";
	ssize_t got = 0;
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	const char *raw = text;

	snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", socket_path);
	if (fd < 0 || connect(fd, (struct sockaddr *)&addr, sizeof(addr)) ||
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)))
		return 99;
	for (size_t done = 0, len = strlen(raw); done < len;)
	{
		ssize_t sent = send(fd, raw + done, len - done, MSG_NOSIGNAL);

		if (sent <= 0)
			break;
		done += sent;
	}
	shutdown(fd, SHUT_WR);
	got = recv(fd, answer, sizeof(answer) - 1, MSG_WAITALL);
	close(fd);
	if (got <= 3 || strncmp(answer, "ok ", 3))
		return 99;
	return atoi(answer + 3);
}

static void check_valid(void)
{
	static const struct
	{
		int kind, valid;
		const char *text;
	} cases[] = {
		{REMOTE_OPEN, 1, "/home/user/a b"},
		{REMOTE_OPEN, 1, "/home/user/"},
		{REMOTE_OPEN, 1, "/"},
		{REMOTE_SHOW, 1, "/home/.hidden/..x"},
		{REMOTE_OPEN, 0, "home/user"},
		{REMOTE_OPEN, 0, "/home//user"},
		{REMOTE_OPEN, 0, "/home/./user"},
		{REMOTE_SHOW, 0, "/home/../etc"},
		{REMOTE_SHOW, 0, "/home/.."},
		{REMOTE_OPEN, 0, ""},
		{REMOTE_OPEN, 0, "/a\nb"},
		{REMOTE_COMMAND, 1, "Set HIDDEN on"},
		{REMOTE_COMMAND, 0, "Set HIDDEN on\nQuit"},
		{0, 0, "/home"},
	};
	char what[160], *longest = malloc(REMOTE_TEXT_MAX + 1);

	for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		snprintf(what,
				 sizeof(what),
				 "%s \"%s\": %s",
				 remotehost_word(cases[i].kind) ? remotehost_word(cases[i].kind) : "no kind",
				 cases[i].text,
				 cases[i].valid ? "valid" : "not valid");
		check(remotehost_valid(cases[i].kind, cases[i].text) == cases[i].valid, what);
	}
	memset(longest, 'a', REMOTE_TEXT_MAX);
	longest[0] = '/';
	longest[REMOTE_TEXT_MAX - 1] = 0;
	check(remotehost_valid(REMOTE_OPEN, longest), "a path of REMOTE_TEXT_MAX - 1 bytes: valid");
	longest[REMOTE_TEXT_MAX - 1] = 'a';
	longest[REMOTE_TEXT_MAX] = 0;
	check(!remotehost_valid(REMOTE_OPEN, longest), "a path of REMOTE_TEXT_MAX bytes: not valid");
	free(longest);
	check(remotehost_kind("open") == REMOTE_OPEN && remotehost_kind("show") == REMOTE_SHOW &&
			  remotehost_kind("command") == REMOTE_COMMAND && !remotehost_kind("quit") &&
			  !strcmp(remotehost_word(REMOTE_COMMAND), "command") && !remotehost_word(9),
		  "the words of the kinds");
}

static void check_socket(void)
{
	char path[256], expected[64], other[1200];
	int fd, status, n;
	Taken taken;

	// The directory
	mkdir(at("private"), 0700);
	check(remotehost_socket_path(at("private"), path, sizeof(path)) && !strcmp(path, at("private/remote")),
		  "a private directory: the socket in it");
	mkdir(at("open"), 0755);
	chmod(at("open"), 0755);
	check(!remotehost_socket_path(at("open"), path, sizeof(path)), "a directory others may enter: no socket");
	check(!symlink(at("private"), at("link")), "a link to the private directory made");
	check(!remotehost_socket_path(at("link"), path, sizeof(path)), "a link to a directory: no socket");
	fits(snprintf(other, sizeof(other), "%s/%0120d", at("private"), 0), sizeof(other));
	mkdir(other, 0700);
	check(!remotehost_socket_path(other, path, sizeof(path)), "a path longer than a socket address: no socket");
	snprintf(expected, sizeof(expected), "/tmp/.linux-opus-%lu/remote", (unsigned long)geteuid());
	check(remotehost_socket_path(NULL, path, sizeof(path)) && !strcmp(path, expected),
		  "without a directory: the private directory of the instance lock");

	// A file that is no socket stays
	remotehost_socket_path(at("private"), path, sizeof(path));
	socket_path = path;
	write_path(path, "data");
	check(remotehost_listen(path) < 0 && !strcmp(path_text(path), "data"), "a file at the place of the socket stays");
	unlink(path);

	// Nobody listens
	check(send_three(NULL) == -1, "without a listener nothing is sent");

	// A socket left behind gives way
	{
		struct sockaddr_un addr = {.sun_family = AF_UNIX};
		int old = socket(AF_UNIX, SOCK_STREAM, 0);

		fits(snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path), sizeof(addr.sun_path));
		bind(old, (struct sockaddr *)&addr, sizeof(addr));
		close(old);
	}
	fd = remotehost_listen(path);
	check(fd >= 0, "a socket left behind gives way to the new one");

	// Three lines
	n = serve_child(fd, &taken, send_three, NULL, &status);
	check(n == 3 && status == 3, "the client sends three lines and DOpus takes three");
	check(taken.count == 3 && taken.kind[0] == REMOTE_OPEN && !strcmp(taken.text[0], "/tmp/a dir/zażółć {x} \"q\" *"),
		  "a folder with spaces, UTF-8, braces, quotes and an asterisk comes as it was");
	check(taken.kind[1] == REMOTE_SHOW && !strcmp(taken.text[1], "/etc/hosts") && taken.kind[2] == REMOTE_COMMAND &&
			  !strcmp(taken.text[2], "Set HIDDEN on"),
		  "an item to show and a command come in their order");

	// Lines that are no valid lines
	n = serve_child(fd,
					&taken,
					send_raw,
					"open zz\nbogus 2f61\nopen 61\nopen 2f2f61\ncommand 610a62\nopen 2F61\nshow 2f61\nopen 2f62",
					&status);
	check(n == 1 && status == 1 && taken.count == 1 && !strcmp(taken.text[0], "/a"),
		  "bad hex, an unknown kind, a relative path, \"//\", two lines, capitals and a line without its end: not "
		  "taken");
	{
		size_t size = 2 * REMOTE_TEXT_MAX + 64;
		char *raw = malloc(size + 16);

		memset(raw, 'a', size);
		memcpy(raw, "open 2f", 7);
		strcpy(raw + size, "\nshow 2f61\n");
		n = serve_child(fd, &taken, send_raw, raw, &status);
		check(n == 0 && status == 0, "a line longer than any text ends the connection");
		free(raw);
	}

	// No answer: the client gives up
	{
		static const int kinds[] = {REMOTE_COMMAND};
		static const char *const texts[] = {"Quit"};

		check(remotehost_send(path, kinds, texts, 1, 300) == -1, "a DOpus that does not answer: -1 after the time");
		// the connection of the client that gave up goes
		remotehost_serve(fd, 500, take, &taken);
	}

	// Not valid before sending
	{
		static const int kinds[] = {REMOTE_OPEN};
		static const char *const texts[] = {"relative"};

		check(remotehost_send(path, kinds, texts, 1, 300) == -1, "a relative path is not sent");
	}

	check((fcntl(fd, F_GETFD) & FD_CLOEXEC) && (fcntl(fd, F_GETFL) & O_NONBLOCK),
		  "the socket is close-on-exec and does not block");
	{
		struct stat st;

		check(!lstat(path, &st) && (st.st_mode & 0777) == 0600, "the socket has mode 0600");
	}

	// The socket of a DOpus that started since stays
	unlink(path);
	{
		struct sockaddr_un addr = {.sun_family = AF_UNIX};
		int other_fd = socket(AF_UNIX, SOCK_STREAM, 0);

		fits(snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path), sizeof(addr.sun_path));
		bind(other_fd, (struct sockaddr *)&addr, sizeof(addr));
		remotehost_unlisten(path);
		check(path_exists(path), "the end of an old helper leaves the socket of a new one");
		close(other_fd);
		unlink(path);
	}
	close(fd);
	fd = remotehost_listen(path);
	remotehost_unlisten(path);
	check(!path_exists(path), "the helper takes its own socket away");
	close(fd);
}

/* Points the XDG directories of the user into the work directory */
static void set_xdg(void)
{
	setenv("XDG_CONFIG_HOME", at("config"), 1);
	setenv("XDG_DATA_HOME", at("data"), 1);
	setenv("XDG_DATA_DIRS", at("share"), 1);
	setenv("HOME", at("home"), 1);
}

static void check_folders(void)
{
	char error[512], list[PATH_MAX], copy[PATH_MAX], keep[PATH_MAX];

	fits(snprintf(list, sizeof(list), "%s", at("config/mimeapps.list")), sizeof(list));
	fits(snprintf(copy, sizeof(copy), "%s", at("data/applications/dopus5-axrt.desktop")), sizeof(copy));
	fits(snprintf(keep, sizeof(keep), "%s", at("config/dopus5/folders-previous")), sizeof(keep));

	set_xdg();
	unsetenv("DOPUS_AUTOSTART_ENTRY");
	check(foldershost_state() == -1, "without the entry of the launcher: no state");
	check(!foldershost_set(1, error, sizeof(error)) && strstr(error, "DOPUS_AUTOSTART_ENTRY"),
		  "without the entry: no change, and why");

	// The entry of a run directory
	mkdir(at("run"), 0755);
	write_file("run/dopus5-axrt.desktop",
			   "[Desktop Entry]\nType=Application\nName=Linux Opus\nExec=/usr/bin/env \"/r/run-dopus\" %U\n"
			   "MimeType=inode/directory;\n");
	setenv("DOPUS_AUTOSTART_ENTRY", at("run/dopus5-axrt.desktop"), 1);
	check(foldershost_state() == 0, "no mimeapps.list: Linux Opus does not open folders");
	check(foldershost_set(1, error, sizeof(error)), "on");
	check(!strcmp(path_text(list), "[Default Applications]\ninode/directory=dopus5-axrt.desktop;\n"),
		  "a new mimeapps.list with the default of folders");
	check(!strcmp(path_text(copy),
				  "[Desktop Entry]\nNoDisplay=true\nType=Application\nName=Linux Opus\n"
				  "Exec=/usr/bin/env \"/r/run-dopus\" %U\nMimeType=inode/directory;\n"),
		  "the entry of a run directory: a copy in the user's applications, not in the menus");
	check(path_exists(keep) && !*path_text(keep), "no value before: an empty one kept");
	check(foldershost_state() == 1, "Linux Opus opens folders");
	check(foldershost_set(0, error, sizeof(error)), "off");
	check(!strcmp(path_text(list), "[Default Applications]\n") && !path_exists(copy) && !path_exists(keep),
		  "off: no default of folders again, the copy and the kept value gone");
	check(foldershost_state() == 0, "Linux Opus does not open folders again");

	// A list of the user: only the key of folders in the defaults changes
	write_path(list,
			   "# mine\n[Added Associations]\ninode/directory=other.desktop;\n\n[Default Applications]\n"
			   "text/plain=gedit.desktop;\ninode/directory = caja-folder-handler.desktop;nemo.desktop;\r\n"
			   "image/png=eog.desktop;\ninode/directory=twice.desktop;\n");
	check(foldershost_set(1, error, sizeof(error)), "on with a list of the user");
	check(!strcmp(path_text(list),
				  "# mine\n[Added Associations]\ninode/directory=other.desktop;\n\n[Default Applications]\n"
				  "inode/directory=dopus5-axrt.desktop;\ntext/plain=gedit.desktop;\nimage/png=eog.desktop;\n"),
		  "the default of folders first in its group, the other keys and groups as they were");
	check(!strcmp(path_text(keep), "caja-folder-handler.desktop;nemo.desktop;"), "the value before kept");
	check(foldershost_set(1, error, sizeof(error)) &&
			  !strcmp(path_text(keep), "caja-folder-handler.desktop;nemo.desktop;"),
		  "on again: the value before stays the one before Linux Opus");
	check(foldershost_set(0, error, sizeof(error)), "off with a list of the user");
	check(!strcmp(path_text(list),
				  "# mine\n[Added Associations]\ninode/directory=other.desktop;\n\n[Default Applications]\n"
				  "inode/directory=caja-folder-handler.desktop;nemo.desktop;\ntext/plain=gedit.desktop;\n"
				  "image/png=eog.desktop;\n"),
		  "off: the value before back");

	// Another program took folders since: off leaves it
	foldershost_set(1, error, sizeof(error));
	write_path(list, "[Default Applications]\ninode/directory=thunar.desktop;\n");
	check(foldershost_state() == 0, "another program for folders: Linux Opus does not open them");
	check(foldershost_set(0, error, sizeof(error)) &&
			  !strcmp(path_text(list), "[Default Applications]\ninode/directory=thunar.desktop;\n") &&
			  !path_exists(keep),
		  "off leaves the program that took folders since");

	// No group of defaults yet
	write_path(list, "[Added Associations]\ntext/plain=gedit.desktop;");
	check(foldershost_set(1, error, sizeof(error)) &&
			  !strcmp(path_text(list),
					  "[Added Associations]\ntext/plain=gedit.desktop;\n\n[Default Applications]\n"
					  "inode/directory=dopus5-axrt.desktop;\n"),
		  "a list without defaults: the group added at its end");
	foldershost_set(0, error, sizeof(error));

	// The entry of a system installation: no copy
	mkdir(at("share"), 0755);
	mkdir(at("share/applications"), 0755);
	write_file("share/applications/linux-opus.desktop", "[Desktop Entry]\nType=Application\nName=Linux Opus\n");
	setenv("DOPUS_AUTOSTART_ENTRY", at("share/applications/linux-opus.desktop"), 1);
	write_path(list, "");
	check(foldershost_set(1, error, sizeof(error)) &&
			  !strcmp(path_text(list), "[Default Applications]\ninode/directory=linux-opus.desktop;\n") &&
			  !path_exists(at("data/applications/linux-opus.desktop")),
		  "the entry of a system installation by its name, without a copy");
	check(foldershost_state() == 1, "and Linux Opus opens folders");
	setenv("XDG_DATA_DIRS", at("share/"), 1);
	check(foldershost_state() == 1 && foldershost_set(1, error, sizeof(error)) &&
			  !path_exists(at("data/applications/linux-opus.desktop")),
		  "a directory of XDG_DATA_DIRS with a slash at its end");
	check(foldershost_set(0, error, sizeof(error)) && !strcmp(path_text(list), "[Default Applications]\n"),
		  "off again");

	// A configuration that cannot be written
	unsetenv("XDG_CONFIG_HOME");
	unsetenv("HOME");
	check(!foldershost_set(1, error, sizeof(error)) && strstr(error, "XDG_CONFIG_HOME"),
		  "no configuration directory: no change, and why");
	set_xdg();
	chmod(at("config"), 0500);
	if (access(at("config"), W_OK))
		check(!foldershost_set(1, error, sizeof(error)) && strstr(error, "cannot write"),
			  "a configuration directory that cannot be written: no change, and why");
	chmod(at("config"), 0700);
}

int main(void)
{
	const char *tmp = getenv("TMPDIR");
	char command[1200];

	signal(SIGPIPE, SIG_IGN);
	fits(snprintf(work, sizeof(work), "%s/remote-host-XXXXXX", tmp && *tmp ? tmp : "/tmp"), sizeof(work));
	if (!mkdtemp(work))
	{
		printf("FAIL no work directory\nresult: FAIL\n");
		return 1;
	}
	check_valid();
	check_socket();
	check_folders();
	fits(snprintf(command, sizeof(command), "chmod -R u+rwx '%s'; rm -rf '%s'", work, work), sizeof(command));
	if (system(command))
		printf("could not remove %s\n", work);
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
