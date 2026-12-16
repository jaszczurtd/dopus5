/* update-host: checks Library/linux_update_host.c, a host program. The
   check for a new version compares versions by number ("0.9" is older than
   "0.10", "+local..." of a test build does not count), takes from the list
   of GitHub only releases of Linux Opus that are no draft or prerelease and
   have a page on github.com, keeps its state in a file of lines and asks
   GitHub at the start, a day later, an hour after no answer, and after the
   limit of GitHub when it allows. Prints "result: PASS" when every check
   passes. */
#include <stdio.h>
#include <string.h>
#include "linux_update_host.h"

static int failed;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

static void compare(const char *a, const char *b, int expected)
{
	char what[200];
	int got = updatehost_compare(a, b);
	snprintf(what, sizeof(what), "compare [%s] [%s] is %d (%d)", a ? a : "(null)", b ? b : "(null)", expected, got);
	check(got == expected, what);
}

static void tag(const char *text, const char *expected)
{
	char what[300];
	const char *got = updatehost_tag_version(text);
	snprintf(what,
			 sizeof(what),
			 "tag [%s] gives [%s] ([%s])",
			 text ? text : "(null)",
			 expected ? expected : "(none)",
			 got ? got : "(none)");
	check(expected ? got && !strcmp(got, expected) : !got, what);
}

static void page(const char *text, int expected)
{
	char what[700];
	snprintf(what, sizeof(what), "page [%.600s] %s", text ? text : "(null)", expected ? "opens" : "does not open");
	check(updatehost_page_ok(text) == expected, what);
}

#define PAGE(v) "https://github.com/jaszczurtd/dopus5/releases/tag/linux-opus-v" v

static void releases(void)
{
	struct UpdateRelease best = {"", ""};

	check(updatehost_consider(&best, "linux-opus-v0.22", 0, 0, PAGE("0.22")) && !strcmp(best.version, "0.22") &&
			  !strcmp(best.page, PAGE("0.22")),
		  "the first release of Linux Opus is the newest so far");
	check(!updatehost_consider(&best, "linux-opus-v0.30", 1, 0, PAGE("0.30")) && !strcmp(best.version, "0.22"),
		  "a draft does not count");
	check(!updatehost_consider(&best, "linux-opus-v0.31", 0, 1, PAGE("0.31")) && !strcmp(best.version, "0.22"),
		  "a prerelease does not count");
	check(!updatehost_consider(&best, "v0.32", 0, 0, PAGE("0.32")) && !strcmp(best.version, "0.22"),
		  "a tag of another release does not count");
	check(!updatehost_consider(&best, "linux-opus-v0.33", 0, 0, "https://example.com/linux-opus-v0.33") &&
			  !strcmp(best.version, "0.22"),
		  "a release with a page outside github.com does not count");
	check(!updatehost_consider(&best, "linux-opus-v0.34", 0, 0, NULL) &&
			  !updatehost_consider(&best, NULL, 0, 0, PAGE("0.34")) && !strcmp(best.version, "0.22"),
		  "a release without a tag or a page does not count");
	check(!updatehost_consider(&best, "linux-opus-v0.21", 0, 0, PAGE("0.21")) && !strcmp(best.version, "0.22"),
		  "an older release later in the list does not replace a newer one");
	check(!updatehost_consider(&best, "linux-opus-v0.22.0", 0, 0, PAGE("0.22.0")) && !strcmp(best.page, PAGE("0.22")),
		  "the same version does not replace the first one");
	check(updatehost_consider(&best, "linux-opus-v0.100", 0, 0, PAGE("0.100")) && !strcmp(best.version, "0.100") &&
			  !strcmp(best.page, PAGE("0.100")),
		  "a newer release replaces it (0.100 after 0.22)");
}

static void state_file(void)
{
	static const char text[] = "checked 1765900000\n"
							   "etag W/\"0123abcd\"\n"
							   "latest 0.23 " PAGE("0.23") "\n"
							   "notified 0.23\n";
	struct UpdateState state, again;
	char out[2048], what[200];
	int n;

	updatehost_state_parse(text, sizeof(text) - 1, &state);
	check(state.checked == 1765900000LL && !strcmp(state.etag, "W/\"0123abcd\"") &&
			  !strcmp(state.latest.version, "0.23") && !strcmp(state.latest.page, PAGE("0.23")) &&
			  !strcmp(state.notified, "0.23"),
		  "the state file gives the time, the ETag, the latest release and the version of the bubble");
	n = updatehost_state_format(&state, out, sizeof(out));
	check(n == (int)sizeof(text) - 1 && !strcmp(out, text), "the state writes back as it was read");
	snprintf(
		what, sizeof(what), "a buffer one byte short gives -1 (%d)", updatehost_state_format(&state, out, (size_t)n));
	check(updatehost_state_format(&state, out, (size_t)n) == -1, what);
	check(updatehost_state_format(&state, out, (size_t)n + 1) == n, "the text and its 0 fit exactly");

	// No newline at the end; a 0 inside a line, too long a line and values
	// that are not valid leave their parts empty
	static const char bad[] = "checked 12x\n"
							  "etag has space\n"
							  "latest 0.23-rc1 " PAGE("0.23") "\n"
							  "notified 0.24";
	updatehost_state_parse(bad, sizeof(bad) - 1, &state);
	check(state.checked == 0 && !state.etag[0] && !state.latest.version[0] && !strcmp(state.notified, "0.24"),
		  "values that are not valid stay empty, the last line needs no newline");
	static const char zero[] = "notified 0.25\0x\nlatest 0.26 https://example.com/x\nchecked 5\n";
	updatehost_state_parse(zero, sizeof(zero) - 1, &state);
	check(!state.notified[0] && !state.latest.version[0] && state.checked == 5,
		  "a line with a 0 in it and a page outside github.com are left out");
	char longline[1500];
	memset(longline, 'a', sizeof(longline));
	memcpy(longline, "etag ", 5);
	memcpy(longline + sizeof(longline) - 12, "\nchecked 7\n", 11);
	updatehost_state_parse(longline, sizeof(longline) - 1, &state);
	check(!state.etag[0] && state.checked == 7, "a line longer than the buffer is left out, the next one read");
	updatehost_state_parse(NULL, 0, &state);
	check(!state.checked && !state.notified[0], "no file: an empty state");
	memset(&again, 0, sizeof(again));
	check(updatehost_state_format(&again, out, sizeof(out)) == 0 && !out[0], "an empty state writes an empty file");
	check(updatehost_state_format(&again, out, 0) == -1, "no buffer gives -1");
}

static void delays(void)
{
	const long long now = 1765900000LL;
	char what[200];

	check(updatehost_first_delay(now, 0, 60) == 60, "never checked: the first check a minute after the start");
	check(updatehost_first_delay(now, now - UPDATE_SPACING, 60) == 60, "checked an hour ago: a minute after the start");
	check(updatehost_first_delay(now, now - 600, 60) == UPDATE_SPACING - 600,
		  "checked 10 minutes ago: an hour after that check");
	check(updatehost_first_delay(now, now - UPDATE_SPACING + 10, 60) == 60, "checked 59 min 50 s ago: still a minute");
	check(updatehost_first_delay(now, now + 5000, 60) == 60, "a check in the future (clock set back) counts as none");
	check(updatehost_first_delay(now, 0, -5) == 0, "a negative delay is none");

	check(updatehost_next_delay(200, NULL, NULL, now) == UPDATE_INTERVAL, "after a list: a day");
	check(updatehost_next_delay(304, NULL, NULL, now) == UPDATE_INTERVAL, "after Not Modified: a day");
	check(updatehost_next_delay(0, NULL, NULL, now) == UPDATE_RETRY, "without an answer: an hour");
	check(updatehost_next_delay(503, "60", NULL, now) == UPDATE_RETRY, "an error of the server: an hour");
	check(updatehost_next_delay(404, NULL, NULL, now) == UPDATE_INTERVAL, "an error of the request: a day");
	check(updatehost_next_delay(429, "7200", NULL, now) == 7200, "429 with Retry-After of two hours: two hours");
	check(updatehost_next_delay(403, NULL, "1765907200", now) == 7200, "403 with the reset in two hours: two hours");
	check(updatehost_next_delay(403, "60", NULL, now) == UPDATE_RETRY, "a Retry-After shorter than an hour: an hour");
	check(updatehost_next_delay(429, "999999", NULL, now) == UPDATE_INTERVAL, "a Retry-After over a day: a day");
	check(updatehost_next_delay(403, NULL, "1765800000", now) == UPDATE_RETRY, "a reset in the past: an hour");
	snprintf(what,
			 sizeof(what),
			 "a Retry-After that is no number: an hour (%ld)",
			 updatehost_next_delay(429, "Wed, 21 Oct 2026 07:28:00 GMT", NULL, now));
	check(updatehost_next_delay(429, "Wed, 21 Oct 2026 07:28:00 GMT", NULL, now) == UPDATE_RETRY, what);
}

int main(void)
{
	compare("0.23", "0.22", 1);
	compare("0.22", "0.23", -1);
	compare("0.22", "0.22", 0);
	compare("0.10", "0.9", 1);
	compare("1.0", "0.99", 1);
	compare("0.22", "0.22.0", 0);
	compare("0.22.1", "0.22", 1);
	compare("0.22+local.202612161859", "0.22", 0);
	compare("0.23", "0.22+local.202612161859", 1);
	compare("0.22", "0.22+", 0);
	compare("0.22-1", "0.21", 0);
	compare("0.22", "", 0);
	compare(NULL, "0.22", 0);
	compare("0..22", "0.21", 0);
	compare(".22", "0.21", 0);
	compare("0.22.", "0.21", 0);
	compare("1234567890.0", "0.1", 0);
	compare("999999999.0", "0.1", 1);
	compare("1.2.3.4.5.6.7.8", "1.2.3.4.5.6.7.7", 1);
	compare("1.2.3.4.5.6.7.8.9", "0.1", 0);
	tag("linux-opus-v0.23", "0.23");
	tag("linux-opus-v0.23.1", "0.23.1");
	tag("linux-opus-v0.23-rc1", NULL);
	tag("linux-opus-v0.23+local", NULL);
	tag("linux-opus-v", NULL);
	tag("Linux-opus-v0.23", NULL);
	tag("v0.23", NULL);
	tag("linux-opus-v0.1.2.3.4.5.6.7.8.9.10.11.12", NULL);
	tag(NULL, NULL);
	check(updatehost_newer("0.23", "0.22") && !updatehost_newer("0.22", "0.22") && !updatehost_newer("0.21", "0.22") &&
			  !updatehost_newer("0.23", "unknown"),
		  "newer only when the release is newer than a valid running version");
	page(PAGE("0.23"), 1);
	page("https://github.com/", 0);
	page("http://github.com/jaszczurtd/dopus5", 0);
	page("https://github.com.example.org/x", 0);
	page("https://github.com/a b", 0);
	page("https://github.com/a\tb", 0);
	page(NULL, 0);
	{
		char long_page[UPDATE_PAGE_SIZE + 1];
		memset(long_page, 'a', sizeof(long_page) - 1);
		long_page[sizeof(long_page) - 1] = 0;
		memcpy(long_page, UPDATE_PAGE_PREFIX, sizeof(UPDATE_PAGE_PREFIX) - 1);
		long_page[UPDATE_PAGE_SIZE - 1] = 0;
		page(long_page, 1);
		long_page[UPDATE_PAGE_SIZE - 1] = 'a';
		page(long_page, 0);
	}
	check(updatehost_etag_ok("\"abc\"") && updatehost_etag_ok("W/\"abc\"") && !updatehost_etag_ok("") &&
			  !updatehost_etag_ok(NULL) && !updatehost_etag_ok("a b") && !updatehost_etag_ok("a\x7f"),
		  "an ETag is printable ASCII without spaces");
	releases();
	state_file();
	delays();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
