/*

Directory Opus 5
AxRT (Linux) port: the check for a new version, without the network

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#include "linux_update_host.h"
#include <stdio.h>
#include <string.h>

#define VERSION_PARTS 8
#define VERSION_DIGITS 9 /* per part, so a part fits an unsigned long */
#define STATE_LINE 1024

/* The parts of a version of digits and dots; with local, it may end in "+"
   and anything. Returns the number of parts, 0 for no version. */
static int version_parts(const char *text, int local, unsigned long parts[VERSION_PARTS])
{
	const char *p = text;
	int count = 0;

	if (!p)
		return 0;
	for (;;)
	{
		unsigned long value = 0;
		int digits = 0;
		while (*p >= '0' && *p <= '9')
		{
			if (++digits > VERSION_DIGITS)
				return 0;
			value = value * 10 + (unsigned long)(*p++ - '0');
		}
		if (!digits || count == VERSION_PARTS)
			return 0;
		parts[count++] = value;
		if (*p == '.')
		{
			++p;
			continue;
		}
		return !*p || (local && *p == '+') ? count : 0;
	}
}

/* A version of a release: digits and dots only, and it fits */
static int release_version_ok(const char *version)
{
	unsigned long parts[VERSION_PARTS];
	return version && strlen(version) < UPDATE_VERSION_SIZE && version_parts(version, 0, parts);
}

int updatehost_compare(const char *a, const char *b)
{
	unsigned long pa[VERSION_PARTS], pb[VERSION_PARTS];
	int na = version_parts(a, 1, pa), nb = version_parts(b, 1, pb);

	if (!na || !nb)
		return 0;
	for (int i = 0; i < VERSION_PARTS && (i < na || i < nb); ++i)
	{
		unsigned long va = i < na ? pa[i] : 0, vb = i < nb ? pb[i] : 0;
		if (va != vb)
			return va > vb ? 1 : -1;
	}
	return 0;
}

const char *updatehost_tag_version(const char *tag)
{
	const size_t prefix = sizeof(UPDATE_TAG_PREFIX) - 1;

	if (!tag || strncmp(tag, UPDATE_TAG_PREFIX, prefix) || !release_version_ok(tag + prefix))
		return NULL;
	return tag + prefix;
}

int updatehost_newer(const char *release, const char *running)
{
	return updatehost_compare(release, running) > 0;
}

/* Printable ASCII without spaces, 1 to size - 1 characters */
static int printable(const char *text, size_t size)
{
	size_t n = 0;

	if (!text)
		return 0;
	for (; text[n]; ++n)
		if (n + 1 >= size || (unsigned char)text[n] < 0x21 || (unsigned char)text[n] > 0x7e)
			return 0;
	return n > 0;
}

int updatehost_page_ok(const char *page)
{
	const size_t prefix = sizeof(UPDATE_PAGE_PREFIX) - 1;
	return printable(page, UPDATE_PAGE_SIZE) && !strncmp(page, UPDATE_PAGE_PREFIX, prefix) && page[prefix];
}

int updatehost_etag_ok(const char *etag)
{
	return printable(etag, UPDATE_ETAG_SIZE);
}

int updatehost_consider(struct UpdateRelease *best, const char *tag, int draft, int prerelease, const char *page)
{
	const char *version;

	if (draft || prerelease || !(version = updatehost_tag_version(tag)) || !updatehost_page_ok(page))
		return 0;
	if (best->version[0] && updatehost_compare(version, best->version) <= 0)
		return 0;
	strcpy(best->version, version);
	strcpy(best->page, page);
	return 1;
}

/* A whole number of 1 to 18 digits */
static int number(const char *text, long long *value)
{
	long long n = 0;
	int digits = 0;

	if (!text)
		return 0;
	for (; *text >= '0' && *text <= '9'; ++text)
	{
		if (++digits > 18)
			return 0;
		n = n * 10 + (*text - '0');
	}
	if (!digits || *text)
		return 0;
	*value = n;
	return 1;
}

static void state_line(char *line, struct UpdateState *state)
{
	char *value = strchr(line, ' ');
	char *page;

	if (!value)
		return;
	*value++ = 0;
	if (!strcmp(line, "checked"))
	{
		if (!number(value, &state->checked))
			state->checked = 0;
	}
	else if (!strcmp(line, "etag"))
	{
		if (updatehost_etag_ok(value))
			strcpy(state->etag, value);
	}
	else if (!strcmp(line, "latest"))
	{
		if ((page = strchr(value, ' ')))
		{
			*page++ = 0;
			if (release_version_ok(value) && updatehost_page_ok(page))
			{
				strcpy(state->latest.version, value);
				strcpy(state->latest.page, page);
			}
		}
	}
	else if (!strcmp(line, "notified"))
	{
		if (release_version_ok(value))
			strcpy(state->notified, value);
	}
}

void updatehost_state_parse(const char *text, size_t length, struct UpdateState *state)
{
	char line[STATE_LINE];
	size_t start = 0;

	memset(state, 0, sizeof(*state));
	while (text && start < length)
	{
		const char *end = memchr(text + start, '\n', length - start);
		size_t size = end ? (size_t)(end - text) - start : length - start;
		if (size < sizeof(line) && !memchr(text + start, 0, size))
		{
			memcpy(line, text + start, size);
			line[size] = 0;
			state_line(line, state);
		}
		start += size + 1;
	}
}

int updatehost_state_format(const struct UpdateState *state, char *out, size_t size)
{
	size_t used = 0;
	int n;

	if (!size)
		return -1;
	out[0] = 0;
#define STATE_PRINT(...)                                    \
	do                                                      \
	{                                                       \
		n = snprintf(out + used, size - used, __VA_ARGS__); \
		if (n < 0 || (size_t)n >= size - used)              \
			return -1;                                      \
		used += (size_t)n;                                  \
	} while (0)
	if (state->checked > 0)
		STATE_PRINT("checked %lld\n", state->checked);
	if (updatehost_etag_ok(state->etag))
		STATE_PRINT("etag %s\n", state->etag);
	if (release_version_ok(state->latest.version) && updatehost_page_ok(state->latest.page))
		STATE_PRINT("latest %s %s\n", state->latest.version, state->latest.page);
	if (release_version_ok(state->notified))
		STATE_PRINT("notified %s\n", state->notified);
#undef STATE_PRINT
	return (int)used;
}

long updatehost_first_delay(long long now, long long checked, long start_delay)
{
	long long elapsed = now - checked;

	if (start_delay < 0)
		start_delay = 0;
	if (checked <= 0 || elapsed < 0 || elapsed >= UPDATE_SPACING)
		return start_delay;
	return UPDATE_SPACING - elapsed > start_delay ? (long)(UPDATE_SPACING - elapsed) : start_delay;
}

long updatehost_next_delay(unsigned int status, const char *retry_after, const char *rate_reset, long long now)
{
	long long value, wait;

	if (status == 200 || status == 304)
		return UPDATE_INTERVAL;
	if (status == 403 || status == 429)
	{
		if (number(retry_after, &value))
			wait = value;
		else if (number(rate_reset, &value))
			wait = value - now;
		else
			return UPDATE_RETRY;
		return wait < UPDATE_RETRY ? UPDATE_RETRY : wait > UPDATE_INTERVAL ? UPDATE_INTERVAL : (long)wait;
	}
	return status >= 400 && status < 500 ? UPDATE_INTERVAL : UPDATE_RETRY;
}
