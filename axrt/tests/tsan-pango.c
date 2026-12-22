/* Teach TSan about Pango's shared shaping buffer. Pango acquires its
 * process-wide cache with g_mutex_trylock and creates a private buffer
 * on contention. GLib's Linux futex operations are invisible to TSan.
 * Only pair successful trylocks from Pango with their actual unlock. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <glib.h>
#include <sanitizer/tsan_interface.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static gboolean (*trylock_impl)(GMutex *);
static void (*unlock_impl)(GMutex *);
static _Thread_local GMutex *held;

static pthread_once_t init = PTHREAD_ONCE_INIT;

static void resolve_glib(void)
{
	trylock_impl = dlsym(RTLD_NEXT, "g_mutex_trylock");
	unlock_impl = dlsym(RTLD_NEXT, "g_mutex_unlock");
	if (!trylock_impl || !unlock_impl)
		abort();
}

gboolean g_mutex_trylock(GMutex *mutex)
{
	Dl_info origin;
	pthread_once(&init, resolve_glib);
	gboolean pango = !held && dladdr(__builtin_return_address(0), &origin) && origin.dli_fname &&
					 strstr(origin.dli_fname, "/libpango-1.0.so");
	if (!trylock_impl(mutex))
		return FALSE;
	if (pango)
	{
		held = mutex;
		__tsan_acquire(mutex);
	}
	return TRUE;
}

void g_mutex_unlock(GMutex *mutex)
{
	if (held == mutex)
	{
		__tsan_release(mutex);
		held = NULL;
	}
	pthread_once(&init, resolve_glib);
	unlock_impl(mutex);
}
