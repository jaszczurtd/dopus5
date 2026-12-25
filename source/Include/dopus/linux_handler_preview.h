/* Directory Opus 5, previews of what a custom handler shows. AROS Public License 1.1. */
#ifndef DOPUS_LINUX_HANDLER_PREVIEW_H
#define DOPUS_LINUX_HANDLER_PREVIEW_H

#include <exec/ports.h>
#include <stdlib.h>
#include <unistd.h>

/* The entries of a custom handler (the files of an archive) have no Linux
   path. A handler set with the keyword "preview" gets this message, which
   is no ARexx message, for each one that Preview shows. The lister and the
   handler share it without waiting for each other: the lister looks at the
   state now and then, and who releases it last frees it. */
#define LINUX_PREVIEW_NAME "DOpus preview 2"

enum { LINUX_PREVIEW_WAITING, LINUX_PREVIEW_READY, LINUX_PREVIEW_FAILED };

typedef struct LinuxPreviewRequest
{
	struct Message msg;				   // ln_Name is LINUX_PREVIEW_NAME, no reply
	struct LinuxPreviewRequest *next;  // for the queue of the handler
	int users, state, cancelled;	   // only with DOPUS_ATOMIC_*
	int folder;						   // counts instead of a file
	// Set before the state READY
	int fd;		  // the contents, in a file without a name
	int partial;  // the size is not complete
	unsigned long long files, folders, bytes;
	// The handler checks the archive itself before reading an entry.
	BOOL (*allowed)(const char *path, BOOL (*stop)(void *), void *arg);
	char path[];  // of the entry, as the lister shows it
} LinuxPreviewRequest;

static inline void linux_preview_release(LinuxPreviewRequest *request)
{
	if (DOPUS_ATOMIC_ADD(request->users, -1))
		return;
	if (request->fd >= 0)
		close(request->fd);
	free(request);
}

#endif
