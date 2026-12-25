/* A cancelled preview must not prevent Copy from reading a later entry. */
#include <stdio.h>
#include "module_deps.h"
#include "XADopus_linux.h"

struct xadMasterBase *xadMasterBase;

static BOOL interrupt_read(void *arg)
{
	int *reads = arg;
	return ++*reads >= 2;
}

static xadERROR extract(struct xadArchiveInfo *info, struct xadFileInfo *file, const char *path)
{
	return xadFileUnArc(
		info, XAD_ENTRYNUMBER, file->xfi_EntryNumber, XAD_OUTFILENAME, (IPTR)path, XAD_OVERWRITE, TRUE, TAG_DONE);
}

static int contents(const char *path)
{
	char buf[16];
	BPTR file = Open((STRPTR)path, MODE_OLDFILE);
	if (!file)
		return 0;
	LONG size = Read(file, buf, sizeof(buf));
	Close(file);
	return size == 9 && !memcmp(buf, "expected\n", 9);
}

static int interrupted_copy(struct xadArchiveInfo *info)
{
	struct xadFileInfo *first = info->xai_FileInfo;
	struct xadFileInfo *second = first ? first->xfi_Next : NULL;
	int reads = 0;
	xadERROR cancelled, result;

	if (!second || extract(info, second, "control.txt") || !contents("control.txt"))
		return 0;
	xad_linux_stop(info, interrupt_read, &reads);
	cancelled = extract(info, first, "partial.bin");
	xad_linux_stop(info, NULL, NULL);
	result = extract(info, second, "result.txt");
	printf("reads %d, interrupted %ld, next %ld\n", reads, (long)cancelled, (long)result);
	return reads >= 2 && cancelled && !result && contents("result.txt");
}

int main(void)
{
	struct xadArchiveInfo *info;
	int ok = 0;

	xadMasterBase = (struct xadMasterBase *)OpenLibrary(XADNAME, 7);
	if (!xadMasterBase)
		return 1;
	if ((info = xadAllocObject(XADOBJ_ARCHIVEINFO, (IPTR)NULL)))
	{
		if (!xad_linux_open(info, "sample.tar"))
		{
			ok = interrupted_copy(info);
			xadFreeInfo(info);
		}
		xadFreeObject(info, (IPTR)NULL);
	}
	CloseLibrary((struct Library *)xadMasterBase);
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
