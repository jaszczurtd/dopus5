/*

Directory Opus 5
AxRT (Linux) port: icons of the Linux desktop for files without an icon

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * A file or drawer without its own .info shows the image that the Linux icon
 * theme has for its MIME type (linux_mime_host.c finds it). The icon keeps
 * everything else it had (type, default tool, drawer data); only its image
 * becomes the theme's ARGB image. The theme PNGs are loaded once, as
 * icon.library PNG icons, and their ARGB data is shared by all icons that
 * show them, so they stay loaded until DOpus quits.
 */

#include "dopus.h"
#include <workbench/icon.h>
#include "linux_mime.h"
#include "linux_mime_host.h"

#define MIME_HEAD 4096

typedef struct
{
	struct MinNode node;
	struct DiskObject *source; // the theme PNG loaded as an icon
	ULONG *argb;			   // its image, owned by source
	ULONG width, height;
	char path[1]; // host path of the PNG copy (*.info)
} MimeIcon;

static struct MinList mime_icons;
static struct SignalSemaphore mime_lock;
static BOOL mime_ready;

void mime_icons_init(void)
{
	if (!mime_ready)
	{
		NewList((struct List *)&mime_icons);
		InitSemaphore(&mime_lock);
		mime_ready = TRUE;
	}
}

// Only once no icon shows these images any more (at the end of cleanup)
void mime_icons_cleanup(void)
{
	MimeIcon *mi;

	if (!mime_ready)
		return;
	while ((mi = (MimeIcon *)RemHead((struct List *)&mime_icons)))
	{
		FreeDiskObject(mi->source);
		FreeVec(mi);
	}
}

// The loaded theme image for a PNG copy; call with mime_lock held
static MimeIcon *mime_source(const char *hostpath)
{
	MimeIcon *mi;
	char name[600], *ext;
	ULONG *argb = 0, width = 0, height = 0;
	struct DiskObject *source;

	for (mi = (MimeIcon *)mime_icons.mlh_Head; mi->node.mln_Succ; mi = (MimeIcon *)mi->node.mln_Succ)
		if (!strcmp(mi->path, hostpath))
			return mi->argb ? mi : 0;

	// icon.library wants the AmigaDOS name without .info; the host root is ROOT:
	lsprintf(name, "ROOT:%s", hostpath + 1);
	if ((ext = isicon(name)))
		*ext = 0;
	if ((source = GetDiskObject((STRPTR)name)))
	{
		IconControl(source,
					ICONCTRLA_GetARGBImageData1,
					(IPTR)&argb,
					ICONCTRLA_GetWidth,
					(IPTR)&width,
					ICONCTRLA_GetHeight,
					(IPTR)&height,
					TAG_END);
	}

	// Remember failures too, so the file is not read again
	if (!(mi = AllocVec(sizeof(MimeIcon) + strlen(hostpath), MEMF_CLEAR)))
	{
		if (source)
			FreeDiskObject(source);
		return 0;
	}
	strcpy(mi->path, hostpath);
	if (source && argb && width && height)
	{
		mi->source = source;
		mi->argb = argb;
		mi->width = width;
		mi->height = height;
	}
	else if (source)
		FreeDiskObject(source);
	AddTail((struct List *)&mime_icons, (struct Node *)mi);
	return mi->argb ? mi : 0;
}

struct DiskObject *mime_icon_apply(char *name, struct DiskObject *icon)
{
	D_S(struct FileInfoBlock, fib)
	unsigned char head[MIME_HEAD];
	char hostpath[600];
	const char *mime;
	MimeIcon *mi;
	struct DiskObject *themed;
	BPTR lock, file;
	LONG len = -1;
	BOOL is_dir, is_exec;
	ULONG width, height;
	ULONG *argb;

	if (!icon || !mime_ready || !(lock = Lock(name, ACCESS_READ)))
		return icon;
	if (!Examine(lock, fib))
	{
		UnLock(lock);
		return icon;
	}
	UnLock(lock);

	// Protection bits are inverted: a clear E bit means executable
	is_dir = fib->fib_DirEntryType > 0;
	is_exec = !is_dir && !(fib->fib_Protection & FIBF_EXECUTE);
	if (!is_dir && fib->fib_Size != 0 && (file = Open(name, MODE_OLDFILE)))
	{
		len = Read(file, head, sizeof(head));
		Close(file);
	}

	mime = mimehost_type((const char *)fib->fib_FileName, is_dir, is_exec, (long)fib->fib_Size, head, (int)len);
	if (!mimehost_icon_file(mime, hostpath, sizeof(hostpath)))
		return icon;

	ObtainSemaphore(&mime_lock);
	if ((mi = mime_source(hostpath)))
	{
		argb = mi->argb;
		width = mi->width;
		height = mi->height;
	}
	ReleaseSemaphore(&mime_lock);
	if (!mi)
		return icon;

	// The icon is already laid out for the screen; a duplicate is not, so it
	// takes the new image and gets one layout (re-laying out a laid-out icon
	// trips over icon.library's stale ARGB map, AxRT 021)
	if (!(themed = DupDiskObject(icon, TAG_END)))
		return icon;
	IconControl(themed,
				ICONCTRLA_SetWidth,
				width,
				ICONCTRLA_SetHeight,
				height,
				ICONCTRLA_SetARGBImageData1,
				(IPTR)argb,
				ICONCTRLA_SetARGBImageData2,
				0,
				TAG_END);
	themed->do_Gadget.Width = width;
	themed->do_Gadget.Height = height;
	if (GUI->screen_pointer)
		LayoutIconA(themed, GUI->screen_pointer, 0);
	FreeCachedDiskObject(icon);
	return themed;
}
