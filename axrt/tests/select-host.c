/* select-host: checks Program/linux_select_host.c, a host program. Select
   takes a size as text (a number, a fraction, a unit of 1024 bytes) and the
   kind of file by the MIME type of the desktop (image, audio, video, text,
   archive, document), and KIND= names a kind in any case and also in the
   plural. Prints "result: PASS" when every check passes. */
#include <stdio.h>
#include <string.h>
#include "linux_select_host.h"

static int failed;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

static void size(const char *text, int ok, unsigned long long expected)
{
	unsigned long long bytes = 12345;
	char what[160];
	int got = selecthost_size(text, &bytes);

	snprintf(what, sizeof(what), "size \"%s\" gives %s %llu (%d %llu)", text, ok ? "" : "none,", expected, got, bytes);
	check(got == ok && bytes == expected, what);
}

static void type(const char *mime, int expected)
{
	char what[160];
	int got = selecthost_kind_of_type(mime);

	snprintf(what, sizeof(what), "type %s is kind %d (%d)", mime, expected, got);
	check(got == expected, what);
}

static void name(const char *file, int expected)
{
	char what[160];
	int got = selecthost_kind_of_name(file);

	snprintf(what, sizeof(what), "name %s is kind %d (%d)", file, expected, got);
	check(got == expected, what);
}

static void word(const char *text, int expected)
{
	char what[160];
	int got = selecthost_kind_word(text);

	snprintf(what, sizeof(what), "word \"%s\" is kind %d (%d)", text, expected, got);
	check(got == expected, what);
}

int main(void)
{
	size("0", 1, 0);
	size("512", 1, 512);
	size(" 512 B ", 1, 512);
	size("10K", 1, 10240);
	size("10kb", 1, 10240);
	size("1.5M", 1, 1572864);
	size("1,5 MB", 1, 1572864);
	size("2G", 1, 2147483648ULL);
	size("2TB", 1, 2199023255552ULL);
	size("0.5K", 1, 512);
	size("", 0, 12345);
	size("K", 0, 12345);
	size("10X", 0, 12345);
	size("10 K 5", 0, 12345);
	size("-5", 0, 12345);
	size("99999999999999999999", 0, 12345);
	size("20000000T", 0, 12345);

	type("image/png", SELECT_KIND_IMAGE);
	type("image/svg+xml", SELECT_KIND_IMAGE);
	type("audio/mpeg", SELECT_KIND_AUDIO);
	type("video/mp4", SELECT_KIND_VIDEO);
	type("text/plain", SELECT_KIND_TEXT);
	type("text/rtf", SELECT_KIND_DOCUMENT);
	type("application/pdf", SELECT_KIND_DOCUMENT);
	type("application/vnd.oasis.opendocument.text", SELECT_KIND_DOCUMENT);
	type("application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", SELECT_KIND_DOCUMENT);
	type("application/zip", SELECT_KIND_ARCHIVE);
	type("application/x-compressed-tar", SELECT_KIND_ARCHIVE);
	type("application/x-7z-compressed", SELECT_KIND_ARCHIVE);
	type("application/octet-stream", SELECT_KIND_ANY);
	type("application/x-executable", SELECT_KIND_ANY);

	// By name, through the MIME database of the host and its subclasses
	name("photo.JPG", SELECT_KIND_IMAGE);
	name("song.ogg", SELECT_KIND_AUDIO);
	name("film.mkv", SELECT_KIND_VIDEO);
	name("notes.txt", SELECT_KIND_TEXT);
	name("script.sh", SELECT_KIND_TEXT);
	name("report.pdf", SELECT_KIND_DOCUMENT);
	name("sheet.ods", SELECT_KIND_DOCUMENT);
	name("backup.tar.gz", SELECT_KIND_ARCHIVE);
	name("data.zip", SELECT_KIND_ARCHIVE);
	name("program", SELECT_KIND_ANY);
	name("", SELECT_KIND_ANY);

	word("image", SELECT_KIND_IMAGE);
	word("Images", SELECT_KIND_IMAGE);
	word("AUDIO", SELECT_KIND_AUDIO);
	word("video", SELECT_KIND_VIDEO);
	word("texts", SELECT_KIND_TEXT);
	word("archives", SELECT_KIND_ARCHIVE);
	word("document", SELECT_KIND_DOCUMENT);
	word("any", SELECT_KIND_ANY);
	word("pictures", -1);
	word("", -1);

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
