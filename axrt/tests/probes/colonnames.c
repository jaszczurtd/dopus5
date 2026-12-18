/* Names with ':' probe for the AxRT emul-handler: AmigaDOS reads ':' as the
   end of a volume name, Linux names may hold it. The runtime gives each ':'
   of a host name as U+F03A (<dos/hostnames.h>) and takes U+F03A back as
   ':'. ExNext(), ExAll() and Examine() give the names so, Lock(), Open()
   and NameFromLock() reach the objects with them, CreateDir(), Open() of a
   new file, Rename() and MakeLink() make host names with ':', ReadLink()
   gives targets so, a cut long name with ':' still reaches its entry, and
   a path with a raw ':' in a name after a drawer reaches that name.
   Usage: META_DIR=<directory as an AmigaDOS path on ROOT:> colonnames */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/exall.h>
#include <dos/hostnames.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define CUT 107 /* bytes of a name in a FileInfoBlock */
#define C HOSTNAME_COLON_UTF8

static int fails;
static char dir[512], hostdir[512];

static void result(const char *name, int ok, const char *detail)
{
	printf("%-60s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

/* host path of a name in the test directory */
static const char *host(const char *name)
{
	static char path[2][1024];
	static int n;

	n ^= 1;
	snprintf(path[n], sizeof(path[n]), "%s/%s", hostdir, name);
	return path[n];
}

/* AmigaDOS path of a name in the test directory */
static const char *amiga(const char *name)
{
	static char path[2][1024];
	static int n;

	n ^= 1;
	snprintf(path[n], sizeof(path[n]), "%s/%s", dir, name);
	return path[n];
}

static int host_write(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	int ok = fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text);

	return fd >= 0 && close(fd) == 0 && ok;
}

static void host_read(const char *path, char *out, int len)
{
	int fd = open(path, O_RDONLY);
	ssize_t got = fd >= 0 ? read(fd, out, len - 1) : 0;

	out[got > 0 ? got : 0] = 0;
	if (fd >= 0)
		close(fd);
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

static int write_file(const char *path, const char *text)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_NEWFILE);
	int ok = fh && Write(fh, (APTR)text, strlen(text)) == (LONG)strlen(text);

	return fh && Close(fh) && ok;
}

static int exists(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* ExNext() of the test directory: bit 0 for old<U+F03A>tmp, 1 for
   sftp<U+F03A>host=a.example; -1 when a name holds ':' */
static int listed(struct FileInfoBlock *fib, char *cut)
{
	int seen = 0;
	BPTR lock = Lock((CONST_STRPTR)dir, SHARED_LOCK);

	if (!lock)
		return 0;
	if (Examine(lock, fib))
		while (ExNext(lock, fib))
		{
			if (strchr(fib->fib_FileName, ':'))
				seen = -1;
			else if (seen >= 0 && !strcmp(fib->fib_FileName, "old" C "tmp"))
				seen |= 1;
			else if (seen >= 0 && !strcmp(fib->fib_FileName, "sftp" C "host=a.example"))
				seen |= 2;
			else if (fib->fib_FileName[0] == 'L')
				snprintf(cut, CUT + 1, "%s", fib->fib_FileName);
		}
	UnLock(lock);
	return seen;
}

/* ExAll() with ED_NAME and the pattern "old#?": the name it gives */
static void exall_name(char *out, int len)
{
	static UBYTE buffer[4096];
	char pattern[32];
	struct ExAllControl *eac = AllocDosObject(DOS_EXALLCONTROL, NULL);
	BPTR lock = Lock((CONST_STRPTR)dir, SHARED_LOCK);
	BOOL more;

	out[0] = 0;
	if (eac && lock && ParsePatternNoCase((CONST_STRPTR) "old#?", (STRPTR)pattern, sizeof(pattern)) >= 0)
	{
		eac->eac_LastKey = 0;
		eac->eac_MatchString = (STRPTR)pattern;
		do
		{
			more = ExAll(lock, (struct ExAllData *)buffer, sizeof(buffer), ED_NAME, eac);
			if (eac->eac_Entries)
				for (struct ExAllData *ead = (struct ExAllData *)buffer; ead; ead = ead->ed_Next)
					snprintf(out, len, "%s", (char *)ead->ed_Name);
		} while (more);
	}
	if (lock)
		UnLock(lock);
	if (eac)
		FreeDosObject(DOS_EXALLCONTROL, eac);
}

int main(int argc, char **argv)
{
	static char buf[1024], path[1024], cut[CUT + 1], longname[256], detail[1400];
	struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
	BPTR lock;
	LONG err;
	int ok, seen;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!fib || !getenv("META_DIR") || strncmp(getenv("META_DIR"), "ROOT:", 5))
	{
		printf("set META_DIR to an AmigaDOS directory on ROOT:\n");
		return 20;
	}
	snprintf(dir, sizeof(dir), "%s/colonnames", getenv("META_DIR"));
	snprintf(hostdir, sizeof(hostdir), "/%s/colonnames", getenv("META_DIR") + 5);

	/* host fixtures: old:tmp, sftp:host=a.example/inside, sub/old:tmp and a
	   name of 121 bytes with ':' (123 bytes as AmigaDOS has it) */
	mkdir(hostdir, 0755);
	memset(longname, 'a', 50);
	longname[0] = 'L';
	longname[50] = ':';
	memset(longname + 51, 'b', 70);
	longname[121] = 0;
	ok = host_write(host("old:tmp"), "colon file") && mkdir(host("sftp:host=a.example"), 0755) == 0 &&
		 host_write(host("sftp:host=a.example/inside"), "inside file") && mkdir(host("sub"), 0755) == 0 &&
		 host_write(host("sub/old:tmp"), "sub file") && host_write(host(longname), "long colon file");
	result("host files with ':' in their names", ok, 0);

	/* ExNext(): U+F03A for each ':' */
	seen = listed(fib, cut);
	snprintf(detail, sizeof(detail), "(seen %d)", seen);
	result("ExNext() gives ':' of names as U+F03A", seen == 3, detail);

	/* ExAll(): the same, also matched by a pattern */
	exall_name(buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("ExAll() gives the name with U+F03A", !strcmp(buf, "old" C "tmp"), detail);

	/* Lock() and Examine() with the name of AmigaDOS */
	ok = 0;
	err = 0;
	if ((lock = Lock((CONST_STRPTR)amiga("old" C "tmp"), SHARED_LOCK)))
	{
		ok = Examine(lock, fib) && !strcmp(fib->fib_FileName, "old" C "tmp") && fib->fib_Size == 10;
		UnLock(lock);
	}
	else
		err = IoErr();
	snprintf(detail, sizeof(detail), "(IoErr %ld)", (long)err);
	result("Lock() and Examine() of a name with U+F03A", ok, detail);

	/* Open() reads it */
	read_file(amiga("old" C "tmp"), buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("Open() of a name with U+F03A reads the host file", !strcmp(buf, "colon file"), detail);

	/* NameFromLock() inside a drawer with ':' gives the path back */
	buf[0] = 0;
	snprintf(path, sizeof(path), "%s", amiga("sftp" C "host=a.example/inside"));
	if ((lock = Lock((CONST_STRPTR)path, SHARED_LOCK)))
	{
		NameFromLock(lock, (STRPTR)buf, sizeof(buf));
		UnLock(lock);
	}
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("NameFromLock() gives the path with U+F03A back", !strcmp(buf, path), detail);

	/* A raw ':' after the volume: the object itself, not its parent */
	ok = 0;
	snprintf(path, sizeof(path), "%s/old:tmp", dir);
	if ((lock = Lock((CONST_STRPTR)path, SHARED_LOCK)))
	{
		ok = Examine(lock, fib) && !strcmp(fib->fib_FileName, "old" C "tmp") && fib->fib_Size == 10;
		UnLock(lock);
	}
	result("Lock() of a path with a raw ':' reaches that object", ok, 0);
	snprintf(path, sizeof(path), "%s/sftp:host=a.example/inside", dir);
	read_file(path, buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("Open() of a path with a raw ':' in a drawer reads the file", !strcmp(buf, "inside file"), detail);
	/* DeleteFile() gets the whole name from dos.library, Lock() the name
	   after the volume: both reach the same object */
	snprintf(path, sizeof(path), "%s/del:me", dir);
	ok = host_write(host("del:me"), "x") && DeleteFile((CONST_STRPTR)path) && !exists(host("del:me"));
	unlink(host("del:me"));
	result("DeleteFile() of a path with a raw ':' deletes that object", ok, 0);

	/* A raw ':' never moves a path to the root of the volume: no file
	   "escaped" in the test directory from a path below a missing drawer */
	snprintf(path, sizeof(path), "%s/none/x:%s/colonnames/escaped", dir, getenv("META_DIR") + 5);
	ok = !write_file(path, "escaped") && !exists(host("escaped"));
	unlink(host("escaped"));
	result("a new file under a missing drawer with ':' is not made", ok, 0);

	/* CreateDir(), a new file, Rename() and DeleteFile() with U+F03A */
	if ((lock = CreateDir((CONST_STRPTR)amiga("new" C "dir"))))
		UnLock(lock);
	result("CreateDir() makes a host directory with ':'", lock && exists(host("new:dir")), 0);
	ok = write_file(amiga("new" C "file"), "written");
	host_read(host("new:file"), buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("a new file with U+F03A is a host file with ':'", ok && !strcmp(buf, "written"), detail);
	ok = Rename((CONST_STRPTR)amiga("new" C "file"), (CONST_STRPTR)amiga("renamed" C "file"));
	result("Rename() to a name with U+F03A", ok && exists(host("renamed:file")) && !exists(host("new:file")), 0);
	ok = DeleteFile((CONST_STRPTR)amiga("renamed" C "file")) && DeleteFile((CONST_STRPTR)amiga("new" C "dir"));
	result("DeleteFile() of names with U+F03A", ok && !exists(host("renamed:file")) && !exists(host("new:dir")), 0);

	/* MakeLink(): a relative target with ':' after a drawer is a host link
	   to that name; Open() through the link reads the file */
	ok = MakeLink((CONST_STRPTR)amiga("link" C "to"), (SIPTR) "sub/old" C "tmp", TRUE);
	ok = ok && readlink(host("link:to"), buf, sizeof(buf) - 1) == (ssize_t)strlen("sub/old:tmp") &&
		 !strncmp(buf, "sub/old:tmp", strlen("sub/old:tmp"));
	result("MakeLink() of names with U+F03A makes a host link with ':'", ok, 0);
	read_file(amiga("link" C "to"), buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("Open() through that link reads its target", !strcmp(buf, "sub file"), detail);

	/* ReadLink() of an absolute host link: the target with U+F03A */
	snprintf(path, sizeof(path), "%s/sub/old:tmp", hostdir);
	ok = symlink(path, host("abs")) == 0;
	buf[0] = 0;
	if (ok && (lock = Lock((CONST_STRPTR)dir, SHARED_LOCK)))
	{
		struct DevProc *dp = GetDeviceProc((CONST_STRPTR)dir, NULL);

		ok = dp && ReadLink(dp->dvp_Port, lock, (CONST_STRPTR) "abs", (STRPTR)buf, sizeof(buf));
		if (dp)
			FreeDeviceProc(dp);
		UnLock(lock);
	}
	snprintf(path, sizeof(path), "%s", amiga("sub/old" C "tmp"));
	snprintf(detail, sizeof(detail), "(\"%s\")", buf);
	result("ReadLink() gives the target with U+F03A", ok && !strcmp(buf, path), detail);

	/* AddPart() and FilePart() keep a name with U+F03A whole */
	snprintf(path, sizeof(path), "%s", dir);
	ok = AddPart((STRPTR)path, (CONST_STRPTR) "old" C "tmp", sizeof(path)) && !strcmp(path, amiga("old" C "tmp")) &&
		 !strcmp((char *)FilePart((CONST_STRPTR)path), "old" C "tmp");
	result("AddPart() and FilePart() keep a name with U+F03A", ok, 0);

	/* A long name with ':', cut at 107 bytes as AmigaDOS has it, reaches
	   the host entry */
	read_file(amiga(cut), buf, sizeof(buf));
	snprintf(detail, sizeof(detail), "(%d bytes from ExNext(): \"%s\")", (int)strlen(cut), buf);
	result("Open() with a cut long name with U+F03A reads the file",
		   strlen(cut) == CUT && !strcmp(buf, "long colon file"),
		   detail);

	unlink(host("abs"));
	unlink(host("link:to"));
	unlink(host(longname));
	unlink(host("sub/old:tmp"));
	rmdir(host("sub"));
	unlink(host("sftp:host=a.example/inside"));
	rmdir(host("sftp:host=a.example"));
	unlink(host("old:tmp"));
	unlink(host("new:file"));
	unlink(host("renamed:file"));
	rmdir(host("new:dir"));
	rmdir(hostdir);
	FreeDosObject(DOS_FIB, fib);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 5 : 0;
}
