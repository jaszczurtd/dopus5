/*
 * Directory Opus 5, AxRT (Linux) port
 * Listers from the last normal exit, kept beside their Environment.
 * AROS Public License version 1.1.
 */

#include "dopus.h"
#include "linux_launch.h"
#include "linux_session.h"
#include "linux_session_host.h"

#define ID_LSES MAKE_ID('L', 'S', 'E', 'S')
#define ID_DUAL MAKE_ID('D', 'U', 'A', 'L')
#define ID_DONE MAKE_ID('D', 'O', 'N', 'E')

struct SessionFile
{
	char path[DOPUS_PATH_SIZE];
	char temporary[DOPUS_PATH_SIZE];
	APTR iff;
	BOOL failed;
	struct SignalSemaphore lock;
};

struct SavedLister
{
	struct MinNode node;
	Cfg_Lister *cfg;
	struct SessionPanel *other;
};

static struct SessionFile *writing;

// On disk, the original DUAL chunk used 0 for a directory and 1 for
// DeviceList. Later values distinguish its variants and the buffer list.
enum { PANEL_DIRECTORY, PANEL_DEVICES, PANEL_DEVICES_FULL, PANEL_DEVICES_BRIEF, PANEL_BUFFERS };

static const ULONG view_flags[] = {0,
								   DLSTF_DEVICE_LIST,
								   DLSTF_DEVICE_LIST | DLSTF_DEV_FULL,
								   DLSTF_DEVICE_LIST | DLSTF_DEV_BRIEF,
								   DLSTF_CACHE_LIST};

static UBYTE buffer_view(DirBuffer *buffer)
{
	if (buffer->more_flags & DWF_CACHE_LIST)
		return PANEL_BUFFERS;
	if (!(buffer->more_flags & DWF_DEVICE_LIST))
		return PANEL_DIRECTORY;
	if (buffer->more_flags & DWF_DEV_FULL)
		return PANEL_DEVICES_FULL;
	return (buffer->more_flags & DWF_DEV_BRIEF) ? PANEL_DEVICES_BRIEF : PANEL_DEVICES;
}

static struct SessionFile *open_session(Cfg_Environment *env, BOOL write)
{
	struct SessionFile *file = AllocVec(sizeof(*file), MEMF_CLEAR);
	char *name = AllocVec(DOPUS_PATH_SIZE, 0);
	if (file && name && linux_host_path(env->path, name, DOPUS_PATH_SIZE) &&
		session_host_lister_path(name, file->path, write ? file->temporary : NULL, DOPUS_PATH_SIZE - 4))
	{
		linux_root_path(name, DOPUS_PATH_SIZE, write ? file->temporary : file->path);
		file->iff = IFFOpen(name, write ? IFF_WRITE : IFF_READ, ID_LSES);
		if (!file->iff && write)
			session_host_publish_listers(file->temporary, file->path, FALSE);
	}
	FreeVec(name);
	if (file && !file->iff)
	{
		FreeVec(file);
		file = NULL;
	}
	return file;
}

static void free_lister_list(struct MinList *list)
{
	OpenListerNode *node;
	while ((node = (OpenListerNode *)RemHead((struct List *)list)))
	{
		FreeListerDef((Cfg_Lister *)node->lister);
		FreeMemH(node);
	}
}

// A legacy Environment may still carry the exact RAM: window shipped in
// basedata.lha, even after the user chose different default dimensions.
static void size_stock_lister(Cfg_Environment *env, struct MinList *listers)
{
	const OpenListerNode *node = (OpenListerNode *)listers->mlh_Head;
	if (!node->node.ln_Succ || node->node.ln_Succ->ln_Succ || stricmp(FilePart(env->path), "default"))
		return;
	Cfg_Lister *cfg = (Cfg_Lister *)node->lister;
	if (!cfg || !cfg->path || stricmp(cfg->path, "RAM:") || cfg->lister.flags != DLSTF_SOURCE)
		return;
	struct IBox *box = &cfg->lister.pos[0];
	if (box->Left == 209 && box->Top == 51 && box->Width == 443 && box->Height == 583 &&
		(env->env->lister_width != 444 || env->env->lister_height != 574) && env->env->lister_width >= 64 &&
		env->env->lister_height >= 32)
	{
		box->Width = env->env->lister_width;
		box->Height = env->env->lister_height;
	}
}

// A saved layout that was not opened yet at the exit keeps both of its panels
// in the definition.
static BOOL read_whole(const Cfg_Lister *cfg, LONG size)
{
	if (!cfg)
		return FALSE;
	return (cfg->lister.flags & DLSTF_DUAL) || size == (LONG)sizeof(CFG_LSTR) ||
		   (cfg->path && strlen(cfg->path) + 1 == size - sizeof(CFG_LSTR));
}

// A complete, empty session is distinct from a missing or incomplete one.
void session_restore_listers(Cfg_Environment *env, struct MinList *listers)
{
	struct SessionFile *file = open_session(env, FALSE);
	if (!file)
	{
		size_stock_lister(env, listers);
		return;
	}
	struct MinList saved;
	struct SavedLister *node = NULL;
	ULONG id;
	NewList((struct List *)&saved);
	while ((id = IFFNextChunk(file->iff, 0)))
	{
		LONG size = IFFChunkSize(file->iff);
		if (id == ID_DUAL && node && !node->other && size >= 3 && size <= (LONG)sizeof(struct SessionPanel))
		{
			struct SessionPanel *panel = AllocVec(sizeof(*panel), MEMF_CLEAR);
			node->other = panel;
			if (!panel || IFFReadChunkBytes(file->iff, (APTR)panel, size) != size ||
				panel->active >= LISTER_DUAL_SIDES || panel->view > PANEL_BUFFERS ||
				strnlen(panel->path, size - 2) != (size_t)size - 3)
				break;
			continue;
		}
		if (id != ID_LSTR || size < (LONG)sizeof(CFG_LSTR) ||
			size > (LONG)(sizeof(CFG_LSTR) + 2 * sizeof(((DirBuffer *)0)->buf_Path) + sizeof(ListFormat)))
			break;
		if (!(node = AllocVec(sizeof(*node), MEMF_CLEAR)))
			break;
		AddTail((struct List *)&saved, (struct Node *)node);
		node->cfg = ReadListerDef(file->iff, ID_LSTR);
		if (!read_whole(node->cfg, size))
			break;
	}
	BOOL complete = id == ID_DONE && IFFChunkSize(file->iff) == 0 && !IFFNextChunk(file->iff, 0);
	if (complete)
		free_lister_list(listers);
	else
		size_stock_lister(env, listers);
	while ((node = (struct SavedLister *)RemHead((struct List *)&saved)))
	{
		if (complete)
		{
			lister_new_from_session(node->cfg, node->other);
		}
		else
		{
			FreeListerDef(node->cfg);
			FreeVec(node->other);
		}
		FreeVec(node);
	}
	IFFClose(file->iff);
	FreeVec(file);
}

// A special list command fills the active panel. Open that panel first;
// ordinary directory reads can then target either side of the window.
ULONG session_init_panels(Lister *lister, ULONG flags)
{
	struct SessionPanel *panel = lister->session_panel;
	if (!panel)
		return flags;
	if (!lister_dual_enter(lister))
	{
		lister->session_panel = NULL;
		FreeVec(panel);
		return flags;
	}
	int first = panel->view == PANEL_DIRECTORY ? panel->active : !panel->active;
	if (first)
		lister_dual_activate_other(lister);
	lister_dual_active_side(lister);
	return panel->view == PANEL_DIRECTORY ? flags : view_flags[panel->view];
}

// TRUE only while this call starts another read. Finishing the restore
// leaves the current unbusy event available for queued rescans and notices.
BOOL session_restore_panel(Lister *lister)
{
	struct SessionPanel *panel = lister->session_panel;
	if (!panel)
		return FALSE;
	if (!lister->session_panel_reading && lister_dual_one_window(lister))
	{
		const BOOL other_first = panel->view != PANEL_DIRECTORY;
		int side = other_first ? panel->active : !panel->active;
		char *path = other_first ? lister->lister->path : panel->path;
		if (other_first)
		{
			if (lister_dual_active_index(lister) != panel->active)
				lister_dual_activate_other(lister);
			lister_dual_active_side(lister);
			// A new dual lister can show its one special buffer on both sides.
			if (lister->lister->lister.flags & (DLSTF_DEVICE_LIST | DLSTF_CACHE_LIST))
				path = NULL;
		}
		if (path && *path)
		{
			lister_dual_view_side(lister, side);
			lister->session_panel_reading = read_directory(lister, path, GETDIRF_CANCHECKBUFS);
			lister_dual_active_side(lister);
			if (lister->session_panel_reading)
				return TRUE;
		}
	}
	/* A startup directory read can activate its target panel. Restore the
	   saved focus after both buffers have finished changing. */
	int active = lister_dual_active_index(lister);
	if (active >= 0 && active != panel->active)
		lister_dual_activate_other(lister);
	lister->session_panel = NULL;
	lister->session_panel_reading = FALSE;
	FreeVec(panel);
	if (lister_valid_window(lister))
		lister_show_name(lister_dual_active_side(lister));
	return FALSE;
}

void session_begin_listers(Cfg_Environment *env)
{
	writing = open_session(env, TRUE);
	if (writing)
		InitSemaphore(&writing->lock);
	else
		fprintf(stderr, "Directory Opus: cannot create lister session for %s\n", env->path);
}

// Called in the owning lister task before its window closes and before it
// replies to the main task's quit. No other task can close this window here.
void session_record_lister(Lister *lister)
{
	if (!writing || !lister->lister)
		return;
	// If logout interrupts startup, the original configuration still
	// describes the panel that has not finished reading its directory.
	struct SessionPanel other, *panel = lister->session_panel;
	BOOL ok = TRUE;
	if (!panel && !(lister->flags2 & LISTERF2_UNAVAILABLE))
	{
		lister_dual_active_side(lister);
		int active = lister_dual_active_index(lister);
		lister_update(lister);
		// The other panel gets a chunk of its own, which also knows a list in it
		lister->lister->lister.flags &=
			~(DLSTF_DEVICE_LIST | DLSTF_CACHE_LIST | DLSTF_DEV_FULL | DLSTF_DEV_BRIEF | DLSTF_DUAL | DLSTF_DUAL_RIGHT);
		lister->lister->lister.flags |= view_flags[buffer_view(lister->cur_buffer)];
		ok = !*lister->cur_buffer->buf_Path || lister->lister->path;
		if (active >= 0)
		{
			DirBuffer *buffer = lister_dual_side_buffer(lister, !active);
			other.active = active;
			other.view = buffer_view(buffer);
			strcpy(other.path, buffer->buf_Path);
			panel = &other;
		}
	}
	ObtainSemaphore(&writing->lock);
	if (!ok || !SaveListerDef(writing->iff, lister->lister) ||
		(panel &&
		 !IFFWriteChunk(
			 writing->iff, (APTR)panel, ID_DUAL, offsetof(struct SessionPanel, path) + strlen(panel->path) + 1)))
		writing->failed = TRUE;
	ReleaseSemaphore(&writing->lock);
}

void session_end_listers(void)
{
	if (!writing)
		return;
	BOOL complete = !writing->failed && IFFWriteChunk(writing->iff, "", ID_DONE, 0);
	IFFClose(writing->iff);
	if (!session_host_publish_listers(writing->temporary, writing->path, complete))
		fprintf(stderr, "Directory Opus: cannot save lister session %s\n", writing->path);
	FreeVec(writing);
	writing = NULL;
}
