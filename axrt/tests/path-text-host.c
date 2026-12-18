/* path-text-host: checks Program/linux_path_text_host.c, a host program.
   The path field of a lister shows a path on ROOT: as a Linux path and
   takes a typed Linux path ("/x", "~", "~/x") as ROOT:, cleaned up as Linux
   would (repeated "/", "." and ".."; a trailing "/" stays); other volumes, assigns and ftp://
   paths stay as they are, and a text that does not fit gives -1 and an
   empty result. A ':' of a Linux name is U+F03A in the AmigaDOS path
   (<dos/hostnames.h>) and ':' in the text. Prints "result: PASS" when every
   check passes. */
#include <stdio.h>
#include <string.h>
#include "linux_path_text_host.h"

static int failed;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

#define HOME "/home/user"

// pathtext_shown(path) gives expected (in a buffer of size bytes)
static void shown(const char *path, size_t size, const char *expected)
{
	char out[600], what[1400];
	int len = pathtext_shown(path, out, size);
	int ok = expected ? len == (int)strlen(expected) && !strcmp(out, expected) : len == -1 && !out[0];

	snprintf(what,
			 sizeof(what),
			 "shown: [%s] in %zu bytes is [%s] (%d [%s])",
			 path,
			 size,
			 expected ? expected : "(too long)",
			 len,
			 out);
	check(ok, what);
}

// pathtext_entered(text, home) gives expected (in a buffer of size bytes)
static void entered(const char *text, const char *home, size_t size, const char *expected)
{
	char out[600], what[1400];
	int len = pathtext_entered(text, home, out, size);
	int ok = expected ? len == (int)strlen(expected) && !strcmp(out, expected) : len == -1 && !out[0];

	snprintf(what,
			 sizeof(what),
			 "entered: [%s] (home %s) in %zu bytes is [%s] (%d [%s])",
			 text,
			 home ? home : "none",
			 size,
			 expected ? expected : "(too long)",
			 len,
			 out);
	check(ok, what);
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;

	shown("ROOT:", 512, "/");
	shown("ROOT:mnt/nas", 512, "/mnt/nas");
	shown("ROOT:home/user/a drawer/", 512, "/home/user/a drawer/");
	shown("root:tmp", 512, "/tmp");
	shown("EMU:home/user/a drawer/", 512, "/home/user/a drawer/");
	shown("EMU:", 512, "/");
	shown("EMUL:x", 512, "EMUL:x");
	shown("EMU:abcd", 5, 0);
	check(pathtext_on_root("ROOT:x") == 5 && pathtext_on_root("emu:x") == 4 && !pathtext_on_root("RAM Disk:x") &&
			  !pathtext_on_root("ROOTS:x") && !pathtext_on_root(0),
		  "on root: ROOT: and its device EMU: only");
	shown("RAM Disk:x/y", 512, "RAM Disk:x/y");
	shown("HOME:", 512, "HOME:");
	shown("ROOTS:x", 512, "ROOTS:x");
	shown("ftp://host/dir", 512, "ftp://host/dir");
	shown("", 512, "");
	shown("ROOT:abc", 5, "/abc");
	shown("ROOT:abcd", 5, 0);
	shown("RAM Disk:", 9, 0);
	// U+F03A of names shows as ':'; other volumes stay as they are
	shown("ROOT:run/user/1000/gvfs/sftp\xef\x80\xbahost=a/x\xef\x80\xbay", 512, "/run/user/1000/gvfs/sftp:host=a/x:y");
	shown("ROOT:a\xef\x80\xba", 7, "/a:");
	shown(
		"RAM Disk:a\xef\x80\xba"
		"b",
		512,
		"RAM Disk:a\xef\x80\xba"
		"b");

	entered("/", HOME, 512, "ROOT:");
	entered("/mnt/nas", HOME, 512, "ROOT:mnt/nas");
	entered("/mnt/nas/", HOME, 512, "ROOT:mnt/nas/");
	entered("//mnt///nas//", HOME, 512, "ROOT:mnt/nas/");
	entered("/mnt/./nas/../x", HOME, 512, "ROOT:mnt/x");
	entered("/..", HOME, 512, "ROOT:");
	entered("/../../etc/.", HOME, 512, "ROOT:etc");
	entered("/mnt/my disk", HOME, 512, "ROOT:mnt/my disk");
	entered("/home/.config/...", HOME, 512, "ROOT:home/.config/...");
	entered("~", HOME, 512, "ROOT:home/user");
	entered("~/", HOME, 512, "ROOT:home/user/");
	entered("/../", HOME, 512, "ROOT:");
	entered("~/Docs/../x", HOME, 512, "ROOT:home/user/x");
	entered("~/..", HOME, 512, "ROOT:home");
	entered("~", 0, 512, "~");
	entered("~", "relative", 512, "~");
	entered("~user", HOME, 512, "~user");
	entered("ROOT:mnt/nas", HOME, 512, "ROOT:mnt/nas");
	entered("RAM Disk:x", HOME, 512, "RAM Disk:x");
	entered("HOME:Documents", HOME, 512, "HOME:Documents");
	entered("ftp://host/dir", HOME, 512, "ftp://host/dir");
	entered("a drawer", HOME, 512, "a drawer");
	entered("", HOME, 512, "");
	entered("/abc", HOME, 9, "ROOT:abc");
	entered("/abcd", HOME, 9, 0);
	entered("/abc/", HOME, 9, 0);
	entered("/", HOME, 5, 0);
	entered("~/x", "/home/a-long-home", 12, 0);
	// ':' of names as U+F03A, also in home; it counts three bytes
	entered("/tmp/old:tmp/../a:b",
			HOME,
			512,
			"ROOT:tmp/a\xef\x80\xba"
			"b");
	entered("~/x:y", "/home/u:v", 512, "ROOT:home/u\xef\x80\xbav/x\xef\x80\xbay");
	entered("/a:", HOME, 10, "ROOT:a\xef\x80\xba");
	entered("/a:", HOME, 9, 0);

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed ? 1 : 0;
}
