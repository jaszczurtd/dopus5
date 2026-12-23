/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */

#include <stdlib.h>
#include "dopus.h"
#include "lister_preview_selection.h"
#include <dopus/linux_mounts.h>

// A snapshot owns one allocation. No pointer into a buffer survives the
// lister's call, even if a reread replaces every entry in the same directory.
struct PreviewSelection
{
	UQUAD version, selected_bytes;
	short side;
	unsigned int count;
	PreviewEntry entries[];
};

unsigned int preview_selection_count(const PreviewSelection *state)
{
	return state ? state->count : 0;
}

PreviewEntry *preview_selection_entry(PreviewSelection *state, unsigned int index)
{
	return index < preview_selection_count(state) ? state->entries + index : NULL;
}

void preview_selection_remove(PreviewSelection *state, unsigned int index)
{
	PreviewEntry *row = preview_selection_entry(state, index);
	if (row)
	{
		--state->count;
		memmove(row, row + 1, (state->count - index) * sizeof(*row));
	}
}

void preview_selection_free(PreviewSelection *state)
{
	FreeVec(state);
}

// A directory rename updates the expanded path. A cache hit can leave
// a component cut to the size of a FileInfoBlock, so also keep the full
// Linux path saved by read_dir. Neither case needs a file system lock.
static const char *preview_directory(DirBuffer *buffer, char *root)
{
	BOOL expanded;

	if (buffer->buf_CustomHandler[0] || (buffer->more_flags & DWF_TRASH))
		return "";
	strcpy(root, buffer->buf_ExpandedPath);
	expanded = linux_host_of_root(root);
	if (expanded && !linux_mount_cut_component(root))
		return root;
	if (buffer->buf_HostDir && buffer->buf_HostDir[0] == '/')
		return buffer->buf_HostDir;
	return expanded ? root : "";
}

// In the Trash the name in files/ may differ from the displayed name.
static const char *preview_trash_path(DirBuffer *buffer, DirEntry *entry)
{
	if (buffer->more_flags & DWF_TRASH)
		return (const char *)GetTagData(DE_LinuxTrash, 0, entry->de_Tags);
	return NULL;
}

static BOOL preview_folder(int type)
{
	return type == ST_USERDIR || type == ST_LINKDIR || type == ENTRY_DIRECTORY;
}

static BOOL preview_selected(DirBuffer *buffer, DirEntry *entry, size_t dir_len)
{
	const char *name = entry->de_Node.dn_Name;
	int type = entry->de_Node.dn_Type;
	if ((entry->de_Flags & (ENTF_SELECTED | ENTF_FAKE)) != ENTF_SELECTED)
		return FALSE;
	if (type != ST_FILE && type != ST_LINKFILE && type != ENTRY_FILE && !preview_folder(type))
		return FALSE;
	if (buffer->more_flags & DWF_TRASH)
	{
		const char *path = preview_trash_path(buffer, entry);
		return path && *path == '/';
	}
	return dir_len && *name && !strchr(name, '/') && strcmp(name, ".") && strcmp(name, "..");
}

static BOOL preview_empty(DirBuffer *buffer)
{
	if (buffer->more_flags & (DWF_DEVICE_LIST | DWF_CACHE_LIST))
		return TRUE;
	if (buffer->buf_CustomHandler[0])
		return !(buffer->more_flags & DWF_TRASH);
	return !buffer->buf_SelectedFiles[0] && !buffer->buf_SelectedDirs[0];
}

static BOOL preview_current(PreviewSelection *state, DirBuffer *buffer, short side)
{
	return state && state->version && state->version == buffer->buf_PreviewVersion && state->side == side &&
		   state->selected_bytes == buffer->buf_SelectedBytes[0];
}

// Use the actual selection flags, including changes made by a custom handler.
// The same number and size of selected files can describe a different set.
static PreviewSelection *preview_allocate(DirBuffer *buffer, size_t dir_len)
{
	PreviewSelection *copy;
	DirEntry *entry;
	size_t count = 0, bytes = sizeof(*copy);

	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
	{
		const char *trash;
		if (!preview_selected(buffer, entry, dir_len))
			continue;
		trash = preview_trash_path(buffer, entry);
		bytes += sizeof(PreviewEntry) + strlen(entry->de_Node.dn_Name) + 1 + (trash ? strlen(trash) : dir_len) + 1;
		++count;
		if ((ULONG)bytes != bytes)
			return NULL;
	}
	if ((copy = AllocVec(bytes, MEMF_ANY)))
		copy->count = count;
	return copy;
}

static char *preview_copy_entry(PreviewEntry *row, DirEntry *entry, char *text, const char *dir, const char *trash)
{
	const struct DateStamp *date = &entry->de_Date;
	const char *name = entry->de_Node.dn_Name;
	row->resume_ms = 0;
	row->paused = 0;
	row->folder = preview_folder(entry->de_Node.dn_Type);
	row->size = entry->de_Size;
	row->revision = ((UQUAD)(ULONG)date->ds_Days << 32) | ((UQUAD)(UWORD)date->ds_Minute << 16) | (UWORD)date->ds_Tick;
	strcpy(row->access, ENTRY_ACCESS(entry));
	row->path = text;
	if (trash)
	{
		strcpy(text, trash);
		text += strlen(text) + 1;
	}
	else
	{
		strcpy(text, dir);
		text += strlen(dir);
		if (text[-1] != '/')
			*text++ = '/';
	}
	// In an ordinary directory name points at the last component of path.
	row->name = text;
	strcpy(text, name);
	return text + HostNameFromAmiga(text) + 1;
}

static PreviewSelection *preview_copy(DirBuffer *buffer, short side)
{
	static UQUAD version;
	char root[sizeof(buffer->buf_ExpandedPath)];
	const char *dir = preview_directory(buffer, root);
	size_t dir_len = strlen(dir);
	PreviewSelection *copy = preview_allocate(buffer, dir_len);
	unsigned int index = 0;
	DirEntry *entry;
	char *text;

	if (!copy)
		return NULL;
	text = (char *)(copy->entries + copy->count);
	for (entry = (DirEntry *)buffer->entry_list.mlh_Head; index < copy->count && entry->de_Node.dn_Succ;
		 entry = (DirEntry *)entry->de_Node.dn_Succ)
		if (preview_selected(buffer, entry, dir_len))
			text = preview_copy_entry(&copy->entries[index++], entry, text, dir, preview_trash_path(buffer, entry));

	// Use a unique number even when the lister switches between cached
	// buffers with the same path or the allocator reuses a buffer address.
	copy->side = side;
	copy->selected_bytes = buffer->buf_SelectedBytes[0];
	copy->version = buffer->buf_PreviewVersion = DOPUS_ATOMIC_ADD(version, 1);
	return copy;
}

// A reread for another file must not restart the currently playing movie.
static BOOL preview_equal(const PreviewSelection *a, const PreviewSelection *b)
{
	unsigned int index;

	if (preview_selection_count(a) != preview_selection_count(b))
		return FALSE;
	if (!preview_selection_count(a))
		return TRUE;
	if (a->side != b->side)
		return FALSE;
	for (index = 0; index < a->count; ++index)
	{
		const PreviewEntry *x = a->entries + index, *y = b->entries + index;
		if (x->folder != y->folder || x->revision != y->revision || x->size != y->size || strcmp(x->name, y->name) ||
			strcmp(x->path, y->path) || strcmp(x->access, y->access))
			return FALSE;
	}
	return TRUE;
}

static int preview_path_order(const void *a, const void *b)
{
	return strcmp(((const PreviewEntry *)a)->path, ((const PreviewEntry *)b)->path);
}

// The old copy is about to be freed. Use it as scratch space for only
// the files with playback state. Both the directory and the new selection
// keep their display order. The buffer lock has already been released.
static void preview_resume(PreviewSelection *old, PreviewSelection *copy)
{
	unsigned int i, used = 0;

	if (!preview_selection_count(old) || !preview_selection_count(copy) || old->side != copy->side)
		return;
	for (i = 0; i < old->count; ++i)
	{
		PreviewEntry *row = &old->entries[i];
		if (row->resume_ms || row->paused)
			old->entries[used++] = *row;
	}
	if (!used)
		return;
	if (used > 1)
		qsort(old->entries, used, sizeof(PreviewEntry), preview_path_order);
	for (i = 0; i < copy->count; ++i)
	{
		PreviewEntry *row = &copy->entries[i];
		const PreviewEntry *saved = bsearch(row, old->entries, used, sizeof(PreviewEntry), preview_path_order);
		if (saved && saved->size == row->size && saved->revision == row->revision)
		{
			row->resume_ms = saved->resume_ms;
			row->paused = saved->paused;
		}
	}
}

static int preview_replace(PreviewSelection **state, PreviewSelection *copy)
{
	int changed;

	if (!*state && !copy)
		return 0;
	if (*state && copy && preview_equal(*state, copy))
	{
		(*state)->version = copy->version;
		(*state)->side = copy->side;
		(*state)->selected_bytes = copy->selected_bytes;
		preview_selection_free(copy);
		return 0;
	}
	changed = preview_selection_count(*state) || preview_selection_count(copy);
	preview_resume(*state, copy);
	preview_selection_free(*state);
	*state = copy;
	return changed;
}

int preview_selection_update(Lister *lister, PreviewSelection **state)
{
	DirBuffer *buffer;
	short side;
	PreviewSelection *copy;

	if (DOPUS_ATOMIC_LOAD(lister->flags) & (LISTERF_BUSY | LISTERF_LOCK))
		return -1;
	// Inline editing temporarily writes into the directory entry.
	if (lister->edit_type >= 0)
		return 0;
	side = lister_dual_active_index(lister);
	buffer = lister_dual_side_buffer(lister, side);
	if (!buffer || !GetSemaphore(&buffer->semaphore, SEMF_EXCLUSIVE | SEMF_ATTEMPT, 0))
		return -1;
	if (buffer->flags & DWF_READING)
	{
		FreeSemaphore(&buffer->semaphore);
		return -1;
	}
	if (preview_empty(buffer))
	{
		FreeSemaphore(&buffer->semaphore);
		return preview_replace(state, NULL);
	}
	if (preview_current(*state, buffer, side))
	{
		FreeSemaphore(&buffer->semaphore);
		return 0;
	}
	copy = preview_copy(buffer, side);
	FreeSemaphore(&buffer->semaphore);
	return copy ? preview_replace(state, copy) : -1;
}
