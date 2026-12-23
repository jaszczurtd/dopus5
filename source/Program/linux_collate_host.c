/* Directory Opus 5, AxRT (Linux) port. */
#define _GNU_SOURCE
#include "linux_collate_host.h"
#include "../Library/linux_host_env.h"

#include <locale.h>
#include <pthread.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#define COLLATE_CHARS 256

static locale_t collate_locale, utf8_locale;
static pthread_once_t collate_once = PTHREAD_ONCE_INIT;

static void init_collate(void)
{
	const char *name = hostenv_locale("LC_COLLATE");

	utf8_locale = newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0);
	collate_locale = name ? newlocale(LC_COLLATE_MASK, name, (locale_t)0) : (locale_t)0;
	if (!collate_locale)
		collate_locale = newlocale(LC_COLLATE_MASK, "C.UTF-8", (locale_t)0);
}

/* The characters of text in lower case; the thread's locale decodes UTF-8 */
static void lower_chars(const char *text, wchar_t *out)
{
	mbstate_t state;
	size_t n = 0, bytes;
	wchar_t c;

	memset(&state, 0, sizeof(state));
	while (*text && n < COLLATE_CHARS - 1)
	{
		bytes = mbrtowc(&c, text, 4, &state);
		if (bytes == (size_t)-1 || bytes == (size_t)-2)
		{
			c = 0xfffd;
			bytes = 1;
			memset(&state, 0, sizeof(state));
		}
		out[n++] = towlower_l(c, utf8_locale);
		text += bytes;
	}
	out[n] = 0;
}

int linux_collate_names(const char *a, const char *b)
{
	wchar_t wide_a[COLLATE_CHARS], wide_b[COLLATE_CHARS];
	locale_t thread_locale;

	pthread_once(&collate_once, init_collate);
	if (!utf8_locale || !collate_locale)
		return strcmp(a, b);
	thread_locale = uselocale(utf8_locale);
	lower_chars(a, wide_a);
	lower_chars(b, wide_b);
	uselocale(thread_locale);
	return wcscoll_l(wide_a, wide_b, collate_locale);
}
