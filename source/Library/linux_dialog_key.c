/* Translate a GTK key event with the same maps as the AxRT X11 keyboard
   driver. AxRT loads the driver as a resident with its built-in maps. */
#include "linux_dialog_key.h"
#include <gdk/gdkx.h>
#include <string.h>
#include "abstractkeycodes.h"

typedef short WORD; /* raw code in AxRT's X11 table */
#include "x11_keytable_default.c"
#undef KEYTABLE_NAME
#define KEYTABLE_NAME builtin_keytable
#include "x11_keytable-en_gb.c"

static unsigned char pressed[32];
static unsigned int held;

static int rawcode(GdkKeymap *map, guint keycode)
{
	GdkKeymapKey key = {keycode, 0, 0}; /* unmodified symbol, as in xkey2hidd */
	guint symbol = gdk_keymap_lookup_key(map, &key);
	const struct _keytable *tables[] = {keytable, builtin_keytable};
	for (unsigned int i = 0; i < G_N_ELEMENTS(tables); ++i)
		for (const struct _keytable *row = tables[i]; row->hiddcode >= 0; ++row)
			if (row->keysym == symbol)
				return row->hiddcode;
	return -1;
}

int dialog_key_rawcode(GdkEventKey *event)
{
	return rawcode(gdk_keymap_get_for_display(gdk_window_get_display(event->window)), event->hardware_keycode);
}

/* A modifier may already be held when the GTK entry gets focus. */
void finder_key_focus(GtkWidget *entry)
{
	GdkDisplay *display = gtk_widget_get_display(entry);
	held = 0;
	memset(pressed, 0, sizeof(pressed));
	if (!GDK_IS_X11_DISPLAY(display))
		return;
	XQueryKeymap(GDK_DISPLAY_XDISPLAY(display), (char *)pressed);
	GdkKeymap *map = gdk_keymap_get_for_display(display);
	for (int i = 8; i < 256; ++i)
		if (pressed[i / 8] & (1 << (i % 8)))
		{
			int code = rawcode(map, i);
			if (code >= AKC_QUALIFIERS_FIRST && code <= AKC_QUALIFIERS_LAST && code != AKC_CAPS_LOCK)
				held |= 1U << (code - AKC_QUALIFIERS_FIRST);
		}
}

/* A captured key is the Amiga rawcode in the high word and its qualifiers
   in the low word. Track both sides of Shift and Alt from their events. */
int finder_key_event(GdkEventKey *event)
{
	unsigned int key = event->hardware_keycode;
	if (key >= sizeof(pressed) * 8)
		return -1;
	unsigned char bit = 1U << (key % 8);
	if (event->type == GDK_KEY_RELEASE)
		pressed[key / 8] &= ~bit;
	else if (pressed[key / 8] & bit)
		return -1; /* GDK reports auto-repeat as another press of the held key */
	else
		pressed[key / 8] |= bit;
	int code = rawcode(gdk_keymap_get_for_display(gdk_window_get_display(event->window)), key);
	if (code < 0 || code == AKC_CAPS_LOCK)
		return -1;
	if (isQualifier(code))
	{
		unsigned int bit = 1U << (code - AKC_QUALIFIERS_FIRST);
		if (event->type == GDK_KEY_RELEASE)
			held &= ~bit;
		else
			held |= bit;
		return -1;
	}
	if (event->type == GDK_KEY_RELEASE)
		return -1;
	return (code << 16) | held | (isNumericPad(code) ? 0x100 : 0);
}
