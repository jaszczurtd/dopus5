/* The requester of Intuition of dopus5.library (Library/simplerequest.c),
   without the dialogs of the desktop: its buttons get as many rows as they
   need on the screen, none of its gadgets covers another one, the mouse
   finds the buttons of each row, and its fields take characters beyond
   ASCII typed over a selection and into a hidden text.
   Run from the run directory with xdotool and the pl layout of X;
   REQUESTER_NO_KEYS (the server did not take the layout) leaves out the
   fields. REQUESTER_SHOTS: a directory of the host for a picture of each
   requester. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE "requester probe"
#define MAX_BUTTONS 16
#define FIELD_SIZE 24
#define FIELD_ID -1	 // GAD_STRING_ID of Library/simplerequest.h
#define SEARCH "xdotool search --onlyvisible --name '^" TITLE "$'"

struct Library *DOpusBase;
extern struct IntuitionBase *IntuitionBase;

static int failures;
static struct Screen *screen;
static struct DOpusSimpleRequest request;
static char labels[1024], *gadgets[MAX_BUTTONS + 1];
static int values[MAX_BUTTONS];
static volatile int answer, answered;

static void check(int ok, const char *test, const char *what)
{
	if (!ok)
	{
		printf("FAIL %s: %s\n", test, what);
		failures++;
	}
}

// The process that waits for the answer, as DOpus does
static void ask(void)
{
	answer = DoSimpleRequest((struct Window *)screen, &request);
	answered = 1;
}

static struct Window *find_window(void)
{
	struct Window *window;
	ULONG lock = LockIBase(0);

	for (window = screen->FirstWindow; window; window = window->NextWindow)
		if (window->Title && !strcmp((char *)window->Title, TITLE))
			break;
	UnlockIBase(lock);
	return window;
}

// Run xdotool with actions in the window of the requester
static void act(const char *actions)
{
	char command[512];

	snprintf(command, sizeof(command), SEARCH " windowfocus --sync %s", actions);
	if (system(command))
		printf("xdotool: %s\n", actions);
	Delay(25);
}

// Ask with the buttons ("|" between them; the last one answers 0)
static struct Window *open_request(const char *test, const char *buttons)
{
	struct Window *window = 0;
	char *next, command[512];
	const char *shots = getenv("REQUESTER_SHOTS");
	int count = 0, tick;

	printf("%s\n", test);
	snprintf(labels, sizeof(labels), "%s", buttons);
	for (next = strtok(labels, "|"); next && count < MAX_BUTTONS; next = strtok(0, "|"))
	{
		gadgets[count] = next;
		values[count] = count + 1;
		++count;
	}
	gadgets[count] = 0;
	values[count - 1] = 0;
	request.title = TITLE;
	request.gadgets = gadgets;
	request.return_values = values;
	request.flags |= SRF_SCREEN_PARENT;
	answer = -100;
	answered = 0;
	CreateNewProcTags(NP_Entry, (IPTR)ask, NP_Name, (IPTR) "requester", NP_StackSize, 65536, TAG_END);
	for (tick = 0; tick < 100 && !answered && !(window = find_window()); tick++)
		Delay(5);
	check(window != 0, test, "no window");
	Delay(40);
	if (window && shots && *shots)
	{
		snprintf(command,
				 sizeof(command),
				 "xwd -silent -id $(" SEARCH ") | xwdtopnm 2> /dev/null | pnmtopng > '%s/%.8s.png' 2> /dev/null",
				 shots,
				 test);
		if (system(command))
			printf("no picture\n");
	}
	return window;
}

static void end_request(const char *test, int want)
{
	int tick;

	for (tick = 0; tick < 100 && !answered; tick++)
		Delay(5);
	if (!answered)
	{
		act("key Escape");
		Delay(100);
	}
	if (answer != want)
		printf("answer %d\n", answer);
	check(answered && answer == want, test, "answer");	// Return in a field answers its id
	memset(&request, 0, sizeof(request));
}

static int covers(struct Gadget *a, struct Gadget *b)
{
	return a->LeftEdge < b->LeftEdge + b->Width && b->LeftEdge < a->LeftEdge + a->Width &&
		   a->TopEdge < b->TopEdge + b->Height && b->TopEdge < a->TopEdge + a->Height;
}

static int own_gadget(struct Gadget *gadget)
{
	return !(gadget->GadgetType & GTYP_SYSGADGET) && gadget->Width > 0 && gadget->Height > 0;
}

static struct Gadget *find_gadget(struct Window *window, int id)
{
	struct Gadget *gadget;

	for (gadget = window->FirstGadget; gadget; gadget = gadget->NextGadget)
		if (own_gadget(gadget) && (WORD)gadget->GadgetID == id)
			break;
	return gadget;
}

// The gadgets are inside the borders and clear of each other
static void check_places(struct Window *window, const char *test)
{
	struct Gadget *gadget, *other;
	int inside = 1, clear = 1;

	for (gadget = window->FirstGadget; gadget; gadget = gadget->NextGadget)
	{
		if (!own_gadget(gadget))
			continue;
		if (gadget->LeftEdge < window->BorderLeft || gadget->TopEdge < window->BorderTop ||
			gadget->LeftEdge + gadget->Width > window->Width - window->BorderRight ||
			gadget->TopEdge + gadget->Height > window->Height - window->BorderBottom)
		{
			printf("gadget %d at %d, %d with %d x %d in %d x %d\n",
				   (WORD)gadget->GadgetID,
				   gadget->LeftEdge,
				   gadget->TopEdge,
				   gadget->Width,
				   gadget->Height,
				   window->Width,
				   window->Height);
			inside = 0;
		}
		for (other = gadget->NextGadget; other; other = other->NextGadget)
			if (own_gadget(other) && covers(gadget, other))
				clear = 0;
	}
	check(inside, test, "a gadget outside the window");
	check(clear, test, "a gadget over another one");
	check(window->LeftEdge >= 0 && window->LeftEdge + window->Width <= screen->Width, test, "outside the screen");
}

// Each button has room for its label; returns the number of rows
static int check_buttons(struct Window *window, const char *test, int whole)
{
	struct Gadget *gadget;
	int i, rows = 0, top = -1, fits = 1;

	for (i = 0; gadgets[i]; i++)
	{
		if (!(gadget = find_gadget(window, values[i])))
		{
			check(0, test, "a button is missing");
			break;
		}
		if (gadget->TopEdge != top)
			++rows;
		top = gadget->TopEdge;
		if (gadget->Width < TextLength(window->RPort, gadgets[i], strlen(gadgets[i])))
			fits = 0;
	}
	check(fits || !whole, test, "a label wider than its button");
	return rows;
}

// Click on a gadget, then press the keys
static void click_gadget(struct Window *window, int id, const char *keys)
{
	struct Gadget *gadget = find_gadget(window, id);
	char actions[256];

	if (gadget)
	{
		snprintf(actions,
				 sizeof(actions),
				 "mousemove --window %%1 %d %d click 1 %s %s",
				 gadget->LeftEdge + gadget->Width / 2,
				 gadget->TopEdge + gadget->Height / 2,
				 keys ? "&& sleep 0.5 && xdotool key --delay 100" : "",
				 keys ? keys : "");
		act(actions);
	}
}

// One requester: the rows its buttons take, and a click on the button id
static void test_rows(const char *test, const char *message, const char *buttons, int least, int most, int id)
{
	struct Window *window;
	int rows;

	request.message = (char *)message;
	if ((window = open_request(test, buttons)))
	{
		check_places(window, test);
		rows = check_buttons(window, test, id >= 0);
		if (rows < least || rows > most)
			printf("%d rows\n", rows);
		check(rows >= least && rows <= most, test, "rows");
		click_gadget(window, id < 0 ? 0 : id, 0);
	}
	end_request(test, id < 0 ? 0 : id);
}

static void test_buttons(void)
{
	static const char wide[] =
		"Replace this one file|Replace all the files|Rename the new file|Rename the old file|Skip this one file|"
		"Skip all the files|Compare both of them|Show the first one|Show the second one|Abort";
	static char long_label[400], long_text[400], field[FIELD_SIZE + 1], second[FIELD_SIZE + 1];
	static short checked;

	test_rows("two", "Short", "Okay|Cancel", 1, 1, 1);
	test_rows("one", "Short", "Okay", 1, 1, 0);
	test_rows("spread", "A text that is clearly wider than the three buttons below it", "One|Two|Three", 1, 1, 2);
	test_rows("wide", "Short", wide, 2, 4, 1);
	test_rows("wide, last row", "Short", wide, 2, 4, 9);

	request.string_buffer = field;
	request.string_len = FIELD_SIZE;
	request.string_buffer_2 = second;
	request.string_len_2 = FIELD_SIZE;
	request.check_text = "A box to check";
	request.check_ptr = &checked;
	request.flags = SRF_BUFFER2 | SRF_CHECKMARK;
	test_rows("fields and wide buttons", "Short", wide, 2, 4, 5);

	memset(long_label, 'W', 300);
	strcpy(long_label + 300, "|Cancel");
	test_rows("label wider than the screen", "Short", long_label, 2, 2, -1);
	memset(long_text, 'W', 300);
	test_rows("text wider than the screen", long_text, "Okay|Cancel", 1, 1, 1);
}

// Type keys, with Return at the end, into the field with start in it
static void test_field(const char *test, const char *start, int flags, const char *keys, const char *want)
{
	// a hidden text takes twice its length
	static char field[FIELD_SIZE * 2 + 1];
	struct Window *window;

	memset(field, 0, sizeof(field));
	strcpy(field, start);
	request.message = "Name";
	request.string_buffer = field;
	request.string_len = (flags & SRF_SECURE) ? FIELD_SIZE * 2 : FIELD_SIZE;
	request.flags = flags;
	if ((window = open_request(test, "Okay|Cancel")))
		click_gadget(window, FIELD_ID, keys);
	end_request(test, FIELD_ID);
	if (strcmp(field, want))
		printf("field \"%s\"\n", field);
	check(!strcmp(field, want), test, "text");
}

// Shift+Left moves the cursor to the start: with the cursor at the end the
// runtime puts a space there while it draws, also after the field answered
static void test_fields(void)
{
	test_field("typed over a selection", "abc", 0, "ctrl+a ISO_Level3_Shift+a shift+Left Return", "ą");
	test_field(
		"and more after it", "abc", 0, "ctrl+a ISO_Level3_Shift+a ISO_Level3_Shift+s d shift+Left Return", "ąśd");
	test_field("ASCII over a selection", "abc", 0, "ctrl+a x y shift+Left Return", "xy");
	test_field("hidden", "", SRF_SECURE, "z ISO_Level3_Shift+a b Return", "ząb");
	test_field(
		"hidden, edited", "", SRF_SECURE, "z ISO_Level3_Shift+a ISO_Level3_Shift+s b Left BackSpace Return", "ząb");
	test_field(
		"hidden, deleted", "", SRF_SECURE, "ISO_Level3_Shift+a ISO_Level3_Shift+s b Left Left Delete Return", "ąb");
}

// A hidden field of a window, with a text put there by the program
static void test_hidden_value(int size, const char *value, const char *want)
{
	struct TagItem tags[] = {{GTST_MaxChars, size}, {GTCustom_Secure, TRUE}, {TAG_END}};
	ObjectDef objects[] = {{OD_GADGET, STRING_KIND, {0, 0, SIZE_MAXIMUM, 1}, {2, 2, -2, 6}, 0, 0, 1, tags}, {OD_END}};
	ConfigWindow place = {{POS_CENTER, POS_CENTER, 30, 2}, {0, 0, 8, 8}};
	NewConfigWindow new_window = {
		.parent = screen, .dims = &place, .title = TITLE, .flags = WINDOW_SCREEN_PARENT | WINDOW_REQ_FILL};
	struct Window *window = OpenConfigWindow(&new_window);
	ObjectList *list = window ? AddObjectList(window, objects) : 0;
	const char *got = "";

	printf("hidden value\n");
	if (list)
	{
		SetGadgetValue(list, 1, (IPTR)value);
		got = (const char *)GetGadgetValue(list, 1);
		if (strcmp(got, want))
			printf("\"%s\"\n", got);
	}
	check(list && !strcmp(got, want), "hidden value", "text");
	if (window)
		CloseConfigWindow(window);
}

int main(void)
{
	const char *no_keys = getenv("REQUESTER_NO_KEYS");
	BPTR lock;

	setvbuf(stdout, 0, _IOLBF, 0);
	if (!(lock = Lock("DOpus5", ACCESS_READ)) || !AssignLock("DOpus5", lock) ||
		!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)) || !(screen = LockPubScreen(0)))
	{
		printf("result: FAIL (dopus5.library)\n");
		return 1;
	}
	// The library asks itself where it finds no DOpus5:dopus-dialog
	AssignLock("DOpus5", 0);
	test_buttons();
	// the text has half of the field
	test_hidden_value(41, "a password of 24 letters", "a password of 24 let");
	test_hidden_value(51, "a password of 24 letters", "a password of 24 letters");
	if (!no_keys || !*no_keys)
		test_fields();
	UnlockPubScreen(0, screen);
	CloseLibrary(DOpusBase);
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
