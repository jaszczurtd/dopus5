/* places-desktop-host: checks Program/linux_places_desktop_host.c, a host
   program. Without a list of its own the device list adds the places of the
   desktop: the local bookmarks of GTK (the label, else the last part of the
   path, %XX decoded; other locations and broken ones left out), the network
   locations GVfs mounted (a name of kind and server, no hidden entries, no
   files) and Recent, a directory of links to the newest existing local files
   of recently-used.xbel, a repeated name with " (2)". Recent is made again
   only when the xbel file changed, and then only the links go. Prints
   "result: PASS" when every check passes. */
#define _DEFAULT_SOURCE
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "host-fixture.h"
#include "linux_places_desktop_host.h"

#define MAX_FOUND 16

typedef struct
{
	int count;
	char name[MAX_FOUND][256], path[MAX_FOUND][PATH_MAX];
} Found;

static void add(void *data, const char *name, const char *path)
{
	Found *found = data;

	if (found->count < MAX_FOUND)
	{
		snprintf(found->name[found->count], sizeof(found->name[0]), "%s", name);
		snprintf(found->path[found->count], sizeof(found->path[0]), "%s", path);
	}
	found->count++;
}

static void make_dir(const char *path)
{
	mkdir(path, 0755);
}

/* "name=target" of the link name in dir, "-" for no link */
static const char *link_of(const char *dir, const char *name)
{
	static char text[PATH_MAX * 2];
	char path[PATH_MAX], target[PATH_MAX];
	ssize_t len;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if ((len = readlink(path, target, sizeof(target) - 1)) < 0)
		return "-";
	target[len] = 0;
	snprintf(text, sizeof(text), "%s=%s", name, target);
	return text;
}

static int links_in(const char *dir)
{
	char command[PATH_MAX + 64], line[64] = "";
	FILE *p;

	snprintf(command, sizeof(command), "find '%s' -mindepth 1 -type l | wc -l", dir);
	if ((p = popen(command, "r")))
	{
		if (!fgets(line, sizeof(line), p))
			line[0] = 0;
		pclose(p);
	}
	return atoi(line);
}

static void bookmarks(void)
{
	char text[PATH_MAX * 8], got[512];
	Found found = {0};
	int count;

	make_dir(at("Stuff dir"));
	make_dir(at("plain"));
	make_dir(at("local"));
	make_dir(at("trail"));
	fits(snprintf(text,
				  sizeof(text),
				  "file://%s/Stuff%%20dir Label one\n"
				  "file://%s/plain\r\n"
				  "file://localhost%s/local\n"
				  "sftp://example.com/home/bob Remote\n"
				  "file://otherhost%s/plain Other host\n"
				  "file://%s/bad%%2 Broken\n"
				  "file://%s/nul%%00 Nul\n"
				  "file:/// Root\n"
				  "file:///\n"
				  "file://%s/trail/\n"
				  "file://%s/plain Work: a/b\n"
				  "\n",
				  work,
				  work,
				  work,
				  work,
				  work,
				  work,
				  work,
				  work),
		 sizeof(text));
	write_path(at("bookmarks"), text);
	count = placeshost_bookmarks(at("bookmarks"), add, &found);
	fits(snprintf(got,
				  sizeof(got),
				  "%d: %.40s, %.40s, %.40s, %.40s, %.40s, %.40s",
				  count,
				  found.name[0],
				  found.name[1],
				  found.name[2],
				  found.name[3],
				  found.name[4],
				  found.name[5]),
		 sizeof(got));
	check_got(count == 6 && found.count == 6, "local bookmarks only", got);
	check_got(!strcmp(found.name[0], "Label one") && !strcmp(found.path[0], at("Stuff dir")),
			  "a label and a decoded path",
			  found.path[0]);
	check_got(!strcmp(found.name[1], "plain") && !strcmp(found.path[1], at("plain")),
			  "no label: the last part, a CR LF line end",
			  found.name[1]);
	check_got(
		!strcmp(found.name[2], "local") && !strcmp(found.path[2], at("local")), "file://localhost/", found.path[2]);
	check_got(!strcmp(found.name[3], "Root") && !strcmp(found.path[3], "/"), "the root with a label", found.path[3]);
	check_got(!strcmp(found.name[4], "trail"), "a slash at the end: the last part without it", found.name[4]);
	check_got(!strcmp(found.name[5], "Work- a-b"), "a colon and a slash of a label as a dash", found.name[5]);

	found.count = 0;
	check_got(placeshost_bookmarks(at("no-bookmarks"), add, &found) == 0 && !found.count, "no bookmarks file", "0");

	// The default file: $XDG_CONFIG_HOME/gtk-3.0/bookmarks
	make_dir(at("config"));
	make_dir(at("config/gtk-3.0"));
	snprintf(text, sizeof(text), "file://%s/plain Default\n", work);
	write_path(at("config/gtk-3.0/bookmarks"), text);
	setenv("XDG_CONFIG_HOME", at("config"), 1);
	found.count = 0;
	count = placeshost_bookmarks(NULL, add, &found);
	check_got(count == 1 && !strcmp(found.name[0], "Default"),
			  "$XDG_CONFIG_HOME/gtk-3.0/bookmarks",
			  count ? found.name[0] : "none");
}

static void gvfs(void)
{
	static const struct
	{
		const char *mount, *name;
		int len;
	} names[] = {
		{"sftp:host=example.com,user=bob", "sftp example.com", 256},
		{"smb-share:server=nas,share=photos", "smb nas photos", 256},
		{"ftp:host=ftp.example.org,port=2121", "ftp ftp.example.org", 256},
		{"dav:ssl=true,host=dav.example.org", "dav dav.example.org", 256},
		{"sftp:host=%5Bfe80%3A%3A1%5D,user=bob", "sftp [fe80--1]", 256},
		{"plainname", "plainname", 256},
		{"sftp:host=example.com", "sftp ex", 8},
	};
	char name[256], got[600];
	Found found = {0};
	size_t n;
	int count, sftp = -1, smb = -1, i;

	for (n = 0; n < sizeof(names) / sizeof(names[0]); n++)
	{
		placeshost_gvfs_name(names[n].mount, name, names[n].len);
		snprintf(got, sizeof(got), "%s: %s", names[n].mount, name);
		check_got(!strcmp(name, names[n].name), "the name of a GVfs location", got);
	}

	make_dir(at("gvfs"));
	make_dir(at("gvfs/sftp:host=a.example"));
	make_dir(at("gvfs/smb-share:server=b,share=c"));
	make_dir(at("gvfs/.hidden"));
	write_path(at("gvfs/file"), "x");
	count = placeshost_gvfs(at("gvfs"), add, &found);
	for (i = 0; i < found.count && i < MAX_FOUND; i++)
	{
		if (!strcmp(found.name[i], "sftp a.example") && !strcmp(found.path[i], at("gvfs/sftp:host=a.example")))
			sftp = i;
		if (!strcmp(found.name[i], "smb b c"))
			smb = i;
	}
	snprintf(got, sizeof(got), "%d found", count);
	check_got(count == 2 && sftp >= 0 && smb >= 0, "the GVfs directories, no hidden entry, no file", got);
	found.count = 0;
	check_got(placeshost_gvfs(at("no-gvfs"), add, &found) == 0, "no GVfs directory", "0");
}

static void recent(void)
{
	char text[PATH_MAX * 12], out[PATH_MAX], dir[PATH_MAX], small[PATH_MAX], got[PATH_MAX * 2];
	struct stat st;
	int ok;

	make_dir(at("files"));
	make_dir(at("files/sub"));
	write_path(at("files/a.txt"), "a");
	write_path(at("files/sub/a.txt"), "sub a");
	write_path(at("files/b.txt"), "b");
	write_path(at("files/Space name.txt"), "s");
	write_path(at("files/amp&name.txt"), "&");
	write_path(at("files/other.txt"), "o");
	snprintf(text,
			 sizeof(text),
			 "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			 "<xbel version=\"1.0\" xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\">\n"
			 "  <bookmark href=\"file://%s/files/a.txt\" added=\"2026-11-01T10:00:00Z\" "
			 "modified=\"2026-12-01T10:00:00.000000Z\" visited=\"2026-12-01T10:00:00Z\">\n"
			 "  </bookmark>\n"
			 "  <bookmark href=\"file://%s/files/sub/a.txt\" modified=\"2026-12-03T10:00:00.000000Z\"/>\n"
			 "  <bookmark href=\"file://%s/files/b.txt\" modified=\"2026-12-02T10:00:00.000000Z\"/>\n"
			 "  <bookmark href=\"file://%s/files/gone.txt\" modified=\"2026-12-04T10:00:00.000000Z\"/>\n"
			 "  <bookmark href=\"https://example.com/x.txt\" modified=\"2026-12-05T10:00:00.000000Z\"/>\n"
			 "  <bookmark href=\"file://%s/files/Space%%20name.txt\" modified=\"2026-11-02T10:00:00.000000Z\"/>\n"
			 "  <bookmark\n    href=\"file://%s/files/amp&amp;name.txt\"\n"
			 "    modified=\"2026-11-03T10:00:00.000000Z\"/>\n"
			 "  <bookmark href=\"file://%s/files/a.txt\" modified=\"2026-10-01T10:00:00.000000Z\"/>\n"
			 "  <bookmark ahref=\"file://%s/files/other.txt\" modified=\"2026-12-09T10:00:00.000000Z\"/>\n"
			 "</xbel>\n",
			 work,
			 work,
			 work,
			 work,
			 work,
			 work,
			 work,
			 work);
	write_path(at("recently-used.xbel"), text);
	snprintf(dir, sizeof(dir), "%s", at("recent"));

	ok = placeshost_recent(at("recently-used.xbel"), dir, 50, out, sizeof(out));
	check_got(ok && !strcmp(out, dir), "the directory of Recent", out);
	snprintf(got, sizeof(got), "%s", link_of(dir, "a.txt"));
	check_got(!strcmp(strchr(got, '=') ? strchr(got, '=') + 1 : "", at("files/sub/a.txt")),
			  "the newest file has the plain name",
			  got);
	snprintf(got, sizeof(got), "%s", link_of(dir, "a.txt (2)"));
	check_got(!strcmp(strchr(got, '=') ? strchr(got, '=') + 1 : "", at("files/a.txt")),
			  "an older file of the same name: \" (2)\", once",
			  got);
	ok = strcmp(link_of(dir, "b.txt"), "-") && !strcmp(link_of(dir, "gone.txt"), "-");
	check_got(ok, "a missing file left out", "gone.txt");
	ok = strcmp(link_of(dir, "Space name.txt"), "-") != 0;
	snprintf(got, sizeof(got), "%s", link_of(dir, "amp&name.txt"));
	check_got(ok && strcmp(got, "-"), "%20 and &amp; decoded, an attribute after a line break", got);
	snprintf(got, sizeof(got), "%d links", links_in(dir));
	check_got(links_in(dir) == 5, "one link a local existing file, no repeat, no attribute of another name", got);

	// max
	snprintf(small, sizeof(small), "%s", at("recent-small"));
	ok = placeshost_recent(at("recently-used.xbel"), small, 2, out, sizeof(out));
	snprintf(got, sizeof(got), "%d links", links_in(small));
	check_got(
		ok && links_in(small) == 2 && strcmp(link_of(small, "a.txt"), "-") && strcmp(link_of(small, "b.txt"), "-"),
		"at most max links, the newest",
		got);

	// Not made again while the xbel file stays the same
	if (symlink("/", at("recent/extra")))
		perror("symlink");
	write_path(at("recent/keep"), "mine");
	ok = placeshost_recent(at("recently-used.xbel"), dir, 50, out, sizeof(out));
	check_got(
		ok && strcmp(link_of(dir, "extra"), "-"), "the xbel file unchanged: the links stay", link_of(dir, "extra"));

	// A changed xbel file: the links again, the other files stay
	snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n");
	write_path(at("recently-used.xbel"), text);
	ok = placeshost_recent(at("recently-used.xbel"), dir, 50, out, sizeof(out));
	snprintf(got, sizeof(got), "%d links, keep %s", links_in(dir), access(at("recent/keep"), F_OK) ? "gone" : "there");
	check_got(ok && !strcmp(link_of(dir, "extra"), "-") && links_in(dir) == 5 && !access(at("recent/keep"), F_OK),
			  "the xbel file changed: only the links made again",
			  got);

	// The file of the recent files gone: an empty directory
	unlink(at("recently-used.xbel"));
	ok = placeshost_recent(at("recently-used.xbel"), dir, 50, out, sizeof(out));
	snprintf(got, sizeof(got), "%d links", links_in(dir));
	check_got(ok && links_in(dir) == 0, "no xbel file: no links", got);

	// A link instead of the directory is refused
	if (symlink(dir, at("recent-link")))
		perror("symlink");
	check_got(!placeshost_recent(at("recently-used.xbel"), at("recent-link"), 50, out, sizeof(out)),
			  "a symbolic link as the directory refused",
			  at("recent-link"));
	check_got(
		!placeshost_recent(at("recently-used.xbel"), dir, 50, out, 4), "a directory longer than out refused", "len 4");

	// The defaults: $XDG_DATA_HOME/recently-used.xbel and
	// $XDG_CACHE_HOME/dopus5/recent, the missing directories made
	make_dir(at("data"));
	snprintf(text,
			 sizeof(text),
			 "<xbel version=\"1.0\">\n"
			 "<bookmark href=\"file://%s/files/b.txt\" modified=\"2026-12-02T10:00:00Z\"/>\n"
			 "</xbel>\n",
			 work);
	write_path(at("data/recently-used.xbel"), text);
	setenv("XDG_DATA_HOME", at("data"), 1);
	setenv("XDG_CACHE_HOME", at("cache/deeper"), 1);
	snprintf(dir, sizeof(dir), "%s", at("cache/deeper/dopus5/recent"));
	ok = placeshost_recent(NULL, NULL, 50, out, sizeof(out));
	check_got(
		ok && !strcmp(out, dir) && strcmp(link_of(dir, "b.txt"), "-") && !stat(dir, &st) && (st.st_mode & 0777) == 0700,
		"$XDG_CACHE_HOME/dopus5/recent, made with mode 0700, from $XDG_DATA_HOME",
		out);
}

int main(void)
{
	char command[PATH_MAX + 16];
	const char *tmp = getenv("TMPDIR");

	snprintf(work, sizeof(work), "%s/places-desktop-XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(work))
	{
		perror("mkdtemp");
		return 1;
	}
	bookmarks();
	gvfs();
	recent();
	snprintf(command, sizeof(command), "rm -rf '%s'", work);
	if (system(command))
		printf("could not remove %s\n", work);
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
