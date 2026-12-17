/* checksum-host: checks Library/linux_checksum_host.c, a host program. The
   sums of known data, a file of several blocks, the errors, the kind of a
   pasted sum, and lines that sha256sum -c accepts, also for names with
   spaces, a backslash and a new line. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <glib.h>
#include "linux_checksum_host.h"

static int failures;

static void check(int ok, const char *what, const char *got)
{
	printf("%s %s%s%s%s\n", ok ? "PASS" : "FAIL", what, got ? " (" : "", got ? got : "", got ? ")" : "");
	if (!ok)
		failures++;
}

static void write_file(const char *path, const void *data, size_t len)
{
	FILE *f = fopen(path, "wb");
	if (!f || fwrite(data, 1, len, f) != len || fclose(f))
	{
		printf("FAIL cannot write %s\n", path);
		exit(1);
	}
}

static void count_progress(void *data, guint64 done)
{
	*(guint64 *)data = done;
}

int main(void)
{
	static const char *const abc[CHECKSUM_KINDS] = {"900150983cd24fb0d6963f7d28e17f72",
													"a9993e364706816aba3e25717850c26c9cd0d89d",
													"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
													"ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
													"2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"};
	char dir[] = "/tmp/checksum-host-XXXXXX", path[256], *line, *command;
	ChecksumSet set;
	guchar *big;
	guint64 done = 0;
	volatile gint cancel = 1;
	GString *list;
	int kind, error;
	size_t i, size = (5 << 20) / 2 + 7;

	if (!mkdtemp(dir))
		return 1;

	snprintf(path, sizeof(path), "%s/abc", dir);
	write_file(path, "abc", 3);
	error = checksum_file(path, &set, NULL, NULL, NULL);
	for (kind = 0; kind < CHECKSUM_KINDS; kind++)
	{
		char what[64];
		snprintf(what, sizeof(what), "%s of \"abc\"", checksum_kind_name(kind));
		check(!error && !strcmp(set.sum[kind], abc[kind]), what, set.sum[kind]);
	}

	// Several blocks of 1 MiB and a part: the same as GLib over all of it
	big = g_malloc(size);
	for (i = 0; i < size; i++)
		big[i] = (guchar)(i * 131 + (i >> 9));
	snprintf(path, sizeof(path), "%s/big data.bin", dir);
	write_file(path, big, size);
	error = checksum_file(path, &set, NULL, count_progress, &done);
	{
		char *want = g_compute_checksum_for_data(G_CHECKSUM_SHA512, big, size);
		check(!error && !strcmp(set.sum[CHECKSUM_SHA512], want),
			  "SHA-512 of a file of 2.5 MiB",
			  set.sum[CHECKSUM_SHA512]);
		g_free(want);
	}
	check(done == size, "progress reaches the size", NULL);
	g_free(big);

	check(checksum_file(path, &set, &cancel, NULL, NULL) == ECANCELED && !set.sum[0][0],
		  "a cancelled reading gives no sum",
		  NULL);
	check(checksum_file(dir, &set, NULL, NULL, NULL) == EISDIR, "a directory gives EISDIR", NULL);
	snprintf(path, sizeof(path), "%s/missing", dir);
	check(checksum_file(path, &set, NULL, NULL, NULL) == ENOENT, "a missing file gives ENOENT", NULL);
	snprintf(path, sizeof(path), "%s/empty", dir);
	write_file(path, "", 0);
	check(!checksum_file(path, &set, NULL, NULL, NULL) &&
			  !strcmp(set.sum[CHECKSUM_MD5], "d41d8cd98f00b204e9800998ecf8427e"),
		  "MD5 of an empty file",
		  set.sum[CHECKSUM_MD5]);

	// Kinds of a pasted sum
	check(checksum_kind_of(abc[CHECKSUM_MD5]) == CHECKSUM_MD5, "32 digits are MD5", NULL);
	check(checksum_kind_of("  A9993E364706816ABA3E25717850C26C9CD0D89D \n") == CHECKSUM_SHA1,
		  "40 digits with spaces and upper case are SHA-1",
		  NULL);
	check(checksum_kind_of(abc[CHECKSUM_SHA512]) == CHECKSUM_SHA512, "128 digits are SHA-512", NULL);
	check(checksum_kind_of("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ag") == -1,
		  "a letter past f is no sum",
		  NULL);
	check(checksum_kind_of("ba78 16bf") == -1 && checksum_kind_of("") == -1 && checksum_kind_of(NULL) == -1,
		  "spaces inside, nothing and NULL are no sum",
		  NULL);

	// Lines: sha256sum -c accepts the list in the directory
	line = checksum_line(abc[CHECKSUM_SHA256], "a b.txt");
	check(!strcmp(line, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  a b.txt\n"),
		  "a plain line",
		  NULL);
	g_free(line);
	line = checksum_line("00", "a\\b\nc");
	check(!strcmp(line, "\\00  a\\\\b\\nc\n"), "a backslash and a new line are escaped", NULL);
	g_free(line);
	list = g_string_new(0);
	{
		static const char *const names[] = {"a b.txt", "back\\slash", "new\nline", "-dash", "zażółć.txt"};
		for (i = 0; i < G_N_ELEMENTS(names); i++)
		{
			char data[16];
			snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
			snprintf(data, sizeof(data), "file %zu", i);
			write_file(path, data, strlen(data));
			{
				char *shown = g_strescape(names[i], "\xc4\xc5\xbc\xb3\x87\x82\xba\xc3\xb3");
				char *what = g_strdup_printf("the sums of \"%s\"", shown);
				check(!checksum_file(path, &set, NULL, NULL, NULL), what, NULL);
				g_free(what);
				g_free(shown);
			}
			line = checksum_line(set.sum[CHECKSUM_SHA256], names[i]);
			g_string_append(list, line);
			g_free(line);
		}
	}
	snprintf(path, sizeof(path), "%s/SHA256SUMS", dir);
	write_file(path, list->str, list->len);
	g_string_free(list, TRUE);
	command = g_strdup_printf("cd '%s' && sha256sum --quiet --strict -c SHA256SUMS > /dev/null 2>&1", dir);
	check(system(command) == 0, "sha256sum -c accepts the list", NULL);
	g_free(command);

	command = g_strdup_printf("rm -rf '%s'", dir);
	if (system(command) != 0)
		printf("note: %s stays\n", dir);
	g_free(command);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
