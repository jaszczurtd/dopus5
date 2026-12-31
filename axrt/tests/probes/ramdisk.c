/* RAM: probe for the AxRT runtime: RAM: is the volume "RAM Disk" on a host
   directory of the user with mode 0700 (AXRT_RAM_DIR, or
   /dev/shm/axrt-ram-<uid>), shared by AxRT programs and Linux programs, C
   stdio of the program reaches it through RAM: paths, links inside it and
   to ROOT: (META_DIR) are links to host paths, and clipboard.device keeps
   whole clips when several programs use it.
   Without RAM_ROLE it checks all that inside one process. run-tests.sh starts
   the roles as separate processes:
	 write, read    one program writes RAM:shared.txt (RAM_TOKEN), a later one
					reads it
	 private        the runtime refused the directory: RAM: is the program's
					own memory, and nothing reaches the directory
	 clip-a, clip-b two programs take turns on clipboard unit 1, each waiting
					for the other's clip (RAM_ROUNDS rounds)
	 clip-stress    writes and reads clips of changing sizes on unit 1 while
					another program does the same, both starting together
					(stress-<pid> files in the directory); every clip read
					must be whole, and some must come from the other program
					(RAM_ROUNDS rounds)
   Prints "result: PASS" when every check passes. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/io.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/clipboard.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

#define CLIP_UNIT 1
#define CLIP_MAX 8192

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-52s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
}

static int finish(void)
{
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 5 : 0;
}

static int write_file(const char *path, const char *text)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_NEWFILE);
	LONG len = strlen(text);
	int ok;

	if (!fh)
		return 0;
	ok = (Write(fh, (APTR)text, len) == len);
	Close(fh);
	return ok;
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

static void host_read(const char *path, char *out, int len)
{
	FILE *f = fopen(path, "r");
	size_t got = 0;

	out[0] = 0;
	if (f)
	{
		got = fread(out, 1, len - 1, f);
		fclose(f);
	}
	out[got] = 0;
}

/* --- clipboard.device, unit CLIP_UNIT ---------------------------------- */

static struct MsgPort *clip_port;
static struct IOClipReq *clip_io;

static int clip_open(void)
{
	if (!(clip_port = CreateMsgPort()))
		return 0;
	if (!(clip_io = (struct IOClipReq *)CreateIORequest(clip_port, sizeof(struct IOClipReq))))
		return 0;
	if (OpenDevice((CONST_STRPTR) "clipboard.device", CLIP_UNIT, (struct IORequest *)clip_io, 0))
	{
		DeleteIORequest((struct IORequest *)clip_io);
		clip_io = NULL;
		return 0;
	}
	return 1;
}

static void clip_close(void)
{
	if (clip_io)
	{
		CloseDevice((struct IORequest *)clip_io);
		DeleteIORequest((struct IORequest *)clip_io);
	}
	if (clip_port)
		DeleteMsgPort(clip_port);
}

static void put32(unsigned char *p, ULONG v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

static ULONG get32(const unsigned char *p)
{
	return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}

/* Writes text as an FTXT clip */
static int clip_write(const char *text)
{
	static unsigned char buf[CLIP_MAX + 32];
	ULONG len = strlen(text), size = 12 + len + (len & 1);

	if (len > CLIP_MAX)
		return 0;
	memcpy(buf, "FORM", 4);
	put32(buf + 4, size);
	memcpy(buf + 8, "FTXTCHRS", 8);
	put32(buf + 16, len);
	memcpy(buf + 20, text, len);
	if (len & 1)
		buf[20 + len] = 0;

	clip_io->io_Command = CMD_WRITE;
	clip_io->io_Data = (STRPTR)buf;
	clip_io->io_Length = 8 + size;
	clip_io->io_Offset = 0;
	clip_io->io_ClipID = 0;
	DoIO((struct IORequest *)clip_io);
	if (clip_io->io_Error || clip_io->io_Actual != 8 + size)
		return 0;
	clip_io->io_Command = CMD_UPDATE;
	DoIO((struct IORequest *)clip_io);
	return clip_io->io_Error == 0;
}

/* Reads the clip of the unit into text: 1 a whole FTXT clip, 0 no clip,
   -1 a clip that is not whole (detail says why) */
static int clip_read(char *text, int textlen, char *detail, int detlen)
{
	static unsigned char buf[CLIP_MAX + 64];
	ULONG total = 0, size, len;

	clip_io->io_Command = CMD_READ;
	clip_io->io_Offset = 0;
	clip_io->io_ClipID = 0;
	/* Read to the end: the last read releases the unit */
	for (;;)
	{
		clip_io->io_Data = (STRPTR)buf + total;
		clip_io->io_Length = total < sizeof(buf) ? sizeof(buf) - total : 0;
		if (!clip_io->io_Length)
		{
			static unsigned char rest[256];

			clip_io->io_Data = (STRPTR)rest;
			clip_io->io_Length = sizeof(rest);
		}
		DoIO((struct IORequest *)clip_io);
		if (clip_io->io_Error || clip_io->io_Actual == 0)
			break;
		if (clip_io->io_Data == (STRPTR)buf + total)
			total += clip_io->io_Actual;
		else
			total = sizeof(buf) + 1;
	}

	text[0] = 0;
	detail[0] = 0;
	if (total == 0)
		return 0;
	if (total > sizeof(buf))
	{
		snprintf(detail, detlen, "(clip too long)");
		return -1;
	}
	if (total < 20 || memcmp(buf, "FORM", 4) || memcmp(buf + 8, "FTXTCHRS", 8))
	{
		snprintf(detail, detlen, "(%lu bytes, no FTXT header)", (unsigned long)total);
		return -1;
	}
	size = get32(buf + 4);
	len = get32(buf + 16);
	if (size + 8 != total || 12 + len + (len & 1) != size || len >= (ULONG)textlen)
	{
		snprintf(detail,
				 detlen,
				 "(%lu bytes, FORM %lu, CHRS %lu)",
				 (unsigned long)total,
				 (unsigned long)size,
				 (unsigned long)len);
		return -1;
	}
	memcpy(text, buf + 20, len);
	text[len] = 0;
	return 1;
}

/* Waits until the unit holds want; fails on a clip that is not whole */
static int clip_wait(const char *want, char *detail, int detlen)
{
	static char text[CLIP_MAX + 1];
	int i, got;

	for (i = 0; i < 3000; i++)
	{
		got = clip_read(text, sizeof(text), detail, detlen);
		if (got < 0)
			return 0;
		if (got > 0 && !strcmp(text, want))
			return 1;
		Delay(1);
	}
	snprintf(detail, detlen, "(waited for \"%s\", last \"%.40s\")", want, text);
	return 0;
}

/* --- roles --------------------------------------------------------------- */

static int rounds(void)
{
	const char *r = getenv("RAM_ROUNDS");

	return (r && atoi(r) > 0) ? atoi(r) : 30;
}

static void role_clip_turns(int first)
{
	char clip[64], detail[160];
	int i, n = rounds(), ok = 1;

	if (!clip_open())
	{
		result("clipboard.device opens", 0, 0);
		return;
	}
	for (i = 1; ok && i <= n; i++)
	{
		if (first)
		{
			snprintf(clip, sizeof(clip), "A%d", i);
			ok = clip_write(clip);
			snprintf(clip, sizeof(clip), "B%d", i);
			ok = ok && clip_wait(clip, detail, sizeof(detail));
		}
		else
		{
			snprintf(clip, sizeof(clip), "A%d", i);
			ok = clip_wait(clip, detail, sizeof(detail));
			snprintf(clip, sizeof(clip), "B%d", i);
			ok = ok && clip_write(clip);
		}
		if (!ok)
		{
			char name[64];

			snprintf(name, sizeof(name), "round %d", i);
			result(name, 0, detail);
		}
	}
	if (ok)
	{
		snprintf(detail, sizeof(detail), "(%d rounds)", n);
		result(first ? "turns on the clipboard, first" : "turns on the clipboard, second", 1, detail);
	}
	clip_close();
}

/* Both stress programs start writing together: each leaves a file in the
   RAM: directory and waits for the other's */
static int stress_barrier(void)
{
	const char *dir = getenv("AXRT_RAM_MOUNT");
	char path[600];
	int i, count = 0;

	if (!dir)
		return 0;
	snprintf(path, sizeof(path), "%s/stress-%d", dir, (int)getpid());
	fclose(fopen(path, "w"));
	for (i = 0; i < 3000 && count < 2; i++)
	{
		DIR *d = opendir(dir);
		struct dirent *de;

		count = 0;
		while (d && (de = readdir(d)))
			if (!strncmp(de->d_name, "stress-", 7))
				count++;
		if (d)
			closedir(d);
		if (count < 2)
			Delay(1);
	}
	return count >= 2;
}

static void role_clip_stress(void)
{
	static char clip[CLIP_MAX + 1], text[CLIP_MAX + 1];
	char detail[200];
	int i, n = rounds(), reads = 0, empty = 0, bad = 0, others = 0, pid = getpid();

	if (!clip_open())
	{
		result("clipboard.device opens", 0, 0);
		return;
	}
	result("both programs start together", stress_barrier(), 0);
	for (i = 0; i < n; i++)
	{
		int len = (i * 997 + pid) % (CLIP_MAX - 64) + 1, got, other, num, size, at;

		/* "S<pid>-<round>:<size>:" and size times the same letter */
		at = snprintf(clip, sizeof(clip), "S%d-%d:%d:", pid, i, len);
		memset(clip + at, 'a' + (pid + i) % 26, len);
		clip[at + len] = 0;
		if (!clip_write(clip))
		{
			result("a clip is written", 0, 0);
			break;
		}
		/* Read at once, a clip is hardly ever one of the other program (6 of
		   300, and sometimes none): every tenth round leaves it the time */
		if (i % 10 == 9)
			Delay(1);
		got = clip_read(text, sizeof(text), detail, sizeof(detail));
		if (got == 0)
		{
			empty++;
			continue;
		}
		reads++;
		if (got < 0 || sscanf(text, "S%d-%d:%d:%n", &other, &num, &size, &at) < 3 || (int)strlen(text) != at + size ||
			(size && strspn(text + at, (char[]){text[at], 0}) != (size_t)size) ||
			(size && text[at] != 'a' + (other + num) % 26))
		{
			if (!bad++)
				printf("not whole: %s \"%.60s\"\n", detail, text);
		}
		else if (other != pid)
			others++;
	}
	snprintf(detail,
			 sizeof(detail),
			 "(%d rounds, %d clips read, %d of the other program, %d none, %d not whole)",
			 n,
			 reads,
			 others,
			 empty,
			 bad);
	result("every clip read is whole", !bad && reads > 0, detail);
	result("clips of the other program were read", others > 0, 0);
	clip_close();
}

int main(int argc, char **argv)
{
	const char *role = getenv("RAM_ROLE"), *dir = getenv("AXRT_RAM_MOUNT"), *want = getenv("AXRT_RAM_DIR");
	char buf[512], path[600], detail[700], def[64];
	BPTR lock;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!role)
		role = "";

	if (!strcmp(role, "write"))
	{
		result("RAM:shared.txt written", getenv("RAM_TOKEN") && write_file("RAM:shared.txt", getenv("RAM_TOKEN")), 0);
		return finish();
	}
	if (!strcmp(role, "read"))
	{
		read_file("RAM:shared.txt", buf, sizeof(buf));
		result("another program's RAM:shared.txt read", getenv("RAM_TOKEN") && !strcmp(buf, getenv("RAM_TOKEN")), buf);
		return finish();
	}
	if (!strcmp(role, "clip-a") || !strcmp(role, "clip-b"))
	{
		role_clip_turns(!strcmp(role, "clip-a"));
		return finish();
	}
	if (!strcmp(role, "clip-stress"))
	{
		role_clip_stress();
		return finish();
	}

	/* RAM: is the volume RAM Disk */
	buf[0] = 0;
	if ((lock = Lock((CONST_STRPTR) "RAM:", SHARED_LOCK)))
	{
		NameFromLock(lock, (STRPTR)buf, sizeof(buf));
		UnLock(lock);
	}
	result("RAM: is the volume RAM Disk", !strcmp(buf, "RAM Disk:"), buf);

	if (!strcmp(role, "private"))
	{
		/* The refused directory: RAM: is memory of this program */
		char name[64];

		result("the runtime names no RAM: directory", !dir, dir);
		snprintf(name, sizeof(name), "axrt-ram-private-%d.txt", (int)getpid());
		snprintf(path, sizeof(path), "RAM:%s", name);
		write_file(path, "private");
		read_file(path, buf, sizeof(buf));
		result("RAM: keeps files", !strcmp(buf, "private"), buf);
		snprintf(path, sizeof(path), "%s/%s", want ? want : "", name);
		result("nothing reaches the refused directory", !want || access(path, F_OK) != 0, path);
		return finish();
	}

	/* The host directory and its mode */
	snprintf(def, sizeof(def), "/dev/shm/axrt-ram-%u", (unsigned)getuid());
	snprintf(detail, sizeof(detail), "(%s)", dir ? dir : "none");
	result("RAM: is on the expected host directory", dir && !strcmp(dir, want && *want ? want : def), detail);
	if (!dir)
		return finish();
	{
		struct stat st;
		int ok = !lstat(dir, &st) && S_ISDIR(st.st_mode) && st.st_uid == getuid() && (st.st_mode & 07777) == 0700;

		snprintf(detail, sizeof(detail), "(mode %o)", ok ? 0700 : (unsigned)(st.st_mode & 07777));
		result("the directory belongs to the user, mode 0700", ok, detail);
	}

	/* Files go both ways */
	write_file("RAM:single.txt", "from AmigaDOS");
	snprintf(path, sizeof(path), "%s/single.txt", dir);
	host_read(path, buf, sizeof(buf));
	result("a file written to RAM: is on the host", !strcmp(buf, "from AmigaDOS"), buf);
	snprintf(path, sizeof(path), "%s/host.txt", dir);
	{
		FILE *f = fopen(path, "w");

		if (f)
		{
			fputs("from Linux", f);
			fclose(f);
		}
	}
	read_file("RAM:host.txt", buf, sizeof(buf));
	result("a file written on the host is in RAM:", !strcmp(buf, "from Linux"), buf);
	DeleteFile((CONST_STRPTR) "RAM:single.txt");
	DeleteFile((CONST_STRPTR) "RAM:host.txt");
	{
		/* A link to RAM Disk:... is a link to the host path, and reads back */
		char target[600], back[600];
		ssize_t n;

		write_file("RAM:linked.txt", "linked");
		DeleteFile((CONST_STRPTR) "RAM:link");
		MakeLink((CONST_STRPTR) "RAM:link", (SIPTR) "RAM Disk:linked.txt", TRUE);
		snprintf(path, sizeof(path), "%s/link", dir);
		n = readlink(path, target, sizeof(target) - 1);
		target[n > 0 ? n : 0] = 0;
		snprintf(back, sizeof(back), "%s/linked.txt", dir);
		result("a link to RAM Disk:... has the host path", !strcmp(target, back), target);
		read_file("RAM:link", buf, sizeof(buf));
		result("the link opens", !strcmp(buf, "linked"), buf);
		back[0] = 0;
		if ((lock = Lock((CONST_STRPTR) "RAM:", SHARED_LOCK)))
		{
			struct DevProc *dvp = GetDeviceProc((CONST_STRPTR) "RAM:", NULL);

			if (dvp)
			{
				ReadLink(dvp->dvp_Port, lock, (CONST_STRPTR) "link", (STRPTR)back, sizeof(back));
				FreeDeviceProc(dvp);
			}
			UnLock(lock);
		}
		result("ReadLink() gives RAM Disk:... back", !strcmp(back, "RAM Disk:linked.txt"), back);
		DeleteFile((CONST_STRPTR) "RAM:link");
		DeleteFile((CONST_STRPTR) "RAM:linked.txt");

		/* Links between RAM Disk: and ROOT: (META_DIR is a drawer on ROOT:) */
		if (getenv("META_DIR") && !strncmp(getenv("META_DIR"), "ROOT:", 5))
		{
			char hostfile[600], amigafile[600];

			snprintf(amigafile, sizeof(amigafile), "%s/ramdisk-target.txt", getenv("META_DIR"));
			snprintf(hostfile, sizeof(hostfile), "/%s", amigafile + 5);
			write_file(amigafile, "on ROOT:");
			snprintf(path, sizeof(path), "%s/abs", dir);
			unlink(path);
			n = symlink(hostfile, path);
			read_file("RAM:abs", buf, sizeof(buf));
			result("a Linux link in RAM Disk: to a file outside opens", n == 0 && !strcmp(buf, "on ROOT:"), buf);
			unlink(path);
			DeleteFile((CONST_STRPTR) "RAM:rootlink");
			MakeLink((CONST_STRPTR) "RAM:rootlink", (SIPTR)amigafile, TRUE);
			snprintf(path, sizeof(path), "%s/rootlink", dir);
			n = readlink(path, target, sizeof(target) - 1);
			target[n > 0 ? n : 0] = 0;
			result("a link in RAM Disk: to ROOT:... has the host path", !strcmp(target, hostfile), target);
			back[0] = 0;
			if ((lock = Lock((CONST_STRPTR) "RAM:", SHARED_LOCK)))
			{
				struct DevProc *dvp = GetDeviceProc((CONST_STRPTR) "RAM:", NULL);

				if (dvp)
				{
					ReadLink(dvp->dvp_Port, lock, (CONST_STRPTR) "rootlink", (STRPTR)back, sizeof(back));
					FreeDeviceProc(dvp);
				}
				UnLock(lock);
			}
			result("ReadLink() gives ROOT:... back", !strcmp(back, amigafile), back);
			DeleteFile((CONST_STRPTR) "RAM:rootlink");
			DeleteFile((CONST_STRPTR)amigafile);
		}
		else
			result("META_DIR names a drawer on ROOT:", 0, 0);
	}
	{
		/* C stdio of the program goes through the runtime's path translation */
		FILE *f = fopen("RAM:shim.txt", "w");

		if (f)
		{
			fputs("through stdio", f);
			fclose(f);
		}
		snprintf(path, sizeof(path), "%s/shim.txt", dir);
		host_read(path, buf, sizeof(buf));
		result("fopen() of a RAM: path writes to the directory", !strcmp(buf, "through stdio"), buf);
		unlink(path);
	}

	/* The clipboard in the directory, without files of writes left */
	if (clip_open())
	{
		static char text[CLIP_MAX + 1];
		int got, left = 0;
		DIR *d;
		struct dirent *de;

		got = clip_write("one clip") && clip_read(text, sizeof(text), detail, sizeof(detail)) == 1 &&
			  !strcmp(text, "one clip");
		result("a clip is written and read", got, text);
		clip_close();
		/* CLIPS: is RAM:Clipboards (the runtime's Startup-Sequence) */
		snprintf(path, sizeof(path), "%s/Clipboards", dir);
		if ((d = opendir(dir)))
		{
			while ((de = readdir(d)))
				if (!strcasecmp(de->d_name, "clipboards"))
					snprintf(path, sizeof(path), "%s/%s", dir, de->d_name);
			closedir(d);
		}
		snprintf(detail, sizeof(detail), "%s/%d", path, CLIP_UNIT);
		result("the clip is in the directory", access(detail, F_OK) == 0, detail);
		if ((d = opendir(path)))
		{
			/* Write directories of this unit (ClipSync writes unit 0) */
			while ((de = readdir(d)))
				if (!strncmp(de->d_name, ".1-", 3))
					left++;
			closedir(d);
		}
		snprintf(detail, sizeof(detail), "(%d)", left);
		result("no files of writes are left", left == 0, detail);
	}
	else
		result("clipboard.device opens", 0, 0);

	return finish();
}
