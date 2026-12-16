/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_UPDATE_HOST_H
#define DOPUS_LINUX_UPDATE_HOST_H

/*
 * The check for a new version of Linux Opus, without the network: versions,
 * the releases of the list GitHub gives, the file of its state and when to
 * ask next (Library/linux_dialog_update.c asks). Host C, without GLib.
 */

#include <stddef.h>

#define UPDATE_TAG_PREFIX "linux-opus-v"
#define UPDATE_PAGE_PREFIX "https://github.com/"
#define UPDATE_VERSION_SIZE 32
#define UPDATE_PAGE_SIZE 512
#define UPDATE_ETAG_SIZE 256

#define UPDATE_START_DELAY 60 /* s from the start of DOpus to the first check */
#define UPDATE_SPACING 3600	  /* s at least between two checks, also over restarts */
#define UPDATE_INTERVAL 86400 /* s between two checks */
#define UPDATE_RETRY 3600	  /* s after a check without an answer */

/**
 * Compares two versions of digits and dots ("0.22", "1.3.2"); a missing part
 * counts as 0, so "0.22" and "0.22.0" are the same. A version may end in
 * "+" and a suffix of a local build ("0.22+local.1"), which does not count.
 * @return 1 when a is newer than b, -1 when older, 0 when the same; 0 too
 *         when either is no version.
 */
int updatehost_compare(const char *a, const char *b);

/**
 * The version in the tag of a release of Linux Opus.
 * @return the part after "linux-opus-v" when it is digits and dots only
 *         ("0.23"), else NULL (other tags, "linux-opus-v0.23-rc1").
 */
const char *updatehost_tag_version(const char *tag);

/**
 * @return 1 when release is newer than the running version, else 0 (also
 *         when either is no version).
 */
int updatehost_newer(const char *release, const char *running);

/**
 * A page that may open in the browser: on github.com, printable ASCII
 * without spaces, shorter than UPDATE_PAGE_SIZE.
 */
int updatehost_page_ok(const char *page);

struct UpdateRelease
{
	char version[UPDATE_VERSION_SIZE]; /* "" while there is none */
	char page[UPDATE_PAGE_SIZE];
};

/**
 * One release of the list GitHub gives: best keeps the newest release of
 * Linux Opus so far that is no draft and no prerelease and has a page that
 * updatehost_page_ok() takes. tag and page may be NULL (then it is not
 * taken).
 * @return 1 when best now holds this release.
 */
int updatehost_consider(struct UpdateRelease *best, const char *tag, int draft, int prerelease, const char *page);

/* The state of the check in DOpus5:System/update-check */
struct UpdateState
{
	long long checked;					/* last answer or failure, s since 1970; 0 never */
	char etag[UPDATE_ETAG_SIZE];		/* of the last list, "" without */
	struct UpdateRelease latest;		/* the newest release of the last list */
	char notified[UPDATE_VERSION_SIZE]; /* the version the bubble showed last */
};

/**
 * Reads the text of the file ("checked", "etag", "latest" and "notified"
 * lines); a line it does not know or whose value is not valid leaves its
 * part of state empty. text need not end in a 0.
 */
void updatehost_state_parse(const char *text, size_t length, struct UpdateState *state);

/**
 * The text of the file for state, with the parts that are valid.
 * @return its length, or -1 when it does not fit in size (with the 0).
 */
int updatehost_state_format(const struct UpdateState *state, char *out, size_t size);

/**
 * An ETag from an answer that the file can keep (printable ASCII, shorter
 * than UPDATE_ETAG_SIZE).
 */
int updatehost_etag_ok(const char *etag);

/**
 * Seconds from the start (or from turning the check on) to the first check:
 * start_delay, or more while the last check (checked, 0 for none) was less
 * than UPDATE_SPACING ago. A checked time in the future counts as none.
 */
long updatehost_first_delay(long long now, long long checked, long start_delay);

/**
 * Seconds to the next check after an answer with that HTTP status (0
 * without an answer): a day after 200 and 304 and after an error of the
 * request, an hour after no answer and errors of the server; after 403 and
 * 429 (the limit of GitHub) the time of Retry-After (seconds) or of
 * X-RateLimit-Reset (s since 1970), at least an hour and at most a day.
 * retry_after and rate_reset may be NULL.
 */
long updatehost_next_delay(unsigned int status, const char *retry_after, const char *rate_reset, long long now);

#endif
