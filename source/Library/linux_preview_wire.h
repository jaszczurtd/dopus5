/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */
#ifndef DOPUS_LINUX_PREVIEW_WIRE_H
#define DOPUS_LINUX_PREVIEW_WIRE_H

#include <stdatomic.h>
#include <stddef.h>
#include "../Program/linux_preview_host.h"

/* Producer and consumer each own a slot. The third slot, exchanged atomically,
   holds only the latest publication. One handle maps one private memfd. */
enum { PREVIEW_DIRTY = 4, PREVIEW_MAX_EDGE = 1024 };
enum { PREVIEW_CONTENTS, PREVIEW_POLICY, PREVIEW_ROW_ICON };
/* The descriptor of the contents, when wire->file is set */
enum { PREVIEW_FILE = 3 };
#define PREVIEW_FILE_PATH "/proc/self/fd/3"
typedef struct
{
	int width, height, play, initial, folder, file, mode;
	long long start_ms;
	atomic_llong seek_ms;
	atomic_uint middle;
	unsigned writer;
	PreviewFrame frames[3];
	unsigned char pixels[];
} PreviewWire;

static inline size_t preview_stride(const PreviewWire *wire)
{
	return (size_t)wire->width * wire->height * 4;
}

static inline unsigned char *preview_slot(PreviewWire *wire, unsigned slot)
{
	return wire->pixels + preview_stride(wire) * slot;
}

static inline void preview_publish(PreviewWire *wire, const PreviewFrame *frame)
{
	wire->frames[wire->writer] = *frame;
	wire->writer = atomic_exchange(&wire->middle, wire->writer | PREVIEW_DIRTY) & ~PREVIEW_DIRTY;
}

int preview_media(PreviewWire *wire, PreviewFrame *frame, int fd);

#endif
