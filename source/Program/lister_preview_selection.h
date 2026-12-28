/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */
#ifndef DOPUS_LISTER_PREVIEW_SELECTION_H
#define DOPUS_LISTER_PREVIEW_SELECTION_H

typedef struct
{
	char *name, *path;	// Display name and absolute Linux path; of a handler (an archive) the path it shows
	unsigned long long size;
	char access[16];
	unsigned long long revision;  // Modification time as known to the lister
	long long resume_ms;
	int paused, folder;
	int extra;	// Space for wrapped text beyond the usual section height
} PreviewEntry;

typedef struct PreviewSelection PreviewSelection;

// A local file in a visible row, whether selected or not.
BOOL preview_row_file(DirBuffer *buffer, const DirEntry *entry, PreviewEntry *row, char *path, size_t size);

// Lister process only. 1 replaces the selection, 0 leaves it unchanged,
// -1 keeps the previous selection until the caller can try again.
int preview_selection_update(Lister *lister, PreviewSelection **state);
unsigned int preview_selection_count(const PreviewSelection *state);
// The port of the handler that has the entries, "" for files of Linux.
const char *preview_selection_handler(const PreviewSelection *state);
// The copy belongs to the selection, until its next change or release.
PreviewEntry *preview_selection_entry(PreviewSelection *state, unsigned int index);
void preview_selection_remove(PreviewSelection *state, unsigned int index);
void preview_selection_free(PreviewSelection *state);
// The selected files of a buffer grew from before to now bytes: the same
// selection, so its preview goes on.
void preview_selection_resized(PreviewSelection *state, UQUAD before, UQUAD now);

#endif
