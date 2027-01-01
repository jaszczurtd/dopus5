/* A new toolbar of the listers, and the editor of its bank. A lister that
   opens while the others give up the old toolbar must not have it when it is
   freed (main_handle_reset() in Program/main_reset.c). A bank that loaded
   another file while the editor was closing it hands that one to the listers
   (buttons_edit_finish_bank() in Program/buttons_edit.c), and a new bank
   reaches the editor without memory for a port too (buttons_tell_editor() in
   Program/buttons_function.c). The sources of the program are compiled into
   the probe with IPC of the test; the functions that this does not reach stay
   unresolved. */
#include "../../../source/Program/dopus.h"
#include <stdio.h>
#include <string.h>

// Data of the program
struct Library *DOpusBase;
struct DOpusLocale locale;
GUI_Glue *GUI;
Cfg_Environment *environment;
TimerHandle *filetype_timer;

static ToolBarInfo bars[2];
// The toolbars of two listers that open during the change: one took the old one
// before and is in the list for the second question, the other takes what there
// is while the listers answer
static ToolBarInfo *early, *late;
static int questions, freed, freed_in_use;

static void tell_listers(ULONG command, APTR bar)
{
	if (command != LISTER_TOOLBAR)
		return;
	if (bar)
	{
		early = late = bar;
		return;
	}
	if (++questions > 1)
		early = 0;
	late = GUI->toolbar;
}

static void free_bar(ToolBarInfo *bar)
{
	freed++;
	freed_in_use += bar == early || bar == late;
}

// A bank that loads another file while it is hidden
static Buttons buttons;
static Cfg_ButtonBank banks[2], *sent_bank;
static int told;

static IPTR bank_command(ULONG command)
{
	if (command == IPC_HIDE)
		buttons.bank = &banks[1];
	return 0;
}

static IPTR editor_command(ULONG command, struct MsgPort *reply)
{
	told += command == BUTTONEDIT_CHANGE_BANK && reply == REPLY_NO_PORT;
	return 0;
}

#undef lock_listlock
#undef unlock_listlock
#undef IPC_ListCommand
#undef IPC_SafeCommand
#undef IPC_Command
#undef IPC_FindProc
#undef CreateMsgPort
#define lock_listlock(list, exclusive) ((void)(list))
#define unlock_listlock(list) ((void)(list))
#define IPC_ListCommand(list, command, flags, data, wait) tell_listers(command, (APTR)(data))
#define IPC_SafeCommand(ipc, command, flags, data, data_free, reply, list) bank_command(command)
#define IPC_Command(ipc, command, flags, data, data_free, reply) editor_command(command, (struct MsgPort *)(reply))
#define IPC_FindProc(list, name, activate, data) ((IPCData *)(list))
#define CreateMsgPort() ((struct MsgPort *)0)
#define send_main_reset_cmd(flags, flags2, bank) (sent_bank = (Cfg_ButtonBank *)(bank))
#define environment_linux_vars(environment) ((void)(environment))
#define OpenToolBar(bank, path) (&bars[1])
#define FreeToolBar(bar) free_bar(bar)
#define GetToolBarCache(bar, remap) ((void)(bar))
#include "../../../source/Program/main_reset.c"
#include "../../../source/Program/buttons_edit.c"
#include "../../../source/Program/buttons_function.c"

static int failures;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

int main(int argc, char **argv)
{
	static GUI_Glue gui;
	static Cfg_Environment settings;
	static IPCData bank_ipc;
	ULONG changes[2] = {CONFIG_CHANGE_LIST_TOOLBAR, 0};

	GUI = &gui;
	environment = &settings;
	gui.flags = GUIF_DONE_STARTUP;
	gui.toolbar = early = &bars[0];
	main_handle_reset(changes, 0);
	check(freed == 1 && !freed_in_use, "no lister has the old toolbar when it is freed");
	check(gui.toolbar == &bars[1] && early == &bars[1] && late == &bars[1], "every lister gets the new one");

	NewList((struct List *)&gui.buttons_list.list);
	AddTail((struct List *)&gui.buttons_list.list, (struct Node *)&bank_ipc);
	bank_ipc.userdata = &buttons;
	buttons.flags = BUTTONF_TOOLBAR;
	buttons.bank = &banks[0];
	buttons_edit_finish_bank(&bank_ipc, CONFIG_SAVE);
	check(sent_bank == &banks[1], "the bank loaded last becomes the toolbar");

	buttons_tell_editor(&buttons, &banks[0]);
	check(told == 1, "the editor gets a new bank without memory for a port");

	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
