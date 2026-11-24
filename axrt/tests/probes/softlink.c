/* Soft link probe for the AxRT emul-handler: a link an AxRT program makes
   to ROOT:... is a link to the host path, which Linux programs follow too
   (a DOpus desktop shortcut in the XDG desktop directory), and links Linux
   programs make, with an absolute or a relative target, open through
   AmigaDOS.
   Usage: META_DIR=<directory as an AmigaDOS path on ROOT:> softlink */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

static int fails;

static void result(const char *name, int ok, const char *detail)
{
	printf("%-44s %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
	if (!ok)
		fails++;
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

int main(int argc, char **argv)
{
	char dir[256], file[300], volfile[300], link[300], host[300], hostlink[300], target[300], buf[300], detail[400];
	BPTR fh, lock;
	ssize_t n;

	setvbuf(stdout, NULL, _IOLBF, 0);
	(void)argc;
	(void)argv;
	if (!getenv("META_DIR") || strncmp(getenv("META_DIR"), "ROOT:", 5))
	{
		printf("set META_DIR to an AmigaDOS directory on ROOT:\n");
		return 20;
	}
	snprintf(dir, sizeof(dir), "%s/softlink", getenv("META_DIR"));
	snprintf(file, sizeof(file), "%s/data.txt", dir);
	if ((lock = CreateDir((CONST_STRPTR)dir)))
		UnLock(lock);
	if ((fh = Open((CONST_STRPTR)file, MODE_NEWFILE)))
	{
		Write(fh, "linked", 6);
		Close(fh);
	}

	/* the volume form of the file (ROOT:...) and its host path */
	volfile[0] = 0;
	if ((lock = Lock((CONST_STRPTR)file, SHARED_LOCK)))
	{
		NameFromLock(lock, (STRPTR)volfile, sizeof(volfile));
		UnLock(lock);
	}
	snprintf(host, sizeof(host), "/%s", strchr(volfile, ':') ? strchr(volfile, ':') + 1 : "");

	/* a link made through AmigaDOS */
	snprintf(link, sizeof(link), "%s/amiga-link", dir);
	snprintf(hostlink, sizeof(hostlink), "/%s/softlink/amiga-link", getenv("META_DIR") + 5);
	DeleteFile((CONST_STRPTR)link);
	MakeLink((CONST_STRPTR)link, (SIPTR)volfile, TRUE);
	n = readlink(hostlink, target, sizeof(target) - 1);
	target[n > 0 ? n : 0] = 0;
	snprintf(detail, sizeof(detail), "(%s -> \"%s\")", volfile, target);
	result("link to ROOT:... is a link to the host path", !strcmp(target, host), detail);
	read_file(link, buf, sizeof(buf));
	result("AmigaDOS opens it", !strcmp(buf, "linked"), buf);
	buf[0] = 0;
	if ((lock = Lock((CONST_STRPTR)dir, SHARED_LOCK)))
	{
		struct DevProc *dvp = GetDeviceProc((CONST_STRPTR)link, NULL);

		if (dvp)
		{
			ReadLink(dvp->dvp_Port, lock, (CONST_STRPTR) "amiga-link", (STRPTR)buf, sizeof(buf));
			FreeDeviceProc(dvp);
		}
		UnLock(lock);
	}
	result("ReadLink() gives the volume form back", !strcmp(buf, volfile), buf);

	/* links made by Linux programs */
	snprintf(hostlink, sizeof(hostlink), "/%s/softlink/linux-absolute", getenv("META_DIR") + 5);
	unlink(hostlink);
	n = symlink(host, hostlink);
	snprintf(link, sizeof(link), "%s/linux-absolute", dir);
	read_file(link, buf, sizeof(buf));
	result("a Linux link with an absolute target opens", n == 0 && !strcmp(buf, "linked"), buf);
	snprintf(hostlink, sizeof(hostlink), "/%s/softlink/linux-relative", getenv("META_DIR") + 5);
	unlink(hostlink);
	n = symlink("data.txt", hostlink);
	snprintf(link, sizeof(link), "%s/linux-relative", dir);
	read_file(link, buf, sizeof(buf));
	result("a Linux link with a relative target opens", n == 0 && !strcmp(buf, "linked"), buf);

	snprintf(link, sizeof(link), "%s/amiga-link", dir);
	DeleteFile((CONST_STRPTR)link);
	snprintf(link, sizeof(link), "%s/linux-absolute", dir);
	DeleteFile((CONST_STRPTR)link);
	snprintf(link, sizeof(link), "%s/linux-relative", dir);
	DeleteFile((CONST_STRPTR)link);
	DeleteFile((CONST_STRPTR)file);
	DeleteFile((CONST_STRPTR)dir);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 5 : 0;
}
