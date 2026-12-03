/* autostart-host <work directory>: checks Library/linux_autostart_host.c,
   host code, in a fixture of XDG directories. Without an entry of the
   launcher (DOPUS_AUTOSTART_ENTRY unset, relative, not a .desktop file or
   missing) the state is -1 and nothing can be set. With no autostart entry
   anywhere the entry does not start; on writes the user's copy of the entry
   (making the missing directories), off removes it again. A system entry
   (the first directory of XDG_CONFIG_DIRS that has one wins, also when it
   is switched off) starts it; off then writes the user's copy with
   Hidden=true, on a copy without it, and the user's copy wins over the
   system. Hidden=true (spaces around = too) and
   X-<desktop>-Autostart-enabled=false turn an entry off, but only in its
   [Desktop Entry] group; HOME/.config serves without XDG_CONFIG_HOME, and
   /etc/xdg without XDG_CONFIG_DIRS. A failed write leaves no file behind
   and says why. Prints "result: PASS" when every check passes. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "linux_autostart_host.h"

static int failed;
static char work[1024];

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

static const char *at(const char *name)
{
	static char paths[4][1200];
	static int next;
	char *path = paths[next++ & 3];

	snprintf(path, sizeof(paths[0]), "%s/%s", work, name);
	return path;
}

static void write_file(const char *name, const char *text)
{
	FILE *f = fopen(at(name), "w");

	if (f)
	{
		fputs(text, f);
		fclose(f);
	}
}

static char *read_file(const char *name)
{
	static char text[4096];
	FILE *f = fopen(at(name), "r");
	size_t got = 0;

	text[0] = 0;
	if (f)
	{
		got = fread(text, 1, sizeof(text) - 1, f);
		text[got] = 0;
		fclose(f);
		return text;
	}
	return NULL;
}

static int exists(const char *name)
{
	return access(at(name), F_OK) == 0;
}

/* Files in a directory other than . and .. */
static int entries(const char *name)
{
	DIR *dir = opendir(at(name));
	struct dirent *e;
	int count = 0;

	if (!dir)
		return -1;
	while ((e = readdir(dir)))
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
			++count;
	closedir(dir);
	return count;
}

static int set(int on)
{
	char error[512];

	error[0] = 0;
	return autostarthost_set(on, error, sizeof(error));
}

#define ENTRY                    \
	"[Desktop Entry]\n"          \
	"Type=Application\n"         \
	"Name=Linux Opus\n"          \
	"Exec=/usr/bin/env \"/x\"\n" \
	"Terminal=false\n"

int main(int argc, char **argv)
{
	char error[512];

	if (argc != 2)
	{
		fprintf(stderr, "usage: autostart-host <work directory>\n");
		return 2;
	}
	snprintf(work, sizeof(work), "%s/autostart-host", argv[1]);
	if (snprintf(error, sizeof(error), "rm -rf '%s'", work) >= (int)sizeof(error) || system(error) || mkdir(work, 0700))
		return 2;
	mkdir(at("run"), 0700);
	mkdir(at("home"), 0700);
	mkdir(at("sys1"), 0700);
	mkdir(at("sys2"), 0700);
	mkdir(at("sys2/autostart"), 0700);
	write_file("run/dopus5-axrt.desktop", ENTRY);
	write_file("run/plain.txt", ENTRY);
	setenv("HOME", at("home"), 1);
	setenv("XDG_CONFIG_HOME", at("config"), 1);
	setenv("XDG_CONFIG_DIRS", at("sys1"), 1);

	/* No entry of the launcher */
	unsetenv("DOPUS_AUTOSTART_ENTRY");
	check(autostarthost_state() == -1, "without DOPUS_AUTOSTART_ENTRY: no state");
	error[0] = 0;
	check(!autostarthost_set(1, error, sizeof(error)) && strstr(error, "DOPUS_AUTOSTART_ENTRY"),
		  "without DOPUS_AUTOSTART_ENTRY: nothing set, the reason given");
	setenv("DOPUS_AUTOSTART_ENTRY", "run/dopus5-axrt.desktop", 1);
	check(autostarthost_state() == -1, "a relative entry: no state");
	setenv("DOPUS_AUTOSTART_ENTRY", at("run/plain.txt"), 1);
	check(autostarthost_state() == -1, "an entry that is no .desktop file: no state");
	setenv("DOPUS_AUTOSTART_ENTRY", at("run/missing.desktop"), 1);
	check(autostarthost_state() == -1, "a missing entry: no state");
	setenv("DOPUS_AUTOSTART_ENTRY", at("run/dopus5-axrt.desktop"), 1);

	/* No autostart entry anywhere */
	check(autostarthost_state() == 0, "no autostart entry: off");
	check(set(1) && exists("config/autostart/dopus5-axrt.desktop"), "on: the user's copy, directories made");
	char *copy = read_file("config/autostart/dopus5-axrt.desktop");
	check(copy && !strcmp(copy, ENTRY), "on: the copy is the entry");
	struct stat st;
	check(!stat(at("config/autostart/dopus5-axrt.desktop"), &st) && (st.st_mode & 0777) == 0644 &&
			  !stat(at("config"), &st) && (st.st_mode & 0777) == 0700,
		  "on: the copy is 0644, the made directory 0700");
	check(autostarthost_state() == 1, "on: the state is on");
	check(set(0) && !exists("config/autostart/dopus5-axrt.desktop"), "off without a system entry: the copy goes");
	check(autostarthost_state() == 0, "off: the state is off");
	check(set(0), "off again: nothing to remove is no failure");
	check(entries("config/autostart") == 0, "no temporary file left in the autostart directory");

	/* A system entry in the second directory; the first has none */
	setenv("XDG_CONFIG_DIRS", at("sys1"), 1);
	{
		char dirs[2600];
		snprintf(dirs, sizeof(dirs), "%s::relative:%s", at("sys1"), at("sys2"));
		setenv("XDG_CONFIG_DIRS", dirs, 1);
	}
	write_file("sys2/autostart/dopus5-axrt.desktop", ENTRY);
	check(autostarthost_state() == 1, "a system entry (second directory of XDG_CONFIG_DIRS): on");
	check(set(0), "off with a system entry: set");
	copy = read_file("config/autostart/dopus5-axrt.desktop");
	check(copy && !strncmp(copy, "[Desktop Entry]\nHidden=true\n", 28) && strstr(copy, "Exec=/usr/bin/env \"/x\"\n"),
		  "off with a system entry: the user's copy with Hidden=true");
	check(autostarthost_state() == 0, "the user's copy wins over the system entry");
	check(set(1), "on with a system entry: set");
	copy = read_file("config/autostart/dopus5-axrt.desktop");
	check(copy && !strcmp(copy, ENTRY), "on with a system entry: the copy without Hidden");
	check(autostarthost_state() == 1, "on with a system entry: on");

	/* The first system directory that has the entry wins, also switched off */
	mkdir(at("sys1/autostart"), 0700);
	write_file("sys1/autostart/dopus5-axrt.desktop", ENTRY "Hidden=true\n");
	unlink(at("config/autostart/dopus5-axrt.desktop"));
	check(autostarthost_state() == 0, "the first system directory with the entry wins (Hidden=true there)");
	check(set(0) && !exists("config/autostart/dopus5-axrt.desktop"),
		  "off when the system entry is off: no user's copy needed");
	unlink(at("sys1/autostart/dopus5-axrt.desktop"));

	/* Switches of a user's copy */
	write_file("config/autostart/dopus5-axrt.desktop", ENTRY "Hidden = true\r\n");
	check(autostarthost_state() == 0, "Hidden = true (spaces, CRLF) turns it off");
	write_file("config/autostart/dopus5-axrt.desktop", ENTRY "X-MATE-Autostart-enabled=false\n");
	check(autostarthost_state() == 0, "X-MATE-Autostart-enabled=false turns it off");
	write_file("config/autostart/dopus5-axrt.desktop", ENTRY "X-GNOME-Autostart-enabled=true\nHidden=false\n");
	check(autostarthost_state() == 1, "X-GNOME-Autostart-enabled=true and Hidden=false keep it on");
	write_file("config/autostart/dopus5-axrt.desktop", ENTRY "[Desktop Action new]\nHidden=true\n");
	check(autostarthost_state() == 1, "Hidden=true of another group does not count");
	write_file("config/autostart/dopus5-axrt.desktop", ENTRY "X-MATE-Autostart-enabled=false\nHidden=true\n");
	check(set(1), "on over a copy switched off: set");
	copy = read_file("config/autostart/dopus5-axrt.desktop");
	check(copy && !strcmp(copy, ENTRY) && autostarthost_state() == 1, "on: the switches of the old copy are gone");

	/* The switches of the entry itself stay out of the copies */
	write_file("run/dopus5-axrt.desktop",
			   "# comment\n[Desktop Entry]\nType=Application\nHidden=true\nX-MATE-Autostart-enabled=false\nExec=x\n"
			   "[Desktop Action new]\nHidden=true\nExec=y");
	check(set(1), "on from an entry with switches: set");
	copy = read_file("config/autostart/dopus5-axrt.desktop");
	check(copy &&
			  !strcmp(
				  copy,
				  "# comment\n[Desktop Entry]\nType=Application\nExec=x\n[Desktop Action new]\nHidden=true\nExec=y\n"),
		  "on: the entry's own switches are left out, other groups kept, the last line ended");
	check(autostarthost_state() == 1, "on from an entry with switches: on");
	write_file("run/dopus5-axrt.desktop", ENTRY);

	/* HOME/.config without XDG_CONFIG_HOME, /etc/xdg without XDG_CONFIG_DIRS */
	unsetenv("XDG_CONFIG_HOME");
	unsetenv("XDG_CONFIG_DIRS");
	check(set(1) && exists("home/.config/autostart/dopus5-axrt.desktop"),
		  "without XDG_CONFIG_HOME: the copy in HOME/.config/autostart");
	check(autostarthost_state() == 1, "without XDG_CONFIG_HOME: on");
	if (access("/etc/xdg/autostart/dopus5-axrt.desktop", F_OK))
		check(set(0) && !exists("home/.config/autostart/dopus5-axrt.desktop"),
			  "without XDG_CONFIG_DIRS (/etc/xdg has no entry): off removes the copy");
	setenv("XDG_CONFIG_HOME", "relative", 1);
	check(set(1) && exists("home/.config/autostart/dopus5-axrt.desktop"),
		  "a relative XDG_CONFIG_HOME is ignored: HOME/.config");
	setenv("XDG_CONFIG_HOME", at("config"), 1);
	setenv("XDG_CONFIG_DIRS", at("sys1"), 1);

	/* Failures */
	unlink(at("config/autostart/dopus5-axrt.desktop"));
	mkdir(at("config/autostart/dopus5-axrt.desktop"), 0700);
	write_file("config/autostart/dopus5-axrt.desktop/in-the-way", "");
	error[0] = 0;
	check(!autostarthost_set(1, error, sizeof(error)) && strstr(error, "cannot write"),
		  "a directory in the place of the copy: not set, the reason given");
	check(entries("config/autostart") == 1, "the failed rename leaves no temporary file");
	unlink(at("config/autostart/dopus5-axrt.desktop/in-the-way"));
	rmdir(at("config/autostart/dopus5-axrt.desktop"));
	chmod(at("config/autostart"), 0500);
	error[0] = 0;
	if (access(at("config/autostart"), W_OK))
	{
		check(!autostarthost_set(1, error, sizeof(error)) && strstr(error, "autostart"),
			  "a read-only autostart directory: not set, the reason names it");
		check(entries("config/autostart") == 0, "a failed write leaves no file");
	}
	chmod(at("config/autostart"), 0700);
	unlink(at("config/autostart/dopus5-axrt.desktop"));
	rmdir(at("config/autostart"));
	rmdir(at("config"));
	write_file("config", "");
	setenv("XDG_CONFIG_HOME", at("config/sub"), 1);
	error[0] = 0;
	check(!autostarthost_set(1, error, sizeof(error)) && strstr(error, "cannot make"),
		  "an autostart directory that cannot be made: not set");
	unlink(at("config"));

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
