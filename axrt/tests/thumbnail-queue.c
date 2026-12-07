/* A stuck external thumbnailer must not prevent the next desktop preview.
   This executable also serves as the helper; only the queue's monotonic
   clock advances early, the children and their process groups are real. */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "linux_thumbnail_host.h"

static int advance;
int __real_clock_gettime(clockid_t clock, struct timespec *value);
int __wrap_clock_gettime(clockid_t clock, struct timespec *value)
{
	int result = __real_clock_gettime(clock, value);
	if (!result && clock == CLOCK_MONOTONIC)
		value->tv_sec += advance;
	return result;
}

static int helper(const char *output, const char *file)
{
	if (!strcmp(strrchr(file, '/') + 1, "stall"))
	{
		int fd = open("started", O_CREAT | O_WRONLY, 0600);
		if (fd < 0)
			return 1;
		close(fd);
		sleep(10);
		return 1;
	}
	FILE *in = fopen(file, "r");
	FILE *out = fopen(output, "w");
	if (!in || !out)
		return 1;
	int byte = fgetc(in);
	fclose(in);
	return byte == EOF || fputc(byte, out) == EOF || fclose(out) != 0;
}

static int file_count(void)
{
	DIR *dir = opendir("dopus5/thumbnails");
	int n = 0;
	if (!dir)
		return -1;
	struct dirent *entry;
	while ((entry = readdir(dir)))
		if (entry->d_name[0] != '.')
			n++;
	closedir(dir);
	return n;
}

static int wait_for_preview(struct DesktopThumbnail **slot, const char *path, char *out, int size, int expected)
{
	for (int i = 0; i < 200; i++)
	{
		int redraw;
		thumbhost_poll(&redraw);
		if (redraw == THUMB_REDRAW_LISTER && thumbhost_changed(*slot) &&
			thumbhost_request(slot, path, out, size, 1) == 1)
		{
			FILE *file = fopen(out, "r");
			if (!file)
				return 0;
			int byte = fgetc(file);
			fclose(file);
			return byte == expected && file_count() == 1;
		}
		usleep(10000);
	}
	return 0;
}

int main(int argc, char **argv)
{
	char executable[PATH_MAX], output[PATH_MAX] = "", work[] = "thumbqueue-XXXXXX";
	struct DesktopThumbnail *stall = NULL, *next = NULL;
	int redraw, ok = 0;

	if (argc == 5)
	{
		const char *mode = !strcmp(strrchr(argv[4], '/') + 1, "stall") ? "--thumbnail" : "--lister-thumbnail";
		return strcmp(mode, argv[1]) ? 1 : helper(argv[3], argv[4]);
	}
	if (argc != 2 || !realpath(argv[0], executable) || chdir(argv[1]) || !mkdtemp(work) || chdir(work))
		return 2;
	int first = creat("stall", 0600), second = creat("next", 0600);
	if (first >= 0 && second >= 0)
	{
		char stalled[PATH_MAX], normal[PATH_MAX], cache[PATH_MAX];
		if (!getcwd(cache, sizeof(cache)) || setenv("XDG_CACHE_HOME", cache, 1) || write(second, "A", 1) != 1)
			return 2;
		close(first);
		close(second);
		if (!realpath("stall", stalled) || !realpath("next", normal))
			return 2;
		thumbhost_init(executable);
		thumbhost_request(&stall, stalled, output, sizeof(output), 0);
		thumbhost_poll(&redraw);
		for (int i = 0; i < 100 && access("started", F_OK); i++)
			usleep(10000);
		if (!access("started", F_OK))
		{
			thumbhost_request(&next, normal, output, sizeof(output), 1);
			advance = 31;
			ok = wait_for_preview(&next, normal, output, sizeof(output), 'A');
			char original[sizeof(output)];
			snprintf(original, sizeof(original), "%s", output);
			for (char value = 'B'; ok && value <= 'D'; ++value)
			{
				int fd = open(normal, O_RDWR);
				if (fd < 0)
					return 2;
				/* Grow the source to distinguish revisions even on coarse filesystems. */
				ok = pwrite(fd, &value, 1, 0) == 1 && pwrite(fd, &value, 1, value - 'A') == 1;
				close(fd);
				thumbhost_request(&next, normal, output, sizeof(output), 1);
				ok = ok && wait_for_preview(&next, normal, output, sizeof(output), value) && !strcmp(original, output);
			}
		}
	}
	thumbhost_release(stall);
	thumbhost_release(next);
	thumbhost_stop();
	if (file_count() != 0 || rmdir("dopus5/thumbnails") || rmdir("dopus5"))
		ok = 0;
	unlink("stall");
	unlink("next");
	unlink("started");
	if (chdir("..") || rmdir(work))
		ok = 0;
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
