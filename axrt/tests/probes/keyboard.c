/* AxRT keyboard from the X layout: the keys of the main block come by
   position, and the default keymap gives the characters of the X layout as
   UTF-8, the levels of a key without a qualifier, with Shift, Alt and
   Shift+Alt. run-tests.sh sets the X layout to pl, waits for "ready", types
   a, AltGr+a and Shift+AltGr+a into the string gadget of the window
   "keyboard probe" and reads the X title of the window, then creates the
   file KEYBOARD_DONE (a path for AxRT). The gadget must hold "aąĄ", and
   MapRawKey() maps the key A of the keymap the keys installed: "ą" with
   Alt, "Ą" with Shift+Alt or Caps Lock and Alt, ^A with Ctrl. When
   KEYBOARD_NO_KEYS is not empty (an X server that did not take the
   layout), no keys come and the probe only shows its window. The title has a byte
   outside UTF-8, which X gets as U+FFFD. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_A 0x20

struct Library *KeymapBase;

struct mapped_key
{
	UWORD qualifier;
	const char *text;
};

static const struct mapped_key mapped[] = {
	{0, "a"},
	{IEQUALIFIER_LSHIFT, "A"},
	{IEQUALIFIER_RALT, "ą"},
	{IEQUALIFIER_RALT | IEQUALIFIER_LSHIFT, "Ą"},
	{IEQUALIFIER_CAPSLOCK | IEQUALIFIER_RALT, "Ą"},
	{IEQUALIFIER_CONTROL, "\x01"},
};

static int check_mapped(void)
{
	int ok = 1;
	unsigned i;

	for (i = 0; i < sizeof(mapped) / sizeof(mapped[0]); ++i)
	{
		struct InputEvent event = {0};
		char out[8];
		WORD bytes;

		event.ie_Class = IECLASS_RAWKEY;
		event.ie_Code = KEY_A;
		event.ie_Qualifier = mapped[i].qualifier;
		bytes = MapRawKey(&event, (STRPTR)out, sizeof(out), NULL);
		if (bytes != (WORD)strlen(mapped[i].text) || memcmp(out, mapped[i].text, bytes))
		{
			printf("FAIL MapRawKey of A with qualifier 0x%04x: %d bytes\n", mapped[i].qualifier, bytes);
			ok = 0;
		}
	}
	return ok;
}

static int wait_done(const char *done)
{
	BPTR lock;
	int tick;

	for (tick = 0; tick < 600; tick++)
	{
		if (done && (lock = Lock((STRPTR)done, ACCESS_READ)))
		{
			UnLock(lock);
			return 1;
		}
		Delay(5);
	}
	return 0;
}

int main(void)
{
	static UBYTE buffer[64], undo[64];
	struct StringInfo info = {buffer, undo, 0, sizeof(buffer)};
	struct Gadget field = {
		NULL, 10, 30, 200, 12, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_STRGADGET, NULL, NULL, NULL, 0, &info, 1, NULL};
	const char *done = getenv("KEYBOARD_DONE"), *no_keys;
	struct Window *win;
	int ok, finished, i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!(KeymapBase = OpenLibrary((CONST_STRPTR) "keymap.library", 37)))
	{
		printf("FAIL no keymap.library\nresult: FAIL\n");
		return 20;
	}
	win = OpenWindowTags(NULL,
						 WA_Title,
						 (IPTR) "keyboard probe \xb3",
						 WA_Left,
						 40,
						 WA_Top,
						 40,
						 WA_Width,
						 240,
						 WA_Height,
						 60,
						 WA_Gadgets,
						 (IPTR)&field,
						 WA_Activate,
						 TRUE,
						 WA_IDCMP,
						 IDCMP_GADGETUP,
						 TAG_END);
	if (!win)
	{
		printf("FAIL no window\nresult: FAIL\n");
		CloseLibrary(KeymapBase);
		return 20;
	}
	Delay(25);
	ActivateGadget(&field, win, NULL);
	printf("ready\n");
	fflush(stdout);

	finished = wait_done(done);
	printf("field: %d bytes:", (int)strlen((char *)buffer));
	for (i = 0; buffer[i]; ++i)
		printf(" %02x", buffer[i]);
	printf("\n");
	no_keys = getenv("KEYBOARD_NO_KEYS");
	if (no_keys && *no_keys)
		ok = finished;
	else
		ok = finished && !strcmp((char *)buffer, "aąĄ") && check_mapped();
	CloseWindow(win);
	CloseLibrary(KeymapBase);
	printf("result: %s\n", ok ? "PASS" : "FAIL");
	return !ok;
}
