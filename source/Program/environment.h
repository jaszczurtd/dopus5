/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

#ifndef DOPUS_ENVIRONMENT
#define DOPUS_ENVIRONMENT

Cfg_Environment *environment_new(void);

// The device of the output windows of AmigaDOS programs (CON:): on Linux
// the setting holds the terminal of the Linux commands (Environment,
// Terminal), and the windows stay CON:
char *environment_output_device(void);
void environment_font(short which, char *name, short len, UBYTE *size);
#ifdef DOPUS_AXRT
	#include <dopus/lister_spacing.h>
BOOL environment_desktop_font(char *name, short len, UWORD *size);
void environment_linux_vars(Cfg_Environment *env);
	// Do listers show hidden files and folders (Environment, Lister Display)?
	#define environment_show_hidden() \
		((BOOL)((DOPUS_ATOMIC_LOAD(environment->env->env_lister_flags) & ENVLF_SHOW_HIDDEN) != 0))
// Shows (1), hides (0) or toggles (-1) hidden files and folders in every
// lister, until the Environment is loaded again (Set HIDDEN, Ctrl+H)
void environment_set_show_hidden(short mode);
	// Opacity of hidden files and folders in listers, 0-100 percent
	// (Environment, Lister Display)
	#define environment_hidden_opacity() lister_hidden_opacity(environment->env->env_hidden_opacity)
	// Where listers put hidden files and folders, LISTER_HIDDEN_*
	// (Environment, Lister Display)
	#define environment_hidden_sort() lister_hidden_sort(DOPUS_ATOMIC_LOAD(environment->env->env_hidden_sort))
#endif
void environment_free(Cfg_Environment *env);
BOOL environment_open(Cfg_Environment *env, char *name, BOOL, APTR);
void env_set_wheel_lines(CFG_ENVR *env);
int environment_save(Cfg_Environment *env, char *name, short, CFG_ENVR *);
void environment_resolve_missing_banks(Cfg_Environment *env, struct Window *parent);
IPC_EntryProto(environment_proc, extern);
ButtonBankNode *env_read_open_bank(APTR, Cfg_Environment *, ULONG);
OpenListerNode *env_read_open_lister(APTR, Cfg_Environment *, ULONG);
void free_user_menus(void);
void env_free_desktop(struct MinList *list);
void env_update_pathlist(void);
void env_fix_mufs(void);
void env_fix_themes(void);

#define ENVSAVE_LAYOUT (1 << 0)
#define ENVSAVE_WINDOW (1 << 1)

#endif
