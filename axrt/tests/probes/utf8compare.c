/* AxRT text is UTF-8: Stricmp() and Strnicmp() fold the case of Unicode
   characters, ToLower() and ToUpper() change ASCII letters only, and in DOS
   patterns ? and a set match one character, a complete UTF-8 sequence or a
   byte that belongs to none. A byte outside UTF-8 is no letter. A character
   whose lower case takes other bytes is not folded, so emul-handler, which
   looks up a name without case and copies the one it finds in its place,
   finds only names of the same length. locale.library stays open, as in
   DOpus, so the functions are the ones programs get. */
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <dos/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct compare_case
{
	const char *a, *b;
	LONG length;  // Strnicmp() bytes; -1 for Stricmp()
	int sign;	  // of the result
};

struct pattern_case
{
	const char *pattern, *text;
	BOOL nocase;
	BOOL match;
};

static const struct compare_case compares[] = {
	{"ĄĘÓŁ", "ąęół", -1, 0},
	{"Zażółć", "ZAŻÓŁĆ", -1, 0},
	{"a", "ą", -1, -1},
	{"ą", "b", -1, 1},
	{"Łx", "ła", 2, 0},
	{"Łx", "ła", 3, 1},
	{"\xb3", "\xb3", -1, 0},
	{"\xb3", "\xa3", -1, 1},	   // Latin-2 ł and Ł are bytes, not letters
	{"\xb3", "ł", -1, 1},		   // a byte outside UTF-8 sorts after characters
	{"\xe2\x84\xaa", "k", -1, 1},  // the Kelvin sign, 3 bytes, is not k
	{"\xe1\xba\x9e", "ß", -1, 1},  // capital sharp s, 3 bytes, is not ß
};

static const struct pattern_case patterns[] = {
	{"?ł", "Ał", TRUE, TRUE},
	{"?", "ą", FALSE, TRUE},
	{"??", "ą", FALSE, FALSE},
	{"[ąę]x", "ęx", FALSE, TRUE},
	{"[ąę]x", "ax", FALSE, FALSE},
	{"[ą]", "Ą", TRUE, TRUE},
	{"[ą]", "Ą", FALSE, FALSE},
	{"[a-z]", "ż", FALSE, FALSE},
	// Without case ASCII compares in upper case, as in AmigaDOS: x is X,
	// between A and _, and _ is past Z
	{"[A-_]", "x", TRUE, TRUE},
	{"[0-z]", "_", TRUE, FALSE},
	{"[ą-ż]", "ł", FALSE, TRUE},
	{"[ą-]", "ż", FALSE, TRUE},
	{"[~ą]", "ę", FALSE, TRUE},
	{"[~ą]", "ą", FALSE, FALSE},
	{"[~ą]", "", FALSE, FALSE},
	{"#ąb", "ąąb", FALSE, TRUE},
	{"#?ł#?", "PRZYKŁAD", TRUE, TRUE},
	{"Zażółć", "zażółć", FALSE, FALSE},
	{"Zażółć", "zażółć", TRUE, TRUE},
	{"~(ą)", "ę", FALSE, TRUE},
	{"~(ą)", "ą", FALSE, FALSE},
	{"(ą|ę)", "ę", FALSE, TRUE},
	{"?", "\xb3", FALSE, TRUE},
	{"a\xb3"
	 "b",
	 "a\xb3"
	 "b",
	 FALSE,
	 TRUE},
	{"a\xb3"
	 "b",
	 "a\xc5\x82"
	 "b",
	 TRUE,
	 FALSE},
	{"[\xb3\xf0]", "\xf0", FALSE, TRUE},
	{"#?.txt", "\xff.txt", TRUE, TRUE},
};

static int sign(LONG value)
{
	return value < 0 ? -1 : value > 0;
}

static int check_compares(void)
{
	int ok = 1;
	unsigned i;

	for (i = 0; i < sizeof(compares) / sizeof(compares[0]); ++i)
	{
		const struct compare_case *c = &compares[i];
		LONG result = c->length < 0 ? Stricmp((CONST_STRPTR)c->a, (CONST_STRPTR)c->b)
									: Strnicmp((CONST_STRPTR)c->a, (CONST_STRPTR)c->b, c->length);

		if (sign(result) != c->sign)
		{
			printf("FAIL compare %u: %ld, want sign %d\n", i, (long)result, c->sign);
			ok = 0;
		}
	}
	return ok;
}

// 1 or 0 as the text matches, -1 when the pattern does not parse
static int match(const char *pattern, const char *text, BOOL nocase)
{
	LONG size = 2 * strlen(pattern) + 2;
	STRPTR compiled = malloc(size);
	int result = -1;

	if (!compiled)
		return -1;
	if ((nocase ? ParsePatternNoCase((CONST_STRPTR)pattern, compiled, size)
				: ParsePattern((CONST_STRPTR)pattern, compiled, size)) >= 0)
		result = nocase ? MatchPatternNoCase(compiled, (STRPTR)text) != 0 : MatchPattern(compiled, (STRPTR)text) != 0;
	free(compiled);
	return result;
}

static int check_patterns(void)
{
	int ok = 1;
	unsigned i;

	for (i = 0; i < sizeof(patterns) / sizeof(patterns[0]); ++i)
	{
		const struct pattern_case *p = &patterns[i];
		int result = match(p->pattern, p->text, p->nocase);

		if (result != p->match)
		{
			printf("FAIL pattern %u: %d, want %d\n", i, result, p->match);
			ok = 0;
		}
	}
	return ok;
}

// A full buffer is an error, also inside a sequence; a byte outside UTF-8
// takes two bytes of it
static int check_pattern_buffer(void)
{
	UBYTE compiled[8];
	LONG fits = ParsePattern((CONST_STRPTR) "\xb3\xb3\xb3", compiled, 7);
	LONG cut = ParsePattern((CONST_STRPTR) "\xb3\xb3\xb3", compiled, 6);
	LONG error = IoErr();
	LONG split = ParsePattern((CONST_STRPTR) "aaż", compiled, 3);

	printf("pattern buffer: 7 bytes %ld, 6 bytes %ld (IoErr %ld), a sequence past the end %ld\n",
		   (long)fits,
		   (long)cut,
		   (long)error,
		   (long)split);
	return fits == 0 && cut == -1 && error == ERROR_BUFFER_OVERFLOW && split == -1;
}

static int check_letters(void)
{
	unsigned c;

	for (c = 0x80; c < 0x100; ++c)
		if (ToLower(c) != c || ToUpper(c) != c)
		{
			printf("FAIL ToLower/ToUpper change byte 0x%02x\n", c);
			return 0;
		}
	return ToLower('A') == 'a' && ToUpper('z') == 'Z';
}

// 1 when path locks
static int locks(const char *dir, const char *name)
{
	char path[512];
	BPTR lock;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(lock = Lock((CONST_STRPTR)path, ACCESS_READ)))
		return 0;
	UnLock(lock);
	return 1;
}

static int make_file(const char *dir, const char *name)
{
	char path[512];
	BPTR fh;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(fh = Open((CONST_STRPTR)path, MODE_NEWFILE)))
		return 0;
	Close(fh);
	return 1;
}

static void remove_file(const char *dir, const char *name)
{
	char path[512];

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	DeleteFile((CONST_STRPTR)path);
}

static int check_lookup(void)
{
	const char *dir = getenv("META_DIR");
	int folded, kelvin, sharp;

	if (!dir || !make_file(dir, "utf8probe-zażółć") || !make_file(dir, "utf8probe-\xe2\x84\xaa") ||
		!make_file(dir, "utf8probe-ß"))
	{
		printf("setup failed: no files in META_DIR\n");
		return 0;
	}
	folded = locks(dir, "UTF8PROBE-ZAŻÓŁĆ");
	kelvin = locks(dir, "utf8probe-k");
	sharp = locks(dir, "utf8probe-\xe1\xba\x9e");
	printf("lookup without case: ZAŻÓŁĆ %d, k for the Kelvin sign %d, ẞ for ß %d\n", folded, kelvin, sharp);
	remove_file(dir, "utf8probe-zażółć");
	remove_file(dir, "utf8probe-\xe2\x84\xaa");
	remove_file(dir, "utf8probe-ß");
	return folded && !kelvin && !sharp;
}

int main(void)
{
	struct Library *LocaleBase = OpenLibrary((CONST_STRPTR) "locale.library", 0);
	int ok = check_compares();

	ok &= check_patterns();
	ok &= check_pattern_buffer();
	ok &= check_letters();
	ok &= check_lookup();
	if (LocaleBase)
		CloseLibrary(LocaleBase);
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
