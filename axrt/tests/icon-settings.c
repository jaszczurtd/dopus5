/* The desktop writes its preferences before XSettings publishes the new theme.
   Simulate both sources independently, including a MIME lookup before startup
   registers the GTK renderer. Run in a private, initially empty directory. */
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "linux_mime_host.h"

static unsigned int sequence;
static int failures;

static void write_value(const char *file, const char *value)
{
	FILE *fp = fopen(file, "w");
	if (!fp || fputs(value, fp) == EOF || fclose(fp) != 0)
		exit(2);
}

static void save_preferences(void)
{
	/* Distinct modification times even on a filesystem with coarse timestamps. */
	sequence++;
	struct timespec time[2] = {{100 + sequence, 0}, {100 + sequence, 0}};
	write_value("dconf/user", "");
	if (utimensat(AT_FDCWD, "dconf/user", time, 0) != 0)
		exit(2);
}

static int answer(const char *file)
{
	char value[160];
	FILE *log = fopen("calls", "a");
	if (!log || fputc('x', log) == EOF || fclose(log) != 0)
		return 2;
	if (!file)
		return 1;
	FILE *fp = fopen(file, "r");
	if (!fp)
		return 2;
	int ok = fgets(value, sizeof(value), fp) != NULL && puts(value) != EOF;
	fclose(fp);
	return ok ? 0 : 2;
}

static void check(int ok, const char *description)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", description);
	if (!ok)
		failures++;
}

static void poll_settings(int xsettings_changed, int expected_theme, int expected_previews, const char *description)
{
	int previews;
	int theme = mimehost_theme_changed(xsettings_changed, &previews);
	check(theme == expected_theme && previews == expected_previews, description);
}

int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "get"))
		return answer("theme");
	if (argc == 2 && !strcmp(argv[1], "--icon-theme"))
		return answer("theme");
	if (argc == 2 && !strcmp(argv[1], "--settings"))
		return answer("previews");
	if (argc > 1 && !strcmp(argv[1], "--icon"))
		return answer(NULL);
	if (argc != 2 || argv[0][0] != '/' || argv[1][0] != '/' || chdir(argv[1]) != 0 || mkdir("dconf", 0700) != 0)
		return 2;
	if (setenv("XDG_CONFIG_HOME", argv[1], 1) != 0 || setenv("XDG_CACHE_HOME", argv[1], 1) != 0 ||
		setenv("PATH", argv[1], 1) != 0 || symlink(argv[0], "gsettings") != 0 || unsetenv("GSETTINGS_BACKEND") != 0)
		return 2;
	write_value("theme", "hicolor");
	write_value("previews", "local-only 1048576");
	save_preferences();
	mimehost_type("a.txt", 0, 0, 2, (const unsigned char *)"a\n", 2);
	const char *missing[] = {"dopus-test-missing-icon"};
	char icon[512];
	mimehost_named_icon_file(missing, 1, icon, sizeof(icon));
	mimehost_set_renderer(argv[0]);
	mimehost_set_thumbnail_helper(argv[0]);
	poll_settings(0, 0, 0, "registering the renderer after a MIME lookup keeps the desktop");

	struct stat before, after;
	if (stat("calls", &before) != 0)
		return 2;
	mimehost_named_icon_file(missing, 1, icon, sizeof(icon));
	check(stat("calls", &after) == 0 && after.st_size == before.st_size + 1, "new renderer retries a cached fallback");
	if (stat("calls", &before) != 0)
		return 2;
	mimehost_set_renderer(argv[0]);
	poll_settings(0, 0, 0, "registering the same renderer again keeps the desktop");
	poll_settings(0, 0, 0, "idle polling keeps the desktop and previews");
	check(stat("calls", &after) == 0 && after.st_size == before.st_size, "idle polling starts no helper");

	save_preferences();
	poll_settings(0, 0, 0, "unrelated preferences write keeps the previews");
	write_value("previews", "never 1048576");
	save_preferences();
	poll_settings(0, 0, 1, "changed preview policy invalidates previews only");
	poll_settings(0, 0, 0, "preview invalidation delivered once");

	save_preferences();
	poll_settings(0, 0, 0, "dconf written before the new theme reaches GTK");
	write_value("theme", "dopus-test-alt");
	poll_settings(1, 1, 0, "later XSettings update changes the theme");
	mimehost_named_icon_file(missing, 1, icon, sizeof(icon));
	poll_settings(1, 0, 0, "unrelated XSettings update keeps the theme");
	if (stat("calls", &before) != 0)
		return 2;
	mimehost_named_icon_file(missing, 1, icon, sizeof(icon));
	check(stat("calls", &after) == 0 && after.st_size == before.st_size,
		  "unchanged XSettings theme keeps icon lookups cached");

	/* A replacement renderer may legitimately report a different theme
	   before anyone has queried an icon from the previous theme. */
	write_value("theme", "dopus-test-empty");
	poll_settings(1, 1, 0, "a further theme change clears cached answers");
	write_value("theme", "dopus-test-renderer");
	char alt[1024];
	if (snprintf(alt, sizeof(alt), "%s/renderer", argv[1]) >= (int)sizeof(alt) || symlink(argv[0], alt) != 0)
		return 2;
	mimehost_set_renderer(alt);
	poll_settings(0, 1, 0, "a different theme at renderer registration resets the desktop once");
	poll_settings(0, 0, 0, "renderer theme change delivered once");
	return failures != 0;
}
