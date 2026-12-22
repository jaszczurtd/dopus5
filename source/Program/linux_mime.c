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
#include "linux_preview_host.h"

#define MIME_HEAD 4096

typedef struct
{
	struct MinNode node;
	struct DiskObject *source; // the theme PNG loaded as an icon
	struct MimeIconPixels pixels;  // owned by source
	ULONG *argb2;			   // its selected image (icon.library lightens a
							   // PNG without one), owned by source; 0: none
	char path[1]; // host path of the PNG copy (*.info)
} MimeIcon;

static struct MinList mime_icons;
static struct SignalSemaphore mime_lock;
static BOOL mime_ready;

// The assign image of a lister row: a theme folder with the theme's link
// emblem in its corner, made once for each pair of theme images
typedef struct
{
	struct MinNode node;
	const struct MimeIconPixels *folder, *emblem;  // owned by mime_icons
	struct MimeIconPixels pixels;				   // follows this structure
} MimeAssignIcon;

static struct MinList assign_icons;

void mime_icons_preload(void)
{
	char renderer[600];

	// Query GTK for the theme while the startup progress window is up.
	if (linux_host_path("DOpus5:dopus-dialog", renderer, sizeof(renderer)))
		mimehost_set_renderer(renderer);
	mimehost_preload();
}

void mime_icons_init(void)
{
	if (!mime_ready)
	{
		char renderer[600];

		NewList((struct List *)&mime_icons);
		NewList((struct List *)&assign_icons);
		InitSemaphore(&mime_lock);

		mimehost_finish_preload();
		if (linux_host_path("DOpus5:dopus-preview", renderer, sizeof(renderer)))
			previewhost_init(renderer);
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
	struct Node *assign;

	mimehost_finish_preload();
	previewhost_cleanup();
	if (!mime_ready)
		return;
	while ((assign = RemHead((struct List *)&assign_icons)))
		FreeVec(assign);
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
	if (hostpath[0] != '/' || !(name = AllocVec(linux_root_length(hostpath) + 1, MEMF_ANY)))
		return NULL;
	linux_root_path(name, linux_root_length(hostpath) + 1, hostpath);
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
		mi->pixels.argb = argb;
		mi->argb2 = argb2;
		mi->pixels.width = width;
		mi->pixels.height = height;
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
	if (!mi || !mi->pixels.argb)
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
				mi->pixels.width,
				ICONCTRLA_SetHeight,
				mi->pixels.height,
				ICONCTRLA_SetARGBImageData1,
				(IPTR)mi->pixels.argb,
				ICONCTRLA_SetARGBImageData2,
				(IPTR)(mi->argb2 ? mi->argb2 : mi->pixels.argb),
				TAG_END);
	themed->do_Gadget.Width = mi->pixels.width;
	themed->do_Gadget.Height = mi->pixels.height;
	if (GUI->screen_pointer)
		LayoutIconA(themed, GUI->screen_pointer, 0);
	FreeCachedDiskObject(icon);
	return themed;
}

static const MimeIcon *cached_theme_image(const char *hostpath)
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
	return mi;
}

static struct DiskObject *theme_image_apply(struct DiskObject *icon, const char *hostpath)
{
	return apply_image(icon, cached_theme_image(hostpath));
}

// The cached image of a theme file for a row of size pixels, NULL when it
// does not load or does not fit
static const struct MimeIconPixels *list_image(const char *hostpath, short size)
{
	const MimeIcon *image = cached_theme_image(hostpath);

	if (!image || !image->pixels.argb || image->pixels.width > (ULONG)size || image->pixels.height > (ULONG)size)
		return NULL;
	return &image->pixels;
}

BOOL mime_list_icons_available(void)
{
	return CyberGfxBase && mime_ready;
}

const struct MimeIconPixels *mime_list_icon(short size, BOOL drive)
{
	const char *const names[] = {drive ? "drive-harddisk" : "folder"};
	char hostpath[600];

	if (!mime_list_icons_available() || !mimehost_named_icon_file_at_size(names, 1, size, hostpath, sizeof(hostpath)))
		return NULL;
	return list_image(hostpath, size);
}

// Draws emblem over the bottom right corner of image (ARGB in memory order
// A, R, G, B with straight alpha, as icon.library gives it)
static void blend_corner(struct MimeIconPixels *image, const struct MimeIconPixels *emblem)
{
	ULONG left = image->width - emblem->width, top = image->height - emblem->height, x, y;

	for (y = 0; y < emblem->height; y++)
	{
		for (x = 0; x < emblem->width; x++)
		{
			const UBYTE *src = (const UBYTE *)&emblem->argb[y * emblem->width + x];
			UBYTE *dst = (UBYTE *)&image->argb[(top + y) * image->width + left + x];
			ULONG back = dst[0] * (255 - src[0]), alpha = src[0] * 255 + back, c;

			if (!alpha)
				continue;
			for (c = 1; c < 4; c++)
				dst[c] = (src[c] * src[0] * 255 + dst[c] * back + alpha / 2) / alpha;
			dst[0] = (alpha + 127) / 255;
		}
	}
}

const struct MimeIconPixels *mime_list_assign_icon(short size)
{
	const char *const names[] = {"emblem-symbolic-link"};
	const struct MimeIconPixels *folder, *emblem = NULL;
	short emblem_size = (size * 5 + 4) / 8;
	MimeAssignIcon *icon;
	char hostpath[600];

	if (!(folder = mime_list_icon(size, FALSE)))
		return NULL;
	if (emblem_size < 8)
		emblem_size = 8;
	if (emblem_size < size && mimehost_named_icon_file_at_size(names, 1, emblem_size, hostpath, sizeof(hostpath)))
		emblem = list_image(hostpath, emblem_size);

	// Without the emblem the folder alone
	if (!emblem || emblem->width > folder->width || emblem->height > folder->height)
		return folder;

	ObtainSemaphore(&mime_lock);
	for (icon = (MimeAssignIcon *)assign_icons.mlh_Head; icon->node.mln_Succ;
		 icon = (MimeAssignIcon *)icon->node.mln_Succ)
		if (icon->folder == folder && icon->emblem == emblem)
			break;
	if (!icon->node.mln_Succ &&
		(icon = AllocVec(sizeof(MimeAssignIcon) + folder->width * folder->height * sizeof(ULONG), MEMF_ANY)))
	{
		icon->folder = folder;
		icon->emblem = emblem;
		icon->pixels.argb = (ULONG *)(icon + 1);
		icon->pixels.width = folder->width;
		icon->pixels.height = folder->height;
		CopyMem(folder->argb, icon->pixels.argb, folder->width * folder->height * sizeof(ULONG));
		blend_corner(&icon->pixels, emblem);
		AddTail((struct List *)&assign_icons, (struct Node *)icon);
	}
	ReleaseSemaphore(&mime_lock);
	return icon ? &icon->pixels : folder;
}

const char *mime_name_type(const char *name, BOOL exec)
{
	// A size above zero: the pattern of the name decides, not emptiness
	const char *mime = mimehost_type(name, 0, exec, 1, NULL, -1);

	return exec && !strcmp(mime, "application/octet-stream") ? "application/x-executable" : mime;
}

const struct MimeIconPixels *mime_list_type_icon(const char *mime, short size)
{
	char hostpath[600];

	if (!mime_list_icons_available() || !mimehost_icon_file_at_size(mime, size, hostpath, sizeof(hostpath)))
		return NULL;
	return list_image(hostpath, size);
}

// Keep the full AmigaDOS path: AxRT can truncate a long component when
// converting a relative lock to a host pathname.
static BOOL object_host_path(const BackdropObject *object, BOOL sidecar, char *host)
{
	const char *parent = object->path ? object->path : "";
	size_t size = strlen(parent) + strlen(object->name) + sizeof("/.info");
	char *name = AllocVec(size, MEMF_ANY);
	BOOL ok = FALSE;

	if (name)
	{
		strcpy(name, parent);
		if (AddPart(name, object->name, size))
		{
			if (sidecar)
				strcat(name, ".info");
			ok = linux_host_path(name, host, DOPUS_PATH_SIZE);
		}
		FreeVec(name);
	}
	return ok;
}

BOOL backdrop_sidecar_changed(BackdropObject *object)
{
	char *host = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY);
	BOOL changed = FALSE;
	if (host)
	{
		changed = mimehost_update_sidecar(&object->sidecar, object_host_path(object, TRUE, host) ? host : NULL);
		FreeVec(host);
	}
	return changed;
}

/* The caller holds the object list and has set the current directory to the
   parent of the file. The helper decodes files outside the drawing task. */
BOOL backdrop_thumbnail_update(BackdropInfo *info, BackdropObject *object, BOOL show)
{
	char *path;
	int changed;
	BOOL sidecar_changed;
	short position = GETICON_SAVE_POS | (info->lister ? GETICON_REMAP : 0);

	if (!object->icon || !(path = AllocVec(DOPUS_PATH_SIZE, MEMF_ANY)))
		return FALSE;
	sidecar_changed = backdrop_sidecar_changed(object);
	if (sidecar_changed)
	{
		if (show && info->window)
			backdrop_erase_icon(info, object, 0);
		backdrop_get_icon(info, object, position);
		if (show && info->window && object->icon)
			backdrop_render_object(info, object, BRENDERF_CLIP);
	}
	if (!(object->flags & BDOF_FAKE_ICON) || !object->icon || object->icon->do_Type == WBDRAWER)
	{
		thumbhost_release(object->thumbnail);
		object->thumbnail = NULL;
		FreeVec(path);
		return sidecar_changed;
	}
	if (object_host_path(object, FALSE, path))
		changed = thumbhost_request(&object->thumbnail, path, path, DOPUS_PATH_SIZE, info->lister != NULL);
	else
	{
		thumbhost_release(object->thumbnail);
		object->thumbnail = NULL;
		changed = object->thumbnail_source ? -1 : 0;
	}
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
				backdrop_get_icon(info, object, GETICON_KEEP | GETICON_POS_ONLY | position);
				backdrop_get_masks(object);
			}
		}
		else
			backdrop_get_icon(info, object, position);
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
	return sidecar_changed || changed;
}

void lister_update_thumbnails(Lister *lister, BOOL scan)
{
	BackdropInfo *info = lister->backdrop_info;
	BackdropObject *object;
	const char *parent = NULL;
	BPTR directory = 0, old = 0;
	BOOL redraw = FALSE, arrange = FALSE;

	if ((scan && !(lister->flags & LISTERF_VIEW_ICONS)) || (!scan && (info->flags & BDIF_DRAGGING)))
		return;

	lock_listlock(&info->objects, TRUE);
	// New jobs enter the head of the queue. Register the list backwards
	// so the first row starts decoding before the end of a large drawer.
	for (object = (BackdropObject *)info->objects.list.lh_TailPred; object->node.ln_Pred;
		 object = (BackdropObject *)object->node.ln_Pred)
	{
		if (!(object->flags & BDOF_ICON_VIEW) || !object->path || object->path[0] == '/' ||
			(object->flags & (BDOF_NO_POSITION | BDOF_SHOW_PENDING)) ||
			(!scan && !thumbhost_changed(object->thumbnail)))
			continue;

		// File names and .info sidecars are relative to the icon's own drawer.
		if (!parent || strcmp(parent, object->path))
		{
			if (directory)
				UnLock(CurrentDir(old));
			parent = object->path;
			if ((directory = backdrop_icon_lock(object)))
				old = CurrentDir(directory);
		}
		if (directory)
		{
			short width = object->pos.Width, height = object->pos.Height;
			if (backdrop_thumbnail_update(info, object, FALSE))
			{
				redraw = TRUE;
				if (object->pos.Width > width || object->pos.Height > height)
					arrange = TRUE;
			}
		}
		else
		{
			thumbhost_release(object->thumbnail);
			object->thumbnail = NULL;
		}
	}
	if (directory)
		UnLock(CurrentDir(old));
	if (redraw && lister_valid_window(lister) && (lister->flags & LISTERF_VIEW_ICONS))
	{
		if (arrange)
			lister_arrange_icons(info);
		backdrop_show_objects(info, BDSF_CLEAR | BDSF_RECALC);
	}
	unlock_listlock(&info->objects);
}
