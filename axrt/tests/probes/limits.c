/* Limits of the text, memory, list and edit functions of dopus5.library: a
   buffer that is exactly full, sizes of 0, sizes that wrap round, nodes
   without a name, and the edit hook of the string fields with a full field,
   the clipboard, the history and a hidden (secure) text of UTF-8.
   Run from the run directory: DOpus5/Libs/dopus5.library is there. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <intuition/sghooks.h>
#include <libraries/dopus5.h>
#include <libraries/gadtools.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GUARD 0x5a
#define FILE_NAME "T:dopus-limits"

struct Library *DOpusBase;
static int failures;

static void check(int ok, const char *what)
{
	if (!ok)
	{
		printf("FAIL %s\n", what);
		failures++;
	}
}

// A buffer between guard bytes
static struct
{
	char before[16], text[64], after[16];
} area;

static char *fresh(void)
{
	memset(&area, GUARD, sizeof(area));
	return area.text;
}

// The text is want and only its size bytes were written
static void check_text(const char *want, int size, const char *what)
{
	const char *bytes = (const char *)&area;
	int i, inside = 1;

	for (i = 0; i < (int)sizeof(area); i++)
	{
		int at = i - (int)sizeof(area.before);

		if ((at < 0 || at >= size) && bytes[i] != GUARD)
			inside = 0;
	}
	if (!inside || (want && strcmp(area.text, want)))
		printf("%s: \"%.*s\"%s\n", what, (int)sizeof(area.text), area.text, inside ? "" : " (outside the buffer)");
	check(inside && (!want || !strcmp(area.text, want)), what);
}

static void test_strings(void)
{
	char bstr[] = "\006abcdef";

	check(!StrCombine(fresh(), "ab", "cd", 0), "StrCombine of size 0");
	check_text(0, 0, "StrCombine of size 0 writes nothing");
	check(!StrConcat(fresh(), "cd", 0), "StrConcat of size 0");
	check_text(0, 0, "StrConcat of size 0 writes nothing");
	check(!StrCombine(fresh(), "abcd", "efgh", 6), "StrCombine that cuts");
	check_text("abcde", 6, "StrCombine cuts at the size");
	StrCombine(fresh(), "abc", "de", 6);
	check_text("abcde", 6, "StrCombine of a full buffer");
	check(StrCombine(fresh(), "abc", "de", 7), "StrCombine that fits");

	BtoCStr(MKBADDR(0), fresh(), 8);
	check_text("", 1, "BtoCStr without a string");
	BtoCStr((BSTR)bstr, fresh(), 0);
	check_text(0, 0, "BtoCStr of size 0");
	BtoCStr((BSTR)bstr, fresh(), 4);
	check(area.after[0] == GUARD && area.text[3] == 0 && area.text[4] == GUARD, "BtoCStr cuts at the size");
}

static void number(UQUAD value, int size, char sep, const char *want)
{
	char what[64];

	snprintf(what, sizeof(what), "ItoaU64 of %llu in %d bytes", (unsigned long long)value, size);
	ItoaU64(&value, fresh(), size, sep);
	check_text(want, size, what);
}

static void size_text(UQUAD value, int size, const char *want)
{
	char what[64];

	snprintf(what, sizeof(what), "BytesToString64 of %llu in %d bytes", (unsigned long long)value, size);
	BytesToString64(&value, fresh(), size, 1, 0);
	check_text(want, size, what);
}

static void test_numbers(void)
{
	UQUAD value = 5;

	number(0, 4, ',', "0");
	number(123, 4, ',', "123");
	number(123456, 8, ',', "123,456");
	number(123456, 7, 0, "123456");
	number(1234567, 16, ',', "1,234,567");
	number(123456, 3, 0, "56");
	number(123456, 5, ',', "3456");
	number(1, 0, 0, 0);
	number(18446744073709551615ULL, 32, ',', "18,446,744,073,709,551,615");
	size_text(100, 3, "0K");
	size_text(100, 2, "0");
	size_text(4096 * 1024, 5, "4096");
	size_text(4096 * 1024, 6, "4096K");
	size_text((UQUAD)5000 * 1024 * 1024, 5, 0);
	size_text((UQUAD)5000 * 1024 * 1024, 8, 0);
	DivideToString64(fresh(), 1, &value, 0, 0, 0);
	check_text("", 1, "DivideToString64 by 0 in 1 byte");
}

static void test_dates(void)
{
	struct DateStamp stamp;

	check(DateFromStrings("1-Jan-20", "3:15pm", &stamp) && stamp.ds_Minute == 15 * 60 + 15, "a time in the afternoon");
	check(DateFromStrings("1-Jan-20", "12:05am", &stamp) && stamp.ds_Minute == 5, "a time after midnight");
	check(DateFromStrings("1-Jan-20", "03:15:30pm", &stamp) && stamp.ds_Minute == 15 * 60 + 15, "a time with seconds");
	check(!DateFromStrings("1-Jan-20", "3pm", &stamp), "a time of only an hour");
	check(!DateFromStrings("1-Jan-20", "a time that is longer than the buffer for it, 1:23pm", &stamp), "a long time");
}

static void test_files(void)
{
	char text[8] = "";
	APTR file;

	if ((file = OpenBuf(FILE_NAME, MODE_NEWFILE, 16)))
	{
		check(WriteBuf(file, "abc", 3) == 3, "WriteBuf");
		check(WriteBuf(file, "abc", 0) == 0, "WriteBuf of size 0");
		check(WriteBuf(file, "abc", -5) == -1, "WriteBuf of a negative size");
		check(WriteBuf(file, "de", -1) == 2, "WriteBuf of a whole string");
		CloseBuf(file);
	}
	if ((file = OpenBuf(FILE_NAME, MODE_OLDFILE, 16)))
	{
		check(ReadBuf(file, text, 7) == 5 && !strcmp(text, "abcde"), "the file has what was written");
		CloseBuf(file);
	}
	check(file != 0, "the file");
	DeleteFile(FILE_NAME);
}

static void test_memory(void)
{
	void *handle, *memory;

	check((handle = NewMemHandle(1024, 0, MEMF_CLEAR)) != 0, "a pool without a threshold");
	check(handle && (memory = AllocMemH(handle, 100)) && ((char *)memory)[99] == 0, "memory of it");
	check(handle && !AllocMemH(handle, 0xfffffff0), "a size that wraps round, without a pool");
	FreeMemHandle(handle);

	handle = NewMemHandle(0xffffff00, 16, MEMF_CLEAR);
	check(handle && (memory = AllocMemH(handle, 100)) != 0, "a pool whose size wraps round");
	FreeMemHandle(handle);

	handle = NewMemHandle(1024, 256, MEMF_CLEAR | MEMF_PUBLIC);
	check(handle && !AllocMemH(handle, 0xfffffffb), "a size that wraps round, with a pool");
	check(handle && (memory = AllocMemH(handle, 2000)) != 0, "memory after it");
	ClearMemHandle(handle);
	check(handle && AllocMemH(handle, 10) != 0, "memory of a cleared pool");
	FreeMemHandle(handle);
	check(!AllocMemH(0, 0xffffffff), "a size that wraps round, without a handle");
}

// The names of a list, a node without a name as "-"
static void check_list(Att_List *list, const char *want, const char *what)
{
	char names[80] = "";
	Att_Node *node;

	for (node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
	{
		strcat(names, node->node.ln_Name ? node->node.ln_Name : "-");
		strcat(names, " ");
	}
	if (strcmp(names, want))
		printf("%s: %s\n", what, names);
	check(!strcmp(names, want), what);
}

static void add_names(Att_List *list, const char *names, ULONG flags)
{
	char name[2] = "";

	for (; *names; names++)
	{
		name[0] = *names;
		Att_NewNode(list, name, *names, flags);
	}
}

static void test_lists(void)
{
	Att_List *list = Att_NewList(LISTF_POOL | LISTF_LOCK);
	Att_Node *node;

	Att_NewNode(list, 0, 7, 0);
	add_names(list, "cab", ADDNODE_SORT);
	check_list(list, "- a b c ", "a sorted list with a node without a name");
	check((node = Att_NewNode(list, "B", 1, ADDNODE_SORT)) && Att_NodeNumber(list, "b") == 2,
		  "an equal name goes first");
	check(!Att_NewNode(list, "A", 1, ADDNODE_SORT | ADDNODE_EXCLUSIVE), "an exclusive name");
	check_list(list, "- a B b c ", "the list after it");
	check(Att_FindNodeData(list, 'c') && Att_NodeDataNumber(list, 'c') == 4, "a node by its data");
	check(!Att_FindNodeData(list, 'x') && Att_NodeDataNumber(list, 'x') == -1, "no node with the data");
	Att_ChangeNodeName(node, "bb");
	Att_ChangeNodeName(Att_FindNode(list, 0), "first");
	check_list(list, "first a bb b c ", "changed names");
	Att_RemList(list, REMLIST_SAVELIST);
	check_list(list, "", "a list that stays");

	Att_NewNode(list, 0, 0, 0);
	add_names(list, "3142", ADDNODE_NUMSORT);
	check(!Att_NewNode(list, "03", 0, ADDNODE_NUMSORT | ADDNODE_EXCLUSIVE), "an exclusive number");
	Att_NewNode(list, "02", 0, ADDNODE_NUMSORT);
	check_list(list, "- 1 2 02 3 4 ", "a list sorted by numbers");
	Att_RemList(list, 0);

	list = Att_NewList(0);
	add_names(list, "abc", 0);
	Att_NewNode(list, "a", 0, ADDNODE_EXCLUSIVE);
	Att_NewNode(list, 0, 0, ADDNODE_EXCLUSIVE);
	Att_NewNode(list, "p", 5, ADDNODE_PRI);
	check_list(list, "p b c a - ", "an exclusive node replaces the other one");
	Att_RemList(list, 0);
}

// A string field: what Intuition keeps of it, and the work buffer of its hook
static struct
{
	char before[8], buffer[32], undo[32], work[40], after[8];
	struct StringInfo info;
	struct Gadget gadget;
	struct Hook *hook;
	BOOL replace;
} field;

static void field_open(short size, ULONG flags, struct TagItem *tags, const char *text)
{
	memset(&field, 0, sizeof(field));
	memset(field.before, GUARD, sizeof(field.before));
	memset(field.after, GUARD, sizeof(field.after));
	memset(field.work + size, GUARD, sizeof(field.work) - size);
	memset(field.buffer + size, GUARD, sizeof(field.buffer) - size);
	field.info.Buffer = field.buffer;
	field.info.UndoBuffer = field.undo;
	field.info.MaxChars = size;
	field.gadget.SpecialInfo = &field.info;
	field.hook = GetEditHook(STRING_KIND, flags, tags);
	field.replace = (flags & OBJECTF_SECURE) != 0;
	strcpy(field.buffer, text);
	field.info.NumChars = field.info.BufferPos = strlen(text);
}

static void field_close(const char *what)
{
	int i, ok = 1;

	for (i = 0; i < (int)sizeof(field.before); i++)
		ok &= field.before[i] == GUARD && field.after[i] == GUARD;
	for (i = field.info.MaxChars; i < (int)sizeof(field.work); i++)
		ok &= field.work[i] == GUARD;
	for (i = field.info.MaxChars; i < (int)sizeof(field.buffer); i++)
		ok &= field.buffer[i] == GUARD;
	check(ok, what);
	FreeEditHook(field.hook);
}

// Runs the hook as AxRT does after its own edit. Returns the actions
static ULONG field_key(struct SGWork *work, UWORD raw, UWORD qualifier, UWORD code, UWORD op)
{
	struct InputEvent event = {.ie_Class = IECLASS_RAWKEY, .ie_Code = raw, .ie_Qualifier = qualifier};
	ULONG command = SGH_KEY;

	work->Gadget = &field.gadget;
	work->StringInfo = &field.info;
	work->WorkBuffer = field.work;
	work->PrevBuffer = field.buffer;
	work->IEvent = &event;
	work->Code = code;
	work->EditOp = op;
	work->Actions = SGA_USE;
	field.work[work->NumChars] = 0;
	CallHookPkt(field.hook, work, &command);
	if (work->Actions & SGA_USE)
	{
		strcpy(field.buffer, field.work);
		field.info.BufferPos = work->BufferPos;
		field.info.NumChars = work->NumChars;
	}
	return work->Actions;
}

// Replace old bytes at the cursor with a text, in the way of Intuition
static ULONG field_edit(const char *text, short start, short old, UWORD op)
{
	struct SGWork work = {0};
	short size = strlen(text), rest = field.info.NumChars - start - old;

	strcpy(field.work, field.buffer);
	memmove(field.work + start + size, field.work + start + old, rest);
	memcpy(field.work + start, text, size);
	work.NumChars = start + size + rest;
	work.BufferPos = start + size;
	return field_key(&work, 0, 0, (UBYTE)text[0], op);
}

// Type characters, each as one key
static ULONG field_type(const char *text)
{
	ULONG actions = 0;

	while (*text)
	{
		char key[5] = "";
		short size = 1, cursor = field.info.BufferPos;
		short old = field.replace && cursor < field.info.NumChars;

		while ((text[size] & 0xc0) == 0x80)
			size++;
		memcpy(key, text, size);
		text += size;
		actions = field_edit(key, cursor, old, old ? EO_REPLACECHAR : EO_INSERTCHAR);
	}
	return actions;
}

// Any other key: the text stays as it is until the hook
static ULONG field_command(UWORD raw, UWORD qualifier, UWORD code, UWORD op)
{
	struct SGWork work = {.NumChars = field.info.NumChars, .BufferPos = field.info.BufferPos};

	strcpy(field.work, field.buffer);
	return field_key(&work, raw, qualifier, code, op);
}

static ULONG field_paste(char code)
{
	return field_command(0, IEQUALIFIER_RCOMMAND, code, EO_INSERTCHAR);
}

static void check_field(const char *want, short cursor, const char *what)
{
	if (strcmp(field.buffer, want) || field.info.NumChars != (short)strlen(want) || field.info.BufferPos != cursor)
		printf("%s: \"%s\" %d of %d\n", what, field.buffer, field.info.BufferPos, field.info.NumChars);
	check(!strcmp(field.buffer, want) && field.info.NumChars == (short)strlen(want) && field.info.BufferPos == cursor,
		  what);
}

// The real text of a secure field, with an asterisk for each byte
static void check_secure(const char *want, const char *what)
{
	const char *text = GetSecureString(&field.gadget);
	size_t i;

	if (strcmp(text, want) || strlen(field.buffer) != strlen(want))
		printf("%s: \"%s\" for \"%s\"\n", what, text, field.buffer);
	check(!strcmp(text, want) && strlen(field.buffer) == strlen(want), what);
	for (i = 0; field.buffer[i] == '*'; i++)
		;
	check(!field.buffer[i], "only asterisks are to be seen");
}

static void put_clip(const char *text)
{
	struct ClipHandle *clip = OpenClipBoard(0);

	check(clip && WriteClipString(clip, (char *)text, strlen(text)), "the clipboard");
	if (clip)
		CloseClipBoard(clip);
}

static void test_paste(void)
{
	put_clip("0123456789");
	field_open(8, 0, 0, "abc");
	field.info.BufferPos = 1;
	field_paste('V');
	check_field("a0123bc", 5, "a clip inserted in a field that gets full");
	field_paste('V');
	check_field("a0123bc", 5, "a clip inserted in a full field");
	field_paste('v');
	check_field("0123456", 7, "a clip longer than the field");
	field_close("pasting stays in the field");

	field_open(16, OBJECTF_PATH_FILTER, 0, "x");
	put_clip("ab/cd");
	field_paste('V');
	check_field("xab", 3, "a path in a field of a name");
	field_close("a name");
	field_open(16, OBJECTF_READ_ONLY, 0, "x");
	field_paste('v');
	check_field("x", 1, "a field that is only read");
	field_close("read only");

	put_clip("a\xc4\x85\xc4\x85");
	field_open(5, 0, 0, "");
	field_paste('v');
	check_field("a\xc4\x85", 3, "no half of a character");
	field_close("characters of more bytes");
}

static void test_history(void)
{
	Att_List *list = Att_NewList(0);
	struct TagItem tags[] = {{GTCustom_History, (IPTR)list}, {TAG_END}};

	Att_NewNode(list, "a line longer than the field", 0, 0);
	field_open(8, 0, tags, "abc");
	field_command(0x4c, 0, 0, EO_NOOP);
	check_field("a line ", 7, "a line of the history longer than the field");
	field_close("the history stays in the field");
	Att_RemList(list, 0);
}

static void test_secure(void)
{
	field_open(16, OBJECTF_SECURE, 0, "");
	field_type("ab");
	check_secure("ab", "a hidden text");
	field_type("\xc4\x85z");
	check_secure("ab\xc4\x85z", "a hidden text beyond ASCII");
	check(field_type("1234") & SGA_BEEP, "a full hidden field");
	check_secure("ab\xc4\x85z12", "a full hidden text");

	field.info.BufferPos = 4;
	field_edit("", 3, 1, EO_DELBACKWARD);
	check_secure("abz12", "a whole character deleted backwards");
	check(field.info.BufferPos == 2, "the cursor after it");
	field_edit("", 2, 1, EO_DELFORWARD);
	check_secure("ab12", "a character deleted forwards");
	field_edit("", 0, 2, EO_DELBACKWARD);
	check_secure("12", "all before the cursor deleted");
	field_type("\xc4\x99");
	check_secure(
		"\xc4\x99"
		"2",
		"a character typed over another one");
	field.info.BufferPos = 0;
	field_type("x");
	check_secure("x2", "a character typed over one of two bytes");
	field.replace = FALSE;
	field_type("yz");
	check_secure("xyz2", "characters inserted");
	field_type("\xc4\x85");
	field_command(0x4f, 0, 0, EO_NOOP);
	check(field.info.BufferPos == 3, "the cursor key passes a whole character");
	field_close("typing stays in the hidden field");

	put_clip("PASSWORD");
	field_open(16, OBJECTF_SECURE, 0, "");
	field_type("abc");
	field.info.BufferPos = 1;
	field_paste('V');
	check_secure("aPASSbc", "a clip inserted in a hidden text");
	field_paste('v');
	check_secure("PASSWOR", "a clip longer than a hidden field");
	field_command(0, IEQUALIFIER_RCOMMAND, 'c', EO_INSERTCHAR);
	field_close("pasting stays in the hidden field");
}

int main(void)
{
	static struct
	{
		void (*run)(void);
		const char *name;
	} tests[] = {{test_strings, "strings"},
				 {test_numbers, "numbers"},
				 {test_dates, "dates"},
				 {test_files, "files"},
				 {test_memory, "memory"},
				 {test_lists, "lists"},
				 {test_paste, "paste"},
				 {test_history, "history"},
				 {test_secure, "secure"}};
	const char *only = getenv("LIMITS_ONLY");  // one group of the tests
	unsigned int i;
	BPTR lock;

	setvbuf(stdout, 0, _IOLBF, 0);
	if (!(lock = Lock("DOpus5", ACCESS_READ)) || !AssignLock("DOpus5", lock) ||
		!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	for (i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
	{
		if (only && strcmp(only, tests[i].name))
			continue;
		printf("%s\n", tests[i].name);
		tests[i].run();
	}
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
