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
#include "linux_places_host.h"
#include "linux_thumbnail_host.h"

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

		// Icons the theme has only as SVG: the dialog helper of the library
		// draws them (dopus-dialog --icon)
		if (linux_host_path("DOpus5:dopus-dialog", renderer, sizeof(renderer)))
			mimehost_set_renderer(renderer);
		if (linux_host_path("DOpus5:dopus-thumbnail", renderer, sizeof(renderer)))
		{
			mimehost_set_thumbnail_helper(renderer);
			thumbhost_init(renderer);
		}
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
	mimehost_render_cleanup();
}

static MimeIcon *load_image(const char *hostpath)
{
	MimeIcon *mi;
	char *name, *ext;
	ULONG *argb = 0, *argb2 = 0, width = 0, height = 0;
	struct DiskObject *source;

	// icon.library wants the AmigaDOS name without .info; the host root is ROOT:
	if (hostpath[0] != '/' || !(name = AllocVec(strlen(hostpath) + 5, MEMF_ANY)))
		return NULL;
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

	FreeVec(name);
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
	return mi;
}

static struct DiskObject *theme_image_apply(struct DiskObject *icon, const char *hostpath);

struct DiskObject *directory_icon_apply(const char *name, struct DiskObject *icon)
{
	const char *names[2];
	int count = 0;
	char *path;

	if (!icon || !mime_ready)
		return icon;
	if (name && !stricmp(name, "HOME:"))
		names[count++] = "user-home";
	else if (name && (path = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)))
	{
		if (linux_host_path(name, path, DOPUS_PATH_SIZE) && (names[count] = placeshost_directory_icon(path)))
			count++;
		FreeVec(path);
	}
	names[count++] = "folder";
	return named_icon_apply(icon, names, count);
}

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
	if (is_dir)
		return directory_icon_apply(name, icon);
	is_exec = !(fib->fib_Protection & FIBF_EXECUTE);
	if (fib->fib_Size != 0 && (file = Open(name, MODE_OLDFILE)))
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
static struct DiskObject *apply_image(struct DiskObject *icon, const MimeIcon *mi)
{
	struct DiskObject *themed;
	if (!mi || !mi->argb)
		return icon;

	// The icon is already laid out for the screen; a duplicate is not, so it
	// takes the new image and gets one layout (re-laying out a laid-out icon
	// trips over icon.library's stale ARGB map, AxRT 021). The selected
	// state needs an image of the theme too: without one, icon.library draws
	// the selected bitmap of the replaced icon (the Amiga default icon)
	if (!(themed = DupDiskObject(icon, TAG_END)))
		return icon;
	// Any palettized fallback belongs to the old dimensions. icon.library
	// can derive one from the new ARGB data if a caller requests it.
	IconControl(themed,
				ICONCTRLA_SetImageData1,
				(IPTR)NULL,
				ICONCTRLA_SetImageData2,
				(IPTR)NULL,
				ICONCTRLA_SetWidth,
				mi->width,
				ICONCTRLA_SetHeight,
				mi->height,
				ICONCTRLA_SetARGBImageData1,
				(IPTR)mi->argb,
				ICONCTRLA_SetARGBImageData2,
				(IPTR)(mi->argb2 ? mi->argb2 : mi->argb),
				TAG_END);
	themed->do_Gadget.Width = mi->width;
	themed->do_Gadget.Height = mi->height;
	if (GUI->screen_pointer)
		LayoutIconA(themed, GUI->screen_pointer, 0);
	FreeCachedDiskObject(icon);
	return themed;
}

static struct DiskObject *theme_image_apply(struct DiskObject *icon, const char *hostpath)
{
	MimeIcon *mi;
	ObtainSemaphore(&mime_lock);
	for (mi = (MimeIcon *)mime_icons.mlh_Head; mi->node.mln_Succ; mi = (MimeIcon *)mi->node.mln_Succ)
		if (!strcmp(mi->path, hostpath))
			break;
	if (!mi->node.mln_Succ && (mi = load_image(hostpath)))
	{
		AddTail((struct List *)&mime_icons, (struct Node *)mi);
		mimehost_render_loaded(hostpath);
	}
	ReleaseSemaphore(&mime_lock);
	return apply_image(icon, mi);
}

/* The current directory is the object's parent. Resolve the sidecar itself
   so AmigaDOS also finds differently cased names and siblings of links. */
BOOL desktop_sidecar_changed(BackdropObject *object)
{
	char *name, *host;
	BOOL changed = FALSE;

	if ((name = AllocVec(strlen(object->name) + sizeof(".info") + DOPUS_PATH_SIZE, MEMF_ANY)))
	{
		lsprintf(name, "%s.info", (IPTR)object->name);
		host = name + strlen(name) + 1;
		changed = mimehost_update_sidecar(&object->sidecar, linux_host_path(name, host, DOPUS_PATH_SIZE) ? host : NULL);
		FreeVec(name);
	}
	return changed;
}

/* The caller holds the desktop object list and is in the desktop directory.
   The helper runs independently; this only applies an available result. */
void desktop_thumbnail_update(BackdropInfo *info, BackdropObject *object, BOOL show)
{
	char *path;
	int changed;

	if (!object->icon || !(path = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)))
		return;
	if (desktop_sidecar_changed(object))
	{
		if (show && info->window)
			backdrop_erase_icon(info, object, 0);
		backdrop_get_icon(info, object, GETICON_SAVE_POS);
		if (show && info->window && object->icon)
			backdrop_render_object(info, object, BRENDERF_CLIP);
	}
	if (!(object->flags & BDOF_FAKE_ICON) || !object->icon || object->icon->do_Type == WBDRAWER)
	{
		thumbhost_release(object->thumbnail);
		object->thumbnail = NULL;
		FreeVec(path);
		return;
	}
	changed = linux_host_path(object->name, path, DOPUS_PATH_SIZE)
				  ? thumbhost_request(&object->thumbnail, path, path, DOPUS_PATH_SIZE)
				  : 0;
	if (changed)
	{
		MimeIcon *image = changed > 0 ? load_image(path) : NULL;
		if (show && info->window)
			backdrop_erase_icon(info, object, 0);
		if (image && image->source)
		{
			struct DiskObject *old = object->icon;
			object->icon = apply_image(old, image);
			if (old != object->icon)
			{
				if (object->thumbnail_source)
					FreeDiskObject(object->thumbnail_source);
				object->thumbnail_source = image->source;
				image->source = NULL;
				backdrop_get_icon(info, object, GETICON_KEEP | GETICON_POS_ONLY | GETICON_SAVE_POS);
				backdrop_get_masks(object);
			}
		}
		else
			backdrop_get_icon(info, object, GETICON_SAVE_POS);
		if (image)
		{
			if (image->source)
				FreeDiskObject(image->source);
			FreeVec(image);
		}
		if (show && info->window && object->icon)
			backdrop_render_object(info, object, BRENDERF_CLIP);
	}
	FreeVec(path);
}
