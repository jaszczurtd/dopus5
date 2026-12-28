/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../Library/linux_host_env.h"
#include "../Library/linux_preview_wire.h"

/* A lister owns its visible handles. A worker retains a borrowed handle until
   it has reaped the decoder. Never take the queue lock across I/O or a wait. */
struct PreviewHost
{
	PreviewHost *next;
	PreviewWire *wire;
	size_t length;
	unsigned reader;
	int fd, file, play, seen, active, cancelled, queued, closed, failed, waiting;
	long long position;
	char path[];
};

enum { WORKERS = 4, MOVIES = 2 };
static char program[PATH_MAX];
static pthread_t pool[WORKERS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available = PTHREAD_COND_INITIALIZER;
static PreviewHost *head, **tail = &head;
static int threads, playing, scanning, stopping;

static void release(PreviewHost *h)
{
	if (h->wire)
		munmap(h->wire, h->length);
	if (h->fd >= 0)
		close(h->fd);
	if (h->file >= 0)
		close(h->file);
	free(h);
}

static void enqueue(PreviewHost *h)
{
	if (!h->queued)
	{
		atomic_fetch_and(&h->wire->middle, ~PREVIEW_DIRTY);
		h->queued = 1;
		h->waiting = 0;
		h->failed = 0;
		h->next = NULL;
		*tail = h;
		tail = &h->next;
		pthread_cond_signal(&available);
	}
}

static void remove_job(PreviewHost **link)
{
	PreviewHost *h = *link;
	if (!(*link = h->next))
		tail = link;
	h->queued = 0;
}

/* Only one tree walk at a time. Leave the other workers free for files,
   even when several folders precede them in the selection. */
static PreviewHost **next_job(void)
{
	PreviewHost **link = &head;
	while (*link && scanning && (*link)->wire->folder)
		link = &(*link)->next;
	return link;
}

static PreviewHost *take_job(void)
{
	pthread_mutex_lock(&lock);
	PreviewHost **link;
	while (!*(link = next_job()) && !stopping)
		pthread_cond_wait(&available, &lock);
	PreviewHost *h = *link;
	if (h)
	{
		remove_job(link);
		h->active = 1;
		PreviewWire *w = h->wire;
		if (w->folder)
			scanning = 1;
		w->play = h->play && playing < MOVIES;
		playing += w->play;
		w->initial = !h->seen;
		w->start_ms = h->position;
		atomic_store(&w->seek_ms, -1);
		/* Even a decoder killed mid-publication cannot take the front slot. */
		w->writer = 3 - h->reader - (atomic_fetch_and(&w->middle, ~PREVIEW_DIRTY) & ~PREVIEW_DIRTY);
	}
	pthread_mutex_unlock(&lock);
	return h;
}

static void finished(PreviewHost *h, int success)
{
	pthread_mutex_lock(&lock);
	playing -= h->wire->play;
	if (h->wire->folder)
	{
		scanning = 0;
		pthread_cond_signal(&available);
	}
	h->active = 0;
	int closed = h->closed;
	if (h->cancelled && !closed && !stopping)
	{
		h->cancelled = 0;
		enqueue(h);
	}
	else
		h->failed = !success;
	pthread_mutex_unlock(&lock);
	if (closed)
		release(h);
}

/* The channel as stdin, a file of the caller as PREVIEW_FILE, nothing else */
static int pass_files(posix_spawn_file_actions_t *actions, const PreviewHost *h)
{
	if (posix_spawn_file_actions_adddup2(actions, h->fd, STDIN_FILENO))
		return 0;
	if (h->file >= 0 && posix_spawn_file_actions_adddup2(actions, h->file, PREVIEW_FILE))
		return 0;
	return !posix_spawn_file_actions_addclosefrom_np(actions, h->file >= 0 ? PREVIEW_FILE + 1 : PREVIEW_FILE);
}

static pid_t start_decoder(PreviewHost *h)
{
	char *argv[] = {program, h->path, NULL};
	char **env = hostenv_environ();
	if (!env)
		return -1;
	posix_spawn_file_actions_t actions;
	pid_t pid = -1;
	if (!posix_spawn_file_actions_init(&actions))
	{
		if (pass_files(&actions, h) && posix_spawn(&pid, program, &actions, NULL, argv, env))
			pid = -1;
		posix_spawn_file_actions_destroy(&actions);
	}
	hostenv_free(env);
	return pid;
}

static int monitor(PreviewHost *h, pid_t pid)
{
	if (pid <= 0)
		return 0;
	for (;;)
	{
		int status;
		pid_t done = waitpid(pid, &status, WNOHANG);
		if (done == pid)
			return WIFEXITED(status) && WEXITSTATUS(status) == 0;
		if (done < 0 && errno != EINTR)
			return 0;
		pthread_mutex_lock(&lock);
		int cancel = h->cancelled || stopping;
		pthread_mutex_unlock(&lock);
		if (cancel)
		{
			kill(pid, SIGKILL);
			while (waitpid(pid, NULL, 0) < 0 && errno == EINTR)
				;
			return 0;
		}
		usleep(25000);
	}
}

static void *worker(void *unused)
{
	(void)unused;
	pthread_setname_np(pthread_self(), "dopus_preview");
	setpriority(PRIO_PROCESS, 0, 10);
	PreviewHost *h;
	while ((h = take_job()))
		finished(h, monitor(h, start_decoder(h)));
	return NULL;
}

void previewhost_init(const char *helper)
{
	if (helper && strlen(helper) < sizeof(program))
		strcpy(program, helper);
}

void previewhost_cleanup(void)
{
	pthread_mutex_lock(&lock);
	stopping = 1;
	while (head)
		remove_job(&head);
	pthread_cond_broadcast(&available);
	pthread_mutex_unlock(&lock);
	for (int i = 0; i < threads; ++i)
		pthread_join(pool[i], NULL);
	threads = playing = stopping = 0;
	program[0] = 0;
}

static int prepare(PreviewHost *h, int file, int width, int height)
{
	h->fd = h->file = -1;
	if (file >= 0 && (h->file = fcntl(file, F_DUPFD_CLOEXEC, PREVIEW_FILE + 1)) < 0)
		return 0;
	if (width > PREVIEW_MAX_EDGE)
		width = PREVIEW_MAX_EDGE;
	if (height > PREVIEW_MAX_EDGE)
		height = PREVIEW_MAX_EDGE;
	h->length = sizeof(PreviewWire) + 3u * width * height * 4;
	h->fd = memfd_create("dopus-preview", MFD_CLOEXEC);
	if (h->fd < 0 || ftruncate(h->fd, h->length))
		return 0;
	void *wire = mmap(NULL, h->length, PROT_READ | PROT_WRITE, MAP_SHARED, h->fd, 0);
	if (wire == MAP_FAILED)
		return 0;
	h->wire = wire;
	h->wire->file = file >= 0;
	h->wire->width = width;
	h->wire->height = height;
	atomic_init(&h->wire->middle, 1);
	atomic_init(&h->wire->seek_ms, -1);
	return 1;
}

static PreviewHost *
open_job(const char *path, int file, int width, int height, int play, long long start_ms, int folder, int mode)
{
	if (!program[0] || !path || (file < 0 && path[0] != '/') || width <= 0 || height <= 0)
		return NULL;
	PreviewHost *h = calloc(1, sizeof(*h) + strlen(path) + 1);
	if (!h)
		return NULL;
	/* A folder sends only metadata. It never needs a full image buffer. */
	if (folder)
		width = height = 1;
	if (!prepare(h, file, width, height))
	{
		release(h);
		return NULL;
	}
	strcpy(h->path, path);
	h->wire->folder = folder;
	h->wire->mode = mode;
	h->play = play && !folder;
	h->position = start_ms > 0 ? start_ms : 0;
	pthread_mutex_lock(&lock);
	if (threads < WORKERS && !pthread_create(&pool[threads], NULL, worker, NULL))
		++threads;
	if (threads)
		enqueue(h);
	else
		h->failed = 1;
	pthread_mutex_unlock(&lock);
	return h;
}

PreviewHost *previewhost_check(const char *path)
{
	return open_job(path, -1, 1, 1, 0, 0, 0, PREVIEW_POLICY);
}

PreviewHost *
previewhost_open(const char *path, int file, int width, int height, int play, long long start_ms, int folder)
{
	return open_job(path, file, width, height, play, start_ms, folder, PREVIEW_CONTENTS);
}

static void read_frame(PreviewHost *h, PreviewFrame *out)
{
	PreviewWire *w = h->wire;
	h->reader = atomic_exchange(&w->middle, h->reader) & ~PREVIEW_DIRTY;
	*out = w->frames[h->reader];
	out->pixels = out->width && out->height ? preview_slot(w, h->reader) : NULL;
	if (out->pixels)
	{
		if (out->complete && out->video && h->play && !w->play)
			h->waiting = out->waiting = 1;
		h->seen = 1;
		h->position = out->position_ms;
	}
}

int previewhost_poll(PreviewHost *h, PreviewFrame *out)
{
	if (!h || !out)
		return -1;
	PreviewWire *w = h->wire;
	if (pthread_mutex_trylock(&lock))
		return 0;
	// A previous selection may still be shutting down when the next
	// movie starts. Keep its poster and retry only when a slot is free.
	if (h->waiting && !h->active && playing < MOVIES)
		enqueue(h);
	int result = h->failed ? -1 : 0;
	if (!h->cancelled && (atomic_load(&w->middle) & PREVIEW_DIRTY))
	{
		read_frame(h, out);
		result = 1;
	}
	pthread_mutex_unlock(&lock);
	return result;
}

void previewhost_control(PreviewHost *h, int play, long long seek_ms)
{
	if (!h)
		return;
	pthread_mutex_lock(&lock);
	h->play = play;
	if (seek_ms >= 0)
		h->position = seek_ms;
	if (!h->active)
		enqueue(h);
	else if (h->wire->play && play && !h->cancelled)
	{
		if (seek_ms >= 0)
			atomic_store(&h->wire->seek_ms, seek_ms);
	}
	else
		h->cancelled = 1;
	pthread_mutex_unlock(&lock);
}

void previewhost_close(PreviewHost *h)
{
	if (!h)
		return;
	pthread_mutex_lock(&lock);
	if (h->queued)
	{
		PreviewHost **link = &head;
		while (*link != h)
			link = &(*link)->next;
		remove_job(link);
	}
	int active = h->active;
	h->cancelled = h->closed = 1;
	pthread_mutex_unlock(&lock);
	if (!active)
		release(h);
}

/* A row may be drawn many times, including while its decoder is starting.
   Keep both positive and negative answers. Only two decoders per lister
   may work on rows, leaving room for the selection preview. */
enum { ICON_JOBS = 2, ICON_ROWS = 256, ICON_EDGE = 128 };
typedef struct RowIcon
{
	struct RowIcon *next;
	PreviewHost *job;
	unsigned char *pixels;
	unsigned long long revision;
	int size, done;
	char path[];
} RowIcon;

struct PreviewIcons
{
	RowIcon *first;
	int count, active, repaint;
};

int previewicons_candidate(const char *name)
{
	const char *extension = strrchr(name, '.');
	return extension && !strcasecmp(extension, ".exe");
}

static void release_icon(PreviewIcons *cache, RowIcon *row)
{
	if (row->job)
	{
		previewhost_close(row->job);
		--cache->active;
	}
	free(row->pixels);
	free(row);
}

void previewicons_free(PreviewIcons *cache)
{
	if (!cache)
		return;
	while (cache->first)
	{
		RowIcon *row = cache->first;
		cache->first = row->next;
		release_icon(cache, row);
	}
	free(cache);
}

/* Most recently drawn first. Don't replace a full set during the repaint
   triggered by a completed icon: on a very tall display this could chase
   the same rows indefinitely. */
static RowIcon *lookup_icon(PreviewIcons *cache, const char *path, int size, unsigned long long revision)
{
	RowIcon **link = &cache->first, **last = link;
	RowIcon *row;
	while ((row = *link))
	{
		if (row->size == size && row->revision == revision && !strcmp(row->path, path))
		{
			*link = row->next;
			return row;
		}
		last = link;
		link = &row->next;
	}
	if (cache->count == ICON_ROWS)
	{
		if (cache->repaint)
			return NULL;
		release_icon(cache, *last);
		*last = NULL;
		--cache->count;
	}
	row = calloc(1, sizeof(*row) + strlen(path) + 1);
	if (!row)
		return NULL;
	row->size = size;
	row->revision = revision;
	strcpy(row->path, path);
	++cache->count;
	return row;
}

static void start_icon(PreviewIcons *cache, RowIcon *row)
{
	if (cache->active >= ICON_JOBS || row->job || row->done)
		return;
	row->job = open_job(row->path, -1, row->size, row->size, 0, 0, 0, PREVIEW_ROW_ICON);
	if (row->job)
		++cache->active;
	else
		row->done = 1;
}

const unsigned char *previewicons_get(PreviewIcons **cache,
									  const char *path,
									  int size,
									  unsigned long long revision,
									  int *pending)
{
	*pending = 0;
	if (size < 1 || size > ICON_EDGE || !path || path[0] != '/')
		return NULL;
	if (!*cache && !(*cache = calloc(1, sizeof(**cache))))
		return NULL;
	RowIcon *row = lookup_icon(*cache, path, size, revision);
	if (!row)
		return NULL;
	row->next = (*cache)->first;
	(*cache)->first = row;
	start_icon(*cache, row);
	*pending = !row->done;
	return row->pixels;
}

static unsigned char *copy_icon(const PreviewFrame *frame, int size)
{
	if (!frame->icon || !frame->pixels || frame->width > size || frame->height > size)
		return NULL;
	unsigned char *pixels = calloc(size * size, 4);
	if (!pixels)
		return NULL;
	int x = (size - frame->width) / 2, y = (size - frame->height) / 2;
	for (int i = 0; i < frame->height; ++i)
		memcpy(pixels + ((y + i) * size + x) * 4, frame->pixels + i * frame->width * 4, frame->width * 4);
	return pixels;
}

int previewicons_poll(PreviewIcons *cache)
{
	int flags = 0;
	if (!cache)
		return 0;
	for (RowIcon *row = cache->first; row; row = row->next)
	{
		if (!row->job)
			continue;
		PreviewFrame frame;
		int result = previewhost_poll(row->job, &frame);
		if (!result)
			continue;
		if (result > 0)
			row->pixels = copy_icon(&frame, row->size);
		previewhost_close(row->job);
		row->job = NULL;
		--cache->active;
		row->done = 1;
		if (row->pixels)
			flags |= PREVIEW_ICONS_CHANGED;
	}
	for (RowIcon *row = cache->first; row && cache->active < ICON_JOBS; row = row->next)
		start_icon(cache, row);
	cache->repaint = flags & PREVIEW_ICONS_CHANGED;
	return flags | (cache->active || cache->repaint ? PREVIEW_ICONS_PENDING : 0);
}
