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
#include "linux_launch.h"

#define MIME_HEAD 4096

typedef struct
{
	struct MinNode node;
	struct DiskObject *source; // the theme PNG loaded as an icon
	ULONG *argb;			   // its image, owned by source
	ULONG *argb2;			   // its selected image (icon.library lightens a
							   // PNG without one), owned by source; 0: none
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
		char renderer[600];

		NewList((struct List *)&mime_icons);
		InitSemaphore(&mime_lock);
		mime_ready = TRUE;

		// Icons the theme has only as SVG: the dialog helper of the library
		// draws them (dopus-dialog --icon)
		if (linux_host_path("DOpus5:dopus-dialog", renderer, sizeof(renderer)))
			mimehost_set_renderer(renderer);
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
	ULONG *argb = 0, *argb2 = 0, width = 0, height = 0;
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
					ICONCTRLA_GetARGBImageData2,
					(IPTR)&argb2,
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
		mi->argb2 = argb2;
		mi->width = width;
		mi->height = height;
	}
	else if (source)
		FreeDiskObject(source);
	AddTail((struct List *)&mime_icons, (struct Node *)mi);
	return mi->argb ? mi : 0;
}

static struct DiskObject *theme_image_apply(struct DiskObject *icon, const char *hostpath);

struct DiskObject *mime_icon_apply(char *name, struct DiskObject *icon)
{
	D_S(struct FileInfoBlock, fib)
	unsigned char head[MIME_HEAD];
	char hostpath[600];
	const char *mime;
	BPTR lock, file;
	LONG len = -1;
	BOOL is_dir, is_exec;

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

	// A desktop file (a launcher) shows the icon of its program (Icon=), as
	// on the desktop; else the icon of its type
	if (!strcmp(mime, "application/x-desktop"))
	{
		char file[600];

		if (linux_host_path(name, file, sizeof(file)) && mimehost_desktop_icon(file, hostpath, sizeof(hostpath)))
			return theme_image_apply(icon, hostpath);
	}
	if (!mimehost_icon_file(mime, hostpath, sizeof(hostpath)))
		return icon;
	return theme_image_apply(icon, hostpath);
}

struct DiskObject *named_icon_apply(struct DiskObject *icon, const char *const names[], int count)
{
	char hostpath[600];

	if (!icon || !mime_ready || !mimehost_named_icon_file(names, count, hostpath, sizeof(hostpath)))
		return icon;
	return theme_image_apply(icon, hostpath);
}

// The icon with the image of a cached theme PNG (hostpath): a duplicate that
// replaces it, or the icon itself when the image does not load
static struct DiskObject *theme_image_apply(struct DiskObject *icon, const char *hostpath)
{
	MimeIcon *mi;
	struct DiskObject *themed;
	ULONG width = 0, height = 0;
	ULONG *argb = 0, *argb2 = 0;

	ObtainSemaphore(&mime_lock);
	if ((mi = mime_source(hostpath)))
	{
		argb = mi->argb;
		argb2 = mi->argb2;
		width = mi->width;
		height = mi->height;
	}
	ReleaseSemaphore(&mime_lock);
	if (!mi)
		return icon;

	// The icon is already laid out for the screen; a duplicate is not, so it
	// takes the new image and gets one layout (re-laying out a laid-out icon
	// trips over icon.library's stale ARGB map, AxRT 021). The selected
	// state needs an image of the theme too: without one, icon.library draws
	// the selected bitmap of the replaced icon (the Amiga default icon)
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
				(IPTR)(argb2 ? argb2 : argb),
				TAG_END);
	themed->do_Gadget.Width = width;
	themed->do_Gadget.Height = height;
	if (GUI->screen_pointer)
		LayoutIconA(themed, GUI->screen_pointer, 0);
	FreeCachedDiskObject(icon);
	return themed;
}
