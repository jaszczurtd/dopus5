/* The record of an AppIcon in the position list (PositionAppIcon() in
   Program/position.c): the record keeps 31 characters of the label, or fewer
   when Maximum Filename Length of the environment is shorter, as the label on
   the desktop is then cut too; the whole label finds it again. The source of
   the program is compiled into the probe; the functions that this does not
   reach stay unresolved. */
#include "../../../source/Program/dopus.h"
#include <stdio.h>
#include <string.h>

// Data of the program
struct Library *DOpusBase;
struct DOpusLocale locale;
GUI_Glue *GUI;
Cfg_Environment *environment;

#include "../../../source/Program/position.c"

static int failures;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

// The label of an AppIcon on the desktop, as the record gets it
static void remember(leftout_record *record, const char *label)
{
	char shown[64];

	stccpy(shown, label, GUI->def_filename_length);
	stccpy(record->icon_label, shown, sizeof(record->icon_label));
}

int main(int argc, char **argv)
{
	static const char label[] = "an AppIcon label of more than thirty characters";
	static GUI_Glue gui;
	static leftout_record record;

	GUI = &gui;
	NewList(&gui.positions.list);
	record.node.ln_Type = PTYPE_APPICON;
	AddTail(&gui.positions.list, &record.node);

	gui.def_filename_length = 256;
	remember(&record, label);
	check(PositionAppIcon(label) == &record, "a long label finds its record of 31 characters");
	gui.def_filename_length = 30;
	remember(&record, label);
	check(PositionAppIcon(label) == &record, "and its record of 29 characters with short filenames");
	check(!PositionAppIcon("an AppIcon label of another program"), "another label does not");
	remember(&record, "Clock");
	check(PositionAppIcon("Clock") == &record, "a short label finds its record");
	check(!PositionAppIcon("Clocks"), "a longer one does not");
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
