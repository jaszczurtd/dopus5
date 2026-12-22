/* Long name probe for the AxRT emul-handler (alt-runtime-dopus): names of
   Linux are up to 255 bytes, a FileInfoBlock holds 107 characters of a name.
   Examine() of an object with a long name works and gives the first 107
   characters; a program that gives back a name cut there (from ExNext() or
   the path of NameFromLock()) reaches the long entry of the host with it:
   Open() reads it, Lock() of a cut path inside a drawer of a long name works,
   and DeleteFile() deletes the host file.
   Usage: META_DIR=<directory as an AmigaDOS path on ROOT:> longnames */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/exall.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define CUT 107 /* characters of a name in a FileInfoBlock */

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-52s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

/* name of <len> characters: <first>-long-name-...-end */
static void long_name(char *out, char first, int len)
{
	int i;

	out[0] = first;
	for (i = 1; i < len; i++)
		out[i] = "-long-name"[(i - 1) % 10];
	memcpy(out + len - 4, "-end", 4);
	out[len] = 0;
}

static int host_write(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

	if (fd < 0)
		return 0;
	if (write(fd, text, strlen(text)) != (ssize_t)strlen(text))
	{
		close(fd);
		return 0;
	}
	return close(fd) == 0;
}

static void read_file(const char *path, char *out, int len)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
	LONG got = 0;

	out[0] = 0;
	if (fh)
	{
		got = Read(fh, out, len - 1);
		Close(fh);
	}
	out[got > 0 ? got : 0] = 0;
}

/* ExNext's FileInfoBlock contains both the cut name and the native directory
   position. DOpus uses the position to distinguish same-prefix entries. */
static int check_collision_positions(const char *dir, const char *hostdir, struct FileInfoBlock *fib)
{
	static char prefix[CUT + 1], names[3][256], path[1024];
	const char *contents[] = {"1", "22", "333"};
	long positions[3] = {0};
	int ok = 1, seen = 0;
	struct dirent *ent;
	DIR *stream;
	BPTR lock;

	memset(prefix, 'p', CUT);
	prefix[CUT] = 0;
	snprintf(names[0], sizeof(names[0]), "%s", prefix);
	snprintf(names[1], sizeof(names[1]), "%s-one", prefix);
	snprintf(names[2], sizeof(names[2]), "%s-two", prefix);
	for (int i = 0; i < 3; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", hostdir, names[i]);
		if (!host_write(path, contents[i]))
			ok = 0;
	}
	if (ok && (stream = opendir(hostdir)))
	{
		while ((ent = readdir(stream)))
			for (int i = 0; i < 3; i++)
				if (!strcmp(ent->d_name, names[i]))
					positions[i] = telldir(stream);
		closedir(stream);
	}
	if (ok && (lock = Lock((CONST_STRPTR)dir, SHARED_LOCK)))
	{
		if (Examine(lock, fib))
			while (ExNext(lock, fib))
			{
				if (!strcmp(fib->fib_FileName, prefix))
				{
					long size = fib->fib_Size;

					if (size >= 1 && size <= 3 && positions[size - 1] > 0 && fib->fib_DiskKey == positions[size - 1])
						seen |= 1 << (size - 1);
				}
			}
		UnLock(lock);
	}
	for (int i = 0; i < 3; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", hostdir, names[i]);
		unlink(path);
	}
	return seen == 7;
}

int main(int argc, char **argv)
{
	static char dir[512], hostdir[512], file[256], drawer[256], inner[256], path[1024], hostpath[1024], cut[CUT + 1],
		buf[1024], detail[1200];
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	BPTR lock;
	LONG err = 0;
	int ok, n;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!fib || !getenv("META_DIR") || strncmp(getenv("META_DIR"), "ROOT:", 5))
	{
		printf("set META_DIR to an AmigaDOS directory on ROOT:\n");
		return 20;
	}
	snprintf(dir, sizeof(dir), "%s/longnames", getenv("META_DIR"));
	snprintf(hostdir, sizeof(hostdir), "/%s/longnames", getenv("META_DIR") + 5);
	long_name(file, 'f', 200);
	long_name(drawer, 'd', 130);
	long_name(inner, 'i', 150);
	mkdir(hostdir, 0755);
	snprintf(hostpath, sizeof(hostpath), "%s/%s", hostdir, file);
	ok = host_write(hostpath, "long file");
	snprintf(hostpath, sizeof(hostpath), "%s/%s", hostdir, drawer);
	ok = ok && mkdir(hostpath, 0755) == 0;
	snprintf(hostpath, sizeof(hostpath), "%s/%s/%s", hostdir, drawer, inner);
	ok = ok && host_write(hostpath, "inner file");
	result("host files of 200 and 130/150 characters", ok, 0);
	result("AxRT positions identify all entries with one prefix", check_collision_positions(dir, hostdir, fib), 0);

	/* Examine() of the whole name: the first 107 characters */
	snprintf(path, sizeof(path), "%s/%s", dir, file);
	ok = 0;
	if ((lock = Lock((CONST_STRPTR)path, SHARED_LOCK)))
	{
		if (!(ok = Examine(lock, fib)))
			err = IoErr();
		UnLock(lock);
	}
	else
		err = IoErr();
	snprintf(detail, sizeof(detail), "(IoErr %ld, %d characters)", (long)err, ok ? (int)strlen(fib->fib_FileName) : 0);
	result("Examine() of a name of 200 characters works", ok && strlen(fib->fib_FileName) == CUT, detail);

	/* ExNext() gives the cut name; Open() with it reads the long file */
	cut[0] = 0;
	if ((lock = Lock((CONST_STRPTR)dir, SHARED_LOCK)))
	{
		if (Examine(lock, fib))
			while (ExNext(lock, fib))
				if (fib->fib_FileName[0] == 'f')
					snprintf(cut, sizeof(cut), "%s", fib->fib_FileName);
		UnLock(lock);
	}
	snprintf(path, sizeof(path), "%s/%s", dir, cut);
	read_file(path, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(%d characters from ExNext(): \"%s\")", (int)strlen(cut), buf);
	result(
		"Open() with the name from ExNext() reads the file", strlen(cut) == CUT && !strcmp(buf, "long file"), detail);

	/* NameFromLock() inside the long drawer: a path with two cut names,
	   which Lock() and Open() reach again */
	snprintf(path, sizeof(path), "%s/%s/%s", dir, drawer, inner);
	buf[0] = 0;
	if ((lock = Lock((CONST_STRPTR)path, SHARED_LOCK)))
	{
		NameFromLock(lock, (STRPTR)buf, sizeof(buf));
		UnLock(lock);
	}
	n = strlen(buf);
	snprintf(path, sizeof(path), "%s", buf);
	read_file(path, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(path of %d characters: \"%s\")", n, buf);
	result("Open() with the path of NameFromLock() reads the file", n > 0 && !strcmp(buf, "inner file"), detail);

	/* DeleteFile() with the cut name deletes the host file */
	snprintf(path, sizeof(path), "%s/%s", dir, cut);
	snprintf(hostpath, sizeof(hostpath), "%s/%s", hostdir, file);
	ok = cut[0] && DeleteFile((CONST_STRPTR)path);
	result("DeleteFile() with the cut name deletes the host file", ok && access(hostpath, F_OK) != 0, 0);

	unlink(hostpath);
	snprintf(hostpath, sizeof(hostpath), "%s/%s/%s", hostdir, drawer, inner);
	unlink(hostpath);
	snprintf(hostpath, sizeof(hostpath), "%s/%s", hostdir, drawer);
	rmdir(hostpath);
	rmdir(hostdir);
	FreeDosObject(DOS_FIB, fib);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 5 : 0;
}
