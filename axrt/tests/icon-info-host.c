/* icon-info-host <work directory>: checks Modules/icon/icon_info_host.c, the
   host side of the Information window, in a fixture directory. Sizes below
   1000 bytes in bytes ("1 byte"), above in units of 1000 with one decimal
   rounded half up and the grouped bytes after them, also at the step to the
   next unit and with the other separator. A directory: its items and their
   bytes, "Empty", "1 item"; "at least" when the time is up or a directory
   below it cannot be read (not as root). The comment of shared-mime-info
   (XDG_DATA_HOME first, entities decoded) before the MIME type, the type
   alone without one. Permissions with set-id and sticky bits, owner and
   group with their numbers, the dates in the format of the session, the
   file system and its free space. A link: its name and target, the rest of
   what it leads to; a broken link. Name and location of /, of a path with
   trailing slashes; errors of a missing and a relative path. The space of
   the file system of the fixture: the used share in the Use% of df. Setting
   the mode, and its error cut to fit. Prints "result: PASS" when every
   check passes. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "icon_info_host.h"
#include "icon_metadata_host.h"
#include "host-fixture.h"

static struct IconHostInfo info;

/* Workbench string lengths include the trailing NUL. The last three
   strings belong to NewIcons and must survive an edit byte for byte. */
static void check_metadata(void)
{
	static const unsigned char header[78] = {[0] = 0xe3, [1] = 0x10, [3] = 1, [47] = 1, [48] = 3, [57] = 1};
	static const char images[] =
		"\0\0\0\051*** DON'T EDIT THE FOLLOWING LINES!! ***\0"
		"\0\0\0\010IM1=abc\0\0\0\0\010IM2=xyz";
	static const char initial[] = "\0\0\0\024\0\0\0\004OLD";
	const char *tools[] = {"NEW=123", NULL};
	struct IconMetadata change = {.default_tool = "C:Test",
								  .tools = tools,
								  .set_stack = 1,
								  .stack = 16384,
								  .mask = 0x08000000,
								  .flags = 0x08000000};
	const char *path = at("NewIcon.info");
	char error[256] = "";
	FILE *f = fopen(path, "wb");
	if (!f)
	{
		check(0, "create a Workbench icon");
		return;
	}
	fwrite(header, 1, sizeof(header), f);
	fwrite(initial, 1, sizeof(initial), f);
	fwrite(images, 1, sizeof(images), f);
	fclose(f);
	check_got(iconhost_write_metadata(path, &change, error, sizeof(error)) == 1, "edit a NewIcon", error);
	const unsigned char *p = (const unsigned char *)path_text(path);
	static const char text[] = "\0\0\0\007C:Test\0\0\0\0\024\0\0\0\010NEW=123";
	check(p[44] == 8 && p[47] == 1 && p[76] == 64 && !memcmp(p + 78, text, sizeof(text)),
		  "icon flags, revision, stack, default tool and tool types");
	check(!memcmp(p + 78 + sizeof(text), images, sizeof(images)), "both original NewIcons strings and marker");
	/* A short image string must fail before replacement. */
	off_t truncated = 78 + sizeof(text) + sizeof(images) - 2;
	unsigned char before[256];
	memcpy(before, p, truncated);
	change.stack = 8192;
	check(!truncate(path, truncated) && !iconhost_write_metadata(path, &change, error, sizeof(error)) &&
			  !memcmp(before, path_text(path), truncated),
		  "a truncated icon stays intact");
}

/* check() of a text, with what it was when it differs */
static void check_text(const char *got, const char *want, const char *what)
{
	check(!strcmp(got, want), what);
	if (strcmp(got, want))
		printf("     got [%s], want [%s]\n", got, want);
}

/* A sparse file of size bytes */
static void sized_file(const char *name, long size)
{
	int fd = open(at(name), O_WRONLY | O_CREAT | O_TRUNC, 0644);

	if (fd >= 0)
	{
		if (ftruncate(fd, size))
			perror(name);
		close(fd);
	}
}

/* iconhost_info() of a name in the fixture */
static int info_of(const char *name, char separator, int budget_ms)
{
	return iconhost_info(at(name), separator, budget_ms, &info);
}

static void size_of(long size, char separator, const char *want, const char *what)
{
	sized_file("sized", size);
	info_of("sized", separator, 1000);
	check_text(info.size, want, what);
}

int main(int argc, char **argv)
{
	struct timespec times[2] = {{86400, 0}, {0, 0}};
	char text[2600], error[512];
	struct passwd *pw;
	struct group *gr;
	struct stat st;
	int root = geteuid() == 0;

	if (argc != 2)
	{
		fprintf(stderr, "usage: icon-info-host <work directory>\n");
		return 2;
	}
	snprintf(work, sizeof(work), "%s/icon-info-host", argv[1]);
	if (snprintf(text, sizeof(text), "chmod -R u+rwx '%s' 2>/dev/null; rm -rf '%s'", work, work) >= (int)sizeof(text) ||
		system(text) || mkdir(work, 0700))
		return 2;
	/* The dates in the C locale and UTC; a comment of shared-mime-info of
	   our own for directories */
	unsetenv("DOPUS_HOST_LC_ALL");
	setenv("LC_ALL", "C", 1);
	setenv("TZ", "UTC", 1);
	mkdir(at("data"), 0700);
	mkdir(at("data/mime"), 0700);
	mkdir(at("data/mime/inode"), 0700);
	write_file("data/mime/inode/directory.xml",
			   "<?xml version=\"1.0\"?>\n<mime-type type=\"inode/directory\">\n"
			   "  <comment>Folder &lt;of &amp; test&gt;</comment>\n"
			   "  <comment xml:lang=\"pl\">Katalog</comment>\n</mime-type>\n");
	setenv("XDG_DATA_HOME", at("data"), 1);

	/* Sizes */
	size_of(1, ',', "1 byte", "size: 1 byte");
	size_of(0, ',', "0 bytes", "size: 0 bytes");
	size_of(999, ',', "999 bytes", "size: 999 bytes, no unit yet");
	size_of(1000, ',', "1.0 kB (1,000 bytes)", "size: 1000 bytes is 1.0 kB");
	size_of(1049, ',', "1.0 kB (1,049 bytes)", "size: rounded down below the half");
	size_of(1050, ',', "1.1 kB (1,050 bytes)", "size: rounded up at the half");
	size_of(999949, ',', "999.9 kB (999,949 bytes)", "size: 999,949 bytes stay kB");
	size_of(999950, ',', "1.0 MB (999,950 bytes)", "size: 999,950 bytes round up to the next unit");
	size_of(1234567, '.', "1,2 MB (1.234.567 bytes)", "size: separator . groups, the decimal is ,");
	size_of(1234567, 0, "1.2 MB (1234567 bytes)", "size: no separator, no grouping");
	size_of(5000000000L, ',', "5.0 GB (5,000,000,000 bytes)", "size: above 4 GB");

	/* Name, location, type and permissions of a file */
	write_file("five.txt", "text\n");
	chmod(at("five.txt"), 0640);
	check(info_of("five.txt", ',', 1000) == 1, "file: examined");
	check_text(info.name, "five.txt", "file: name");
	check_text(info.location, work, "file: location");
	check_text(info.size, "5 bytes", "file: size");
	check(strstr(info.type, "(text/plain)") != NULL, "file: MIME type after its comment");
	check_text(info.permissions, "-rw-r----- (0640)", "file: permissions");
	check(info.mode == 0640 && !info.directory && !info.target[0], "file: mode, not a directory, no target");

	/* Owner, group, dates, file system */
	pw = getpwuid(getuid());
	gr = getgrgid(getgid());
	snprintf(text, sizeof(text), "%s (%u)", pw ? pw->pw_name : "?", (unsigned int)getuid());
	check_text(info.owner, text, "file: owner with its number");
	snprintf(text, sizeof(text), "%s (%u)", gr ? gr->gr_name : "?", (unsigned int)getgid());
	check_text(info.group, text, "file: group with its number");
	utimensat(AT_FDCWD, at("five.txt"), times, 0);
	info_of("five.txt", ',', 1000);
	check_text(info.modified, "01/01/70 00:00:00", "file: modified, in the format of the session");
	check_text(info.accessed, "01/02/70 00:00:00", "file: accessed");
	check(strstr(info.volume, " on /") != NULL, "file: its file system");
	check(strstr(info.free_space, " of ") != NULL, "file: free space of that file system");

	/* Set-id and sticky bits */
	chmod(at("five.txt"), 04755);
	info_of("five.txt", ',', 1000);
	check_text(info.permissions, "-rwsr-xr-x (4755)", "permissions: set-user-id with execute");
	check(info.mode == 04755, "permissions: mode keeps set-user-id");
	chmod(at("five.txt"), 02644);
	info_of("five.txt", ',', 1000);
	check_text(info.permissions, "-rw-r-Sr-- (2644)", "permissions: set-group-id without execute");
	mkdir(at("sticky"), 0700);
	chmod(at("sticky"), 01777);
	info_of("sticky", ',', 1000);
	check_text(info.permissions, "drwxrwxrwt (1777)", "permissions: sticky directory");
	chmod(at("sticky"), 01776);
	info_of("sticky", ',', 1000);
	check_text(info.permissions, "drwxrwxrwT (1776)", "permissions: sticky without execute");

	/* Directories */
	mkdir(at("empty"), 0700);
	info_of("empty", ',', 1000);
	check_text(info.size, "Empty", "directory: empty");
	check(info.directory && info.counted, "directory: counted");
	check_text(
		info.type, "Folder <of & test> (inode/directory)", "directory: comment of XDG_DATA_HOME, entities decoded");
	mkdir(at("one"), 0700);
	write_file("one/zero", "");
	info_of("one", ',', 1000);
	check_text(info.size, "1 item, totalling 0 bytes", "directory: 1 item");
	mkdir(at("tree"), 0700);
	mkdir(at("tree/sub"), 0700);
	sized_file("tree/a", 3000);
	sized_file("tree/b", 5000);
	sized_file("tree/sub/c", 2000);
	if (symlink("a", at("tree/link-a")))
		perror("link-a");
	info_of("tree/", ',', 1000);
	check_text(
		info.size, "5 items, totalling 13.0 kB (13,000 bytes)", "directory: items below it, a link counts its target");
	check_text(info.name, "tree", "directory: name without the trailing slash");
	check_text(info.location, work, "directory: location");
	info_of("tree", ',', 0);
	check(!info.counted && !strncmp(info.size, "at least ", 9) && strstr(info.size, "totalling at least "),
		  "directory: at least, when the time is up");
	if (!root)
	{
		mkdir(at("locked"), 0700);
		mkdir(at("locked/inner"), 0700);
		write_file("locked/inner/x", "x");
		chmod(at("locked/inner"), 0);
		info_of("locked", ',', 1000);
		check(!info.counted, "directory: not all counted with an unreadable directory below it");
		check_text(info.size, "at least 1 item, totalling at least 0 bytes", "directory: at least, unreadable below");
		chmod(at("locked/inner"), 0700);
		chmod(at("locked"), 0600);
		info_of("locked", ',', 1000);
		check(!info.counted && !strncmp(info.size, "at least ", 9),
			  "directory: at least, entries that cannot be examined");
		chmod(at("locked"), 0700);
	}
	else
		printf("SKIP unreadable directories: running as root\n");

	/* Symbolic links */
	write_file("target.txt", "hello\n");
	chmod(at("target.txt"), 0600);
	if (symlink("target.txt", at("l-file")) || symlink("missing", at("l-broken")) || symlink("tree", at("l-dir")))
		perror("symlink");
	info_of("l-file", ',', 1000);
	check_text(info.name, "l-file", "link: its own name");
	check_text(info.target, "target.txt", "link: its target");
	check(!strncmp(info.type, "Link to ", 8) && strstr(info.type, "(text/plain)"), "link: type of its target");
	check_text(info.size, "6 bytes", "link: size of its target");
	check(info.mode == 0600, "link: permissions of its target");
	info_of("l-broken", ',', 1000);
	check(!strncmp(info.type, "Broken link (", 13) && strstr(info.type, "inode/symlink"), "link: broken");
	check(!info.size[0] && !strcmp(info.target, "missing"), "link: broken, no size, its target");
	info_of("l-dir", ',', 1000);
	check(info.directory && info.counted && !strcmp(info.size, "5 items, totalling 13.0 kB (13,000 bytes)"),
		  "link: to a directory, what is in it");

	/* A type without a comment: no shared-mime-info in reach */
	setenv("XDG_DATA_HOME", at("empty"), 1);
	setenv("XDG_DATA_DIRS", at("empty"), 1);
	mkfifo(at("fifo"), 0600);
	info_of("fifo", ',', 1000);
	check_text(info.type, "inode/fifo", "type: the MIME type alone without a comment");
	check(info.permissions[0] == 'p' && !info.size[0], "type: a fifo, no size");

	/* The root, errors */
	check(iconhost_info("/", ',', 50, &info) == 1, "root: examined");
	check(!strcmp(info.name, "/") && !info.location[0], "root: name /, no location");
	check(iconhost_info("/etc", ',', 0, &info) == 1 && !strcmp(info.location, "/"), "a directory of /: location /");
	errno = 0;
	check(!info_of("nothing", ',', 1000) && errno == ENOENT, "error: a missing object, ENOENT");
	errno = 0;
	check(!iconhost_info("relative", ',', 1000, &info) && errno == EINVAL, "error: a relative path, EINVAL");

	/* The space of a file system: the share of the pie of the Information
	   window rounds up to the Use% of df */
	{
		struct IconHostSpace space;
		char command[sizeof(work) + 64], line[32];
		int percent = -1;
		FILE *df;

		snprintf(command, sizeof(command), "df --output=pcent '%s' | tail -n 1", work);
		if ((df = popen(command, "r")))
		{
			if (fgets(line, sizeof(line), df))
				percent = atoi(line);
			pclose(df);
		}
		check(iconhost_disk_space(work, ',', &space) == 1 && space.used_permille >= 0 && space.used_permille <= 1000 &&
				  (space.used_permille + 9) / 10 == percent,
			  "space: the used share is the Use% of df");
		if ((space.used_permille + 9) / 10 != percent)
			printf("     got %d per mille, df %d%%\n", space.used_permille, percent);
	}

	/* Setting the mode */
	check(iconhost_set_mode(at("target.txt"), 0604, error, sizeof(error)) == 1 && !stat(at("target.txt"), &st) &&
			  (st.st_mode & 07777) == 0604,
		  "set mode: written");
	error[0] = 0;
	check(!iconhost_set_mode(at("nothing"), 0644, error, sizeof(error)), "set mode: a missing object fails");
	check_text(error, strerror(ENOENT), "set mode: why");
	check(!iconhost_set_mode(at("nothing"), 0644, error, 5) && !strcmp(error, "No s"),
		  "set mode: the reason cut to fit");

	/* A medium whose name UDisks2 may change */
	check(iconhost_media_label("/media/ann/DISK", "/dev/sdb1", "/media/ann/DISK", 0, "ann") &&
			  iconhost_media_label("/media/ann/DISK/", "/dev/sdb1", "/media/ann/DISK", 0, "ann") &&
			  iconhost_media_label("/run/media/ann/My Disk", "/dev/mapper/x", "/run/media/ann/My Disk", 0, "ann"),
		  "media label: a medium of the user, at its mount point");
	check(!iconhost_media_label("/media/ann/DISK/x", "/dev/sdb1", "/media/ann/DISK", 0, "ann") &&
			  !iconhost_media_label("/media/ann", "/dev/sdb1", "/media/ann", 0, "ann"),
		  "media label: only the mount point itself");
	check(!iconhost_media_label("/media/ann/DISK", "/dev/sdb1", "/media/ann/DISK", 1, "ann"),
		  "media label: not when read-only");
	check(!iconhost_media_label("/media/ann/NAS", "nas:/share", "/media/ann/NAS", 0, "ann") &&
			  !iconhost_media_label("/media/ann/T", "tmpfs", "/media/ann/T", 0, "ann") &&
			  !iconhost_media_label("/media/ann/D", "/dev/", "/media/ann/D", 0, "ann"),
		  "media label: only from a device file");
	check(!iconhost_media_label("/media/bob/DISK", "/dev/sdb1", "/media/bob/DISK", 0, "ann") &&
			  !iconhost_media_label("/media/annex/DISK", "/dev/sdb1", "/media/annex/DISK", 0, "ann") &&
			  !iconhost_media_label("/mnt/DISK", "/dev/sdb1", "/mnt/DISK", 0, "ann") &&
			  !iconhost_media_label("/media/DISK", "/dev/sdb1", "/media/DISK", 0, "ann") &&
			  !iconhost_media_label("/media/ann/a/b", "/dev/sdb1", "/media/ann/a/b", 0, "ann") &&
			  !iconhost_media_label("/", "/dev/sda2", "/", 0, "ann") &&
			  !iconhost_media_label("/media//DISK", "/dev/sdb1", "/media//DISK", 0, ""),
		  "media label: only where the desktop mounts media of the user");
	{
		struct passwd *me = getpwuid(getuid());
		char point[ICONHOST_TEXT];

		snprintf(point, sizeof(point), "/media/%s/DISK", me ? me->pw_name : "?");
		check(me && iconhost_media_label(point, "/dev/sdb1", point, 0, NULL), "media label: the user of the process");
	}

	check_metadata();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	snprintf(text, sizeof(text), "chmod -R u+rwx '%s' 2>/dev/null; rm -rf '%s'", work, work);
	if (!failed && system(text))
		return 1;
	return failed;
}
