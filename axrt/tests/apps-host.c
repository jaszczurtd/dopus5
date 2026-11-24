/* apps-host <work directory>: checks Program/linux_apps_host.c and
   Program/linux_places_host.c, host programs. In a fixture of XDG
   directories: the applications for a file come with the default of its type
   first, then the added and cached ones, then those of the type it is a kind
   of (a .log file is plain text); the default is the first installed one the
   lists name, also from the list of a later desktop of XDG_CURRENT_DESKTOP;
   removed associations, entries not to be shown and entries whose TryExec is
   missing stay out; names follow the language of the session (run-dopus
   keeps the session's LC_ALL in DOPUS_HOST_LC_ALL); paths have no "//"
   (an AmigaDOS parent) when a directory variable ends in a slash. All the
   applications that open files come sorted, without entries whose Exec
   takes no file, hidden ones and system entries the user's entry of the
   same id hides, and without those of a given list. The
   desktop directory comes from user-dirs.dirs, else $HOME/Desktop. Prints
   "result: PASS" when every check passes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "linux_apps_host.h"
#include "linux_places_host.h"

static int failed;

static void check(int ok, const char *what, const char *detail)
{
	printf("%s %s %s\n", ok ? "PASS" : "FAIL", what, detail ? detail : "");
	if (!ok)
		failed = 1;
}

static void write_file(const char *dir, const char *name, const char *text)
{
	char path[1024];
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if ((f = fopen(path, "w")))
	{
		fputs(text, f);
		fclose(f);
	}
}

static void entry(const char *dir, const char *id, const char *body)
{
	char text[1024];

	snprintf(text, sizeof(text), "[Desktop Entry]\nType=Application\nExec=true %%f\n%s", body);
	write_file(dir, id, text);
}

static void names(LinuxApp *apps, int count, char *out, size_t len)
{
	int i;

	out[0] = 0;
	for (i = 0; i < count; i++)
		snprintf(out + strlen(out), len - strlen(out), "%s%s", i ? "," : "", apps[i].name);
}

int main(int argc, char **argv)
{
	char home[512], config[600], data[600], apps_dir[700], sys[600], sys_apps[700], file[700], list[256], mime[128],
		dir[1024], detail[400];
	LinuxApp apps[16];
	int count;

	if (argc < 2)
		return 2;
	snprintf(home, sizeof(home), "%s/apps-host", argv[1]);
	snprintf(config, sizeof(config), "%s/config", home);
	snprintf(data, sizeof(data), "%s/data", home);
	snprintf(apps_dir, sizeof(apps_dir), "%s/applications", data);
	snprintf(sys, sizeof(sys), "%s/sys", home);
	snprintf(sys_apps, sizeof(sys_apps), "%s/applications", sys);
	mkdir(argv[1], 0755);
	mkdir(home, 0755);
	mkdir(config, 0755);
	mkdir(data, 0755);
	mkdir(apps_dir, 0755);
	mkdir(sys, 0755);
	mkdir(sys_apps, 0755);
	setenv("HOME", home, 1);
	setenv("XDG_CONFIG_HOME", config, 1);
	setenv("XDG_CONFIG_DIRS", config, 1);
	setenv("XDG_DATA_HOME", data, 1);
	snprintf(dir, sizeof(dir), "%s/", sys);
	setenv("XDG_DATA_DIRS", dir, 1);
	setenv("XDG_CURRENT_DESKTOP", "X-Test:MATE", 1);
	unsetenv("LC_MESSAGES");
	setenv("LANG", "en_US.UTF-8", 1);
	setenv("DOPUS_HOST_LC_ALL", "+pl_PL.UTF-8", 1);

	/* applications: one per kind of entry */
	entry(apps_dir, "alpha.desktop", "Name=Alpha\nName[pl]=Alfa\nMimeType=text/plain;\n");
	entry(sys_apps, "beta.desktop", "Name=Beta\nMimeType=text/plain;\n");
	entry(sys_apps, "gamma.desktop", "Name=Gamma\nMimeType=text/x-log;\n");
	entry(sys_apps, "hidden.desktop", "Name=Hidden\nNoDisplay=true\nMimeType=text/plain;\n");
	entry(sys_apps, "handler.desktop", "Name=Handler\nNoDisplay=true\nMimeType=application/octet-stream;\n");
	entry(sys_apps, "removed.desktop", "Name=Removed\nMimeType=text/plain;\n");
	entry(sys_apps, "added.desktop", "Name=Added\n");
	entry(sys_apps, "tryexec.desktop", "Name=TryExec\nTryExec=dopus-no-such-program\nMimeType=text/plain;\n");
	write_file(sys_apps, "noargs.desktop", "[Desktop Entry]\nType=Application\nName=No Arguments\nExec=true\n");
	entry(sys_apps, "delta.desktop", "Name=Delta\n");
	entry(apps_dir, "delta.desktop", "Name=Delta\nHidden=true\n");
	write_file(sys_apps,
			   "mimeinfo.cache",
			   "[MIME Cache]\ntext/plain=beta.desktop;hidden.desktop;removed.desktop;tryexec.desktop;alpha.desktop;\n"
			   "text/x-log=gamma.desktop;\napplication/octet-stream=handler.desktop;\nimage/png=delta.desktop;\n");
	write_file(config, "mate-mimeapps.list", "[Default Applications]\ntext/plain=missing.desktop;alpha.desktop;\n");
	write_file(config,
			   "mimeapps.list",
			   "[Default Applications]\ntext/plain=beta.desktop;\n[Added Associations]\ntext/plain=added.desktop;\n"
			   "[Removed Associations]\ntext/plain=removed.desktop;\n");
	snprintf(file, sizeof(file), "%s/notes.log", home);
	write_file(home, "notes.log", "a line of a log\n");

	count = appshost_for_file(file, apps, 16, mime, sizeof(mime));
	names(apps, count, list, sizeof(list));
	snprintf(detail, sizeof(detail), "(%s: %s)", mime, list);
	check(!strcmp(mime, "text/x-log"), "a .log file is text/x-log", detail);
	check(!strcmp(list, "Gamma,Alfa,Added,Beta"),
		  "own type first, then plain text: installed default, added, cached; no hidden, removed or TryExec-less "
		  "entries",
		  detail);
	check(count > 3 && !strstr(apps[3].desktop, "//"),
		  "no double slash from a trailing one in XDG_DATA_DIRS",
		  count > 3 ? apps[3].desktop : "");
	snprintf(dir, sizeof(dir), "%s/alpha.desktop", apps_dir);
	check(count > 1 && !strcmp(apps[1].desktop, dir), "desktop file of the user's application", apps[1].desktop);

	/* the language of the session without LC_ALL */
	setenv("DOPUS_HOST_LC_ALL", "-", 1);
	count = appshost_for_file(file, apps, 16, 0, 0);
	names(apps, count, list, sizeof(list));
	check(count > 1 && !strcmp(apps[1].name, "Alpha"), "names in the language of LANG", list);
	check(appshost_desktop_name(dir, list, sizeof(list)) && !strcmp(list, "Alpha"), "name of a desktop file", list);

	/* all the applications that open files */
	{
		LinuxApp all[16];
		int nall = appshost_all(all, 16, 0, 0);

		names(all, nall, list, sizeof(list));
		check(!strcmp(list, "Added,Alpha,Beta,Gamma,Removed"),
			  "all applications: sorted, file-taking, shown, the user's entry first",
			  list);
		nall = appshost_all(all, 16, apps, count);
		names(all, nall, list, sizeof(list));
		check(!strcmp(list, "Removed"), "all applications without the ones listed for the type", list);
	}

	/* whether xdg-open opens a file: an application not shown in menus
	   (NoDisplay) still opens its type without being listed, a deleted one
	   (Hidden, the user's entry over the system's) opens nothing */
	check(appshost_opens(file), "a type with applications opens", 0);
	write_file(home, "blob.bin", "\x01\x02\x03 binary");
	snprintf(file, sizeof(file), "%s/blob.bin", home);
	count = appshost_for_file(file, apps, 16, mime, sizeof(mime));
	snprintf(detail, sizeof(detail), "(%s, %d listed)", mime, count);
	check(count == 0 && appshost_opens(file), "an application not shown in menus opens its type, unlisted", detail);
	write_file(home, "pic.png", "\x89PNG\r\n");
	snprintf(file, sizeof(file), "%s/pic.png", home);
	check(!appshost_opens(file), "a deleted application opens nothing", 0);

	/* the desktop directory */
	snprintf(dir, sizeof(dir), "%s/Desktop", home);
	check(placeshost_user_dir("DESKTOP", list, sizeof(list)) && !strcmp(list, dir),
		  "desktop without user-dirs.dirs",
		  list);
	write_file(config, "user-dirs.dirs", "XDG_DOCUMENTS_DIR=\"$HOME/Dokumenty\"\nXDG_DESKTOP_DIR=\"$HOME/Pulpit\"\n");
	snprintf(dir, sizeof(dir), "%s/Pulpit", home);
	check(
		placeshost_user_dir("DESKTOP", list, sizeof(list)) && !strcmp(list, dir), "desktop from user-dirs.dirs", list);
	check(!placeshost_user_dir("MUSIC", list, sizeof(list)), "a directory user-dirs.dirs does not name", 0);
	snprintf(dir, sizeof(dir), "%s/", home);
	setenv("HOME", dir, 1);
	snprintf(dir, sizeof(dir), "%s/Pulpit", home);
	check(
		placeshost_user_dir("DESKTOP", list, sizeof(list)) && !strcmp(list, dir), "no double slash from $HOME/", list);

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed != 0;
}
