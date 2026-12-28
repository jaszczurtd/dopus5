/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */
#ifndef DOPUS_LISTER_PREVIEW_H
#define DOPUS_LISTER_PREVIEW_H

#include "lister_preview_selection.h"
#undef ABS
#include <clib/macros.h>
#include "linux_preview_host.h"
#include <dopus/linux_handler_preview.h>

enum { PREVIEW_SPLIT = 5, PREVIEW_MARGIN = 9, PREVIEW_SCROLL = 13, PREVIEW_TAB = 22 };

// Only visible sections own decoder handles. No reference into the directory
// list or its selection snapshot survives a change of selection.
typedef struct PreviewSection
{
	struct PreviewSection *next;
	PreviewHost *host;
	LinuxPreviewRequest *request;  // an entry its handler has not answered for yet
	PreviewFrame frame;
	unsigned long long size, revision;
	unsigned int index;
	int top, bottom, width, changed, requested, details, folder;
	int name_lines, path_y, path_end, folder_end[4];
	char access[16];
	char folder_values[4][48];	// Last displayed file count, folder count, size and access
	char path[];
} PreviewSection;

typedef struct ListerPreview
{
	PreviewSelection *selection;
	PreviewSection *visible;
	TimerHandle *timer;
	unsigned int count, first;
	long long offset, range, first_y, extra;
	int preferred;
	int left, right, top, bottom, body, line, picture, stride, image_width;
	int thumb, thumb_height;
	int drag, grab, wanted, mode;
	BOOL compact, dirty;
} ListerPreview;

static inline int preview_picture_y(const ListerPreview *p, const PreviewSection *s)
{
	return s->top + s->name_lines * p->line + 9;
}

static inline int preview_controls_y(const ListerPreview *p, const PreviewSection *s)
{
	return preview_picture_y(p, s) + p->picture;
}

static inline int preview_image_x(const ListerPreview *p)
{
	return p->left + PREVIEW_SPLIT + PREVIEW_MARGIN;
}

static inline int preview_seek_x(const ListerPreview *p)
{
	return preview_image_x(p) + p->image_width / 2;
}

int lister_preview_measure(Lister *lister, ListerPreview *p, PreviewSection *s);
void lister_preview_paint(Lister *lister, ListerPreview *p);

#endif
