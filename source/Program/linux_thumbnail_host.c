/* The session task runs one helper at a time. Views can be redrawn or
   closed while a thumbnailer is working. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../Library/linux_host_env.h"
#include "linux_thumbnail_host.h"
#include "linux_icon_temp.h"

struct DesktopThumbnail
{
	struct DesktopThumbnail *next;
	char *image;
	struct stat source;
	int queued, changed, valid, lister;
	char path[];
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct DesktopThumbnail *jobs, *active;
static pid_t child;
static char *pending;
static struct timespec deadline;
static char helper[PATH_MAX], cache[PATH_MAX];

void thumbhost_init(const char *program)
{
	const char *xdg = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
	pthread_mutex_lock(&lock);
	if (xdg && *xdg == '/')
		snprintf(cache, sizeof(cache), "%s/dopus5/thumbnails", xdg);
	else if (home)
		snprintf(cache, sizeof(cache), "%s/.cache/dopus5/thumbnails", home);
	if (cache[0])
	{
		icon_cache_mkdirs(cache);
		icon_temp_prune(cache, "preview", 0);
	}
	snprintf(helper, sizeof(helper), "%s", program);
	pthread_mutex_unlock(&lock);
}

static int same_source(const struct stat *a, const struct stat *b)
{
	return a->st_dev == b->st_dev && a->st_ino == b->st_ino && a->st_size == b->st_size &&
		   a->st_mtim.tv_sec == b->st_mtim.tv_sec && a->st_mtim.tv_nsec == b->st_mtim.tv_nsec &&
		   a->st_ctim.tv_sec == b->st_ctim.tv_sec && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
}

static void queue_job(struct DesktopThumbnail *job)
{
	job->queued = 1;
	job->valid = 0;
	job->changed = 1;
}

int thumbhost_request(struct DesktopThumbnail **slot, const char *path, char *out, int capacity, int lister)
{
	struct DesktopThumbnail *job = *slot;
	struct stat source;
	int result = 0;

	if (stat(path, &source) != 0 || !S_ISREG(source.st_mode))
	{
		if (job)
		{
			thumbhost_release(job);
			*slot = NULL;
			return -1;
		}
		return 0;
	}
	if (job && strcmp(path, job->path))
	{
		thumbhost_release(job);
		*slot = job = NULL;
		result = -1;
	}
	pthread_mutex_lock(&lock);
	if (!job && (job = calloc(1, sizeof(*job) + strlen(path) + 1)))
	{
		strcpy(job->path, path);
		job->queued = 1;
		job->lister = lister;
		job->source = source;
		job->next = jobs;
		jobs = *slot = job;
	}
	if (job)
	{
		if (!same_source(&job->source, &source))
		{
			job->source = source;
			queue_job(job);
		}
		if (job->changed)
		{
			result = job->valid && snprintf(out, capacity, "%s", job->image) < capacity ? 1 : -1;
			job->changed = 0;
		}
	}
	pthread_mutex_unlock(&lock);
	return result;
}

int thumbhost_changed(struct DesktopThumbnail *job)
{
	int changed;
	if (!job)
		return 0;
	pthread_mutex_lock(&lock);
	changed = job->changed;
	pthread_mutex_unlock(&lock);
	return changed;
}

void thumbhost_release(struct DesktopThumbnail *job)
{
	struct DesktopThumbnail **link;
	if (!job)
		return;
	pthread_mutex_lock(&lock);
	for (link = &jobs; *link && *link != job; link = &(*link)->next)
		;
	if (*link)
		*link = job->next;
	if (active == job)
	{
		active = NULL;
		kill(-child, SIGKILL);
	}
	if (job->image)
		unlink(job->image);
	free(job->image);
	free(job);
	pthread_mutex_unlock(&lock);
}

void thumbhost_invalidate(void)
{
	pthread_mutex_lock(&lock);
	for (struct DesktopThumbnail *job = jobs; job; job = job->next)
		job->queued = 1;
	pthread_mutex_unlock(&lock);
}

void thumbhost_reapply(struct DesktopThumbnail *job)
{
	pthread_mutex_lock(&lock);
	if (job && job->valid)
		job->changed = 1;
	pthread_mutex_unlock(&lock);
}

static void discard_pending(void)
{
	if (pending)
	{
		unlink(pending);
		free(pending);
		pending = NULL;
	}
}

static void start_job(struct DesktopThumbnail *job)
{
	job->queued = 0;
	pending = icon_temp_create(cache, "preview");
	if (!pending)
		return;
	char *argv[] = {helper, job->lister ? "--lister-thumbnail" : "--thumbnail", "48", pending, job->path, NULL};
	char **env = hostenv_environ();
	if (env)
	{
		posix_spawnattr_t attr;
		posix_spawnattr_init(&attr);
		posix_spawnattr_setpgroup(&attr, 0);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
		pid_t pid;
		if (posix_spawn(&pid, helper, NULL, &attr, argv, env) == 0)
		{
			child = pid;
			active = job;
			clock_gettime(CLOCK_MONOTONIC, &deadline);
			deadline.tv_sec += 30;
		}
		posix_spawnattr_destroy(&attr);
		hostenv_free(env);
	}
	if (!child)
		discard_pending();
}

/* One complete PNG per desktop object. Readers can finish opening its
   current pathname while a replacement is generated in a separate file. */
static void finish_job(int success)
{
	if (active && !active->queued)
	{
		if (success && !active->image)
		{
			active->image = pending;
			pending = NULL;
		}
		else if (success)
			success = rename(pending, active->image) == 0;
		if (success || active->valid)
			active->changed = 1;
		active->valid = success;
	}
	discard_pending();
	active = NULL;
	child = 0;
}

int thumbhost_poll(int *redraw)
{
	static time_t last_redraw;
	struct timespec now;
	struct DesktopThumbnail *next = NULL;
	int timeout = 2000, status;
	*redraw = 0;
	pthread_mutex_lock(&lock);
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (child)
	{
		pid_t done = waitpid(child, &status, WNOHANG);
		/* External thumbnailers may never return. Retire this process
		   group so later files still receive their previews. */
		if (!done && deadline.tv_sec &&
			(now.tv_sec > deadline.tv_sec || (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec)))
		{
			kill(-child, SIGKILL);
			deadline.tv_sec = 0;
		}
		if (done == child || (done == -1 && errno == ECHILD))
		{
			finish_job(done == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
		}
	}
	for (struct DesktopThumbnail *job = jobs; job; job = job->next)
	{
		if (!next && job->queued)
			next = job;
		if (job->changed && now.tv_sec != last_redraw)
			*redraw |= job->lister ? THUMB_REDRAW_LISTER : THUMB_REDRAW_DESKTOP;
	}
	if (*redraw)
		last_redraw = now.tv_sec;
	if (!child && next && helper[0] && cache[0])
	{
		start_job(next);
		timeout = 50;
	}
	if (child)
		timeout = 50;
	pthread_mutex_unlock(&lock);
	return timeout;
}

void thumbhost_stop(void)
{
	pthread_mutex_lock(&lock);
	helper[0] = 0;
	if (child)
	{
		kill(-child, SIGKILL);
		while (waitpid(child, NULL, 0) < 0 && errno == EINTR)
			;
		discard_pending();
		child = 0;
		active = NULL;
	}
	pthread_mutex_unlock(&lock);
}
