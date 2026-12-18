/* launch-host <AxRT program> <shared library> <work directory>: checks
   Program/linux_launch_host.c, a host program. A Linux program and a #!
   script with the execute bit run as Linux processes, an AxRT program is left
   to LoadSeg(), a Windows program (PE executable, also without the execute
   bit) goes to Wine, and documents go to xdg-open: also a text file with the
   execute bit (as on FAT media), a shared library, a Windows DLL, an EFI or
   a DOS program. A program is found as posix_spawnp() finds it in PATH.
   Started programs get
   the session's values of the variables that run-dopus changes back from the
   DOPUS_HOST_ variables, and run in the given directory without the file
   descriptors of DOpus. Prints
   "result: PASS" when every check passes. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dos/hostnames.h>
#include "linux_launch_host.h"
#include "linux_host_env.h"

static int failed;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed++;
}

static void write_file(const char *path, const char *text, mode_t mode)
{
	FILE *f = fopen(path, "w");

	if (f)
	{
		fputs(text, f);
		fclose(f);
	}
	chmod(path, mode);
}

static int env_count(char **env, const char *entry)
{
	int n = 0;

	for (; *env; env++)
		if (!strcmp(*env, entry))
			n++;
	return n;
}

static int env_has_prefix(char **env, const char *prefix)
{
	for (; *env; env++)
		if (!strncmp(*env, prefix, strlen(prefix)))
			return 1;
	return 0;
}

static void check_long_names(const char *dir)
{
	char prefix[108], names[3][256], path[4096], out[256];
	int seen = 0;
	DIR *stream;
	struct dirent *entry;

	memset(prefix, 'a', sizeof(prefix) - 1);
	prefix[sizeof(prefix) - 1] = 0;
	snprintf(names[0], sizeof(names[0]), "%s", prefix);
	snprintf(names[1], sizeof(names[1]), "%s-first", prefix);
	snprintf(names[2], sizeof(names[2]), "%s-second", prefix);
	for (int i = 0; i < 3; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
		write_file(path, "fixture\n", 0644);
	}
	check(launchhost_full_name(dir, prefix, 0, out, sizeof(out)) < 0,
		  "a truncated name without its directory position is ambiguous");

	if ((stream = opendir(dir)))
	{
		while ((entry = readdir(stream)))
		{
			for (int i = 0; i < 3; i++)
			{
				if (strcmp(entry->d_name, names[i]) == 0)
				{
					int result = launchhost_full_name(dir, prefix, telldir(stream), out, sizeof(out));

					if ((!i && result == 0) || (i && result == 1 && !strcmp(out, names[i])))
						seen++;
				}
			}
		}
		closedir(stream);
	}
	check(seen == 3, "directory positions distinguish all names with the same 107-byte prefix");

	for (int i = 0; i < 3; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
		unlink(path);
	}

	// A name with ':' as AmigaDOS has it, cut at 107 bytes: its ':' is
	// U+F03A (<dos/hostnames.h>), three bytes, in the cut and in the result
	char amiga[3 * 121 + 1];
	memset(names[0], 'c', 60);
	names[0][60] = ':';
	memset(names[0] + 61, 'd', 60);
	names[0][121] = 0;
	HostNameToAmiga(amiga, sizeof(amiga), names[0]);
	memcpy(prefix, amiga, sizeof(prefix) - 1);
	snprintf(path, sizeof(path), "%s/%s", dir, names[0]);
	write_file(path, "fixture\n", 0644);
	check(launchhost_full_name(dir, prefix, 0, out, sizeof(out)) == 1 && !strcmp(out, amiga),
		  "a cut name with ':' gives its whole name with U+F03A");
	unlink(path);

	// 254 bytes with one ':', 256 as AmigaDOS has it: too long for out, the
	// entry keeps its cut name (not an error for the whole directory)
	{
		char longer[3 * 255 + 1];

		memset(names[0], 'e', 254);
		names[0][100] = ':';
		names[0][254] = 0;
		HostNameToAmiga(longer, sizeof(longer), names[0]);
		memcpy(prefix, longer, sizeof(prefix) - 1);
		snprintf(path, sizeof(path), "%s/%s", dir, names[0]);
		write_file(path, "fixture\n", 0644);
		strcpy(out, "untouched");
		check(launchhost_full_name(dir, prefix, 0, out, sizeof(out)) == 0 && !strcmp(out, "untouched"),
			  "a name too long with its U+F03A keeps its cut name");
		check(launchhost_full_name(dir, prefix, 0, longer, sizeof(longer)) == 1 && strlen(longer) == 256,
			  "and gives its whole name where it fits");
		unlink(path);
	}
}

/* A PE image as a linker writes it: DOS header, signature at 0x40, COFF
   header (x86-64) and a PE32+ optional header of 240 bytes */
static void write_pe(const char *path, const char *signature, unsigned int flags, unsigned int subsystem, mode_t mode)
{
	unsigned char image[0x40 + 4 + 20 + 240] = {'M', 'Z'};
	unsigned char *coff = image + 0x44, *optional = coff + 20;
	FILE *f;

	image[0x3c] = 0x40;
	memcpy(image + 0x40, signature, 4);
	coff[0] = 0x64;
	coff[1] = 0x86;
	coff[16] = 240;
	coff[18] = flags & 0xff;
	coff[19] = flags >> 8;
	optional[0] = 0x0b;
	optional[1] = 0x02;
	optional[68] = subsystem;
	if ((f = fopen(path, "wb")))
	{
		fwrite(image, 1, sizeof(image), f);
		fclose(f);
	}
	chmod(path, mode);
}

static void check_windows_programs(const char *dir)
{
	char path[4096];
	FILE *f;

	snprintf(path, sizeof(path), "%s/console.exe", dir);
	write_pe(path, "PE\0\0", 0x0022, 3, 0644);
	check(launchhost_kind(path) == LAUNCH_WINDOWS, "Windows console program without execute bit goes to Wine");
	write_pe(path, "PE\0\0", 0x0022, 2, 0755);
	check(launchhost_kind(path) == LAUNCH_WINDOWS, "Windows GUI program with execute bit goes to Wine");
	write_pe(path, "PE\0\0", 0x2022, 2, 0755);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "Windows DLL is a document");
	write_pe(path, "PE\0\0", 0x0022, 10, 0755);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "EFI application is a document");
	write_pe(path, "PE\0\0", 0x0020, 3, 0644);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "PE image not marked executable is a document");
	write_pe(path, "\0\0\0\0", 0x0022, 3, 0755);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "DOS program with execute bit is a document");

	// The header points past the end of a short file
	if ((f = fopen(path, "wb")))
	{
		unsigned char dos[64] = {'M', 'Z'};

		dos[0x3c] = 0x40;
		fwrite(dos, 1, sizeof(dos), f);
		fwrite("PE\0\0", 1, 4, f);
		fclose(f);
	}
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "truncated PE image is a document");
	unlink(path);
}

static void check_program_search(const char *dir)
{
	char bin[2048], path[4096], cwd[4096], *saved = getenv("PATH");

	saved = saved ? strdup(saved) : 0;
	snprintf(bin, sizeof(bin), "%s/bin", dir);
	mkdir(bin, 0755);
	snprintf(path, sizeof(path), "%s/dopus-test-wine", bin);
	write_file(path, "#!/bin/sh\n", 0755);
	snprintf(path, sizeof(path), "/dopus-no-such-dir:%s", bin);
	setenv("PATH", path, 1);
	check(launchhost_has_program("dopus-test-wine"), "a program in a later PATH entry is found");
	check(!launchhost_has_program("dopus-no-such-program"), "a missing program is not found");
	snprintf(path, sizeof(path), "%s/dopus-test-wine", bin);
	chmod(path, 0644);
	check(!launchhost_has_program("dopus-test-wine"), "a file without execute bit is no program");
	chmod(path, 0755);
	snprintf(path, sizeof(path), "%s/dopus-test-dir", bin);
	mkdir(path, 0755);
	check(!launchhost_has_program("dopus-test-dir"), "a directory is no program");
	setenv("PATH", "/dopus-no-such-dir:", 1);
	if (getcwd(cwd, sizeof(cwd)) && chdir(bin) == 0)
	{
		check(launchhost_has_program("dopus-test-wine"), "an empty PATH entry is the current directory");
		check(chdir(cwd) == 0, "back to the directory of the test");
	}
	else
		check(0, "current directory");
	if (saved)
		setenv("PATH", saved, 1);
	else
		unsetenv("PATH");
	free(saved);
	rmdir(path);
	snprintf(path, sizeof(path), "%s/dopus-test-wine", bin);
	unlink(path);
	rmdir(bin);
}

int main(int argc, char **argv)
{
	char path[4096], out[4096], line[4096];
	char **env;
	int i;

	if (argc != 4)
	{
		fprintf(stderr, "usage: launch-host <AxRT program> <shared library> <work directory>\n");
		return 2;
	}
	mkdir(argv[3], 0755);
	check_long_names(argv[3]);

	{
		char *success[] = {"/bin/sh", "-c", "exit 0", 0};
		char *failure[] = {"/bin/sh", "-c", "exit 7", 0};
		int exit_ok;

		check(launchhost_spawn_wait(0, success, &exit_ok) == 0 && exit_ok, "wait reports a successful child");
		check(launchhost_spawn_wait(0, failure, &exit_ok) == 0 && !exit_ok,
			  "wait distinguishes a failed child from a failed start");
	}

	check(launchhost_kind(argv[1]) == LAUNCH_AXRT, "AxRT program goes to LoadSeg()");
	check(launchhost_kind("/proc/self/exe") == LAUNCH_NATIVE, "Linux program runs natively");
	chmod(argv[2], 0755);
	check(launchhost_kind(argv[2]) == LAUNCH_DOCUMENT, "executable shared library is a document");

	snprintf(path, sizeof(path), "%s/script.sh", argv[3]);
	write_file(path, "#!/bin/sh\nexit 0\n", 0755);
	check(launchhost_kind(path) == LAUNCH_NATIVE, "#! script with execute bit runs natively");
	chmod(path, 0644);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "#! script without execute bit is a document");
	snprintf(path, sizeof(path), "%s/text.txt", argv[3]);
	write_file(path, "some text\n", 0755);
	check(launchhost_kind(path) == LAUNCH_DOCUMENT, "text with execute bit is a document");
	check(launchhost_kind(argv[3]) == LAUNCH_NONE, "directory is none");
	snprintf(path, sizeof(path), "%s/missing", argv[3]);
	check(launchhost_kind(path) == LAUNCH_NONE, "missing file is none");
	check_windows_programs(argv[3]);
	check_program_search(argv[3]);

	// run-dopus: LC_ALL was set, FOO_SET was not set, NEW_SET was set
	setenv("LC_ALL", "C.UTF-8", 1);
	setenv("DOPUS_HOST_LC_ALL", "+pl_PL.UTF-8", 1);
	setenv("FOO_SET", "dopus only", 1);
	setenv("DOPUS_HOST_FOO_SET", "-", 1);
	unsetenv("NEW_SET");
	setenv("DOPUS_HOST_NEW_SET", "+a=b", 1);
	setenv("KEEP_ME", "kept", 1);
	if ((env = hostenv_environ()))
	{
		check(env_count(env, "LC_ALL=pl_PL.UTF-8") == 1 && !env_count(env, "LC_ALL=C.UTF-8"),
			  "saved value replaces a variable");
		check(!env_has_prefix(env, "FOO_SET="), "variable unset in the session is dropped");
		check(env_count(env, "NEW_SET=a=b") == 1, "variable set in the session comes back");
		check(env_count(env, "KEEP_ME=kept") == 1, "other variables stay");
		check(!env_has_prefix(env, "DOPUS_HOST_"), "no DOPUS_HOST_ variables");
		hostenv_free(env);
	}
	else
		check(0, "environment");

	// a started program: working directory, environment, no inherited file
	// descriptor (DOpus opens files without close-on-exec)
	{
		char cmd[256];
		char *sh[] = {"sh", "-c", cmd, 0};
		char *missing[] = {"dopus-no-such-program", 0};
		FILE *f;
		int fd;

		snprintf(out, sizeof(out), "%s/held", argv[3]);
		fd = open(out, O_CREAT | O_WRONLY, 0644);
		snprintf(cmd, sizeof(cmd),
				 "{ pwd; echo \"$LC_ALL\"; test -e /proc/$$/fd/%d && echo inherited || echo closed; } > started.tmp && "
				 "mv started.tmp started",
				 fd);
		snprintf(out, sizeof(out), "%s/started", argv[3]);
		unlink(out);
		check(fd >= 3 && launchhost_spawn(argv[3], sh) == 0, "program starts");
		for (i = 0; i < 100 && access(out, F_OK) != 0; i++)
			usleep(50000);
		line[0] = 0;
		if ((f = fopen(out, "r")))
		{
			size_t n = fread(line, 1, sizeof(line) - 1, f);
			line[n] = 0;
			fclose(f);
		}
		snprintf(path, sizeof(path), "%s\npl_PL.UTF-8\nclosed\n", argv[3]);
		check(!strcmp(line, path), "program runs in the directory with the session's LC_ALL, no DOpus file open");
		if (fd >= 0)
			close(fd);
		check(launchhost_spawn(argv[3], missing) == ENOENT, "missing program reports ENOENT");
	}

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed != 0;
}
