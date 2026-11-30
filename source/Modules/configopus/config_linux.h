/*

Directory Opus 5
AxRT (Linux) port: texts of the settings editor

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef CONFIGOPUS_LINUX_H
#define CONFIGOPUS_LINUX_H

#ifdef DOPUS_AXRT
	// Texts of the editor on Linux that the catalog does not have; string_data.c
	// adds them to the built-in texts
	#define MSG_LINUX_TERMINAL_HINT 9000  // Environment, Terminal: empty command
	#define MSG_LINUX_TERMINAL_KEEP 9001  // Environment, Terminal: keep open
	#define MSG_LINUX_DESKTOP_FONTS 9002  // Environment, Lister Display: the fonts of the desktop
	#define MSG_LINUX_DESKTOP_FRAMES 9003  // Environment, Lister Display: the window frames of the desktop
	#define MSG_LINUX_NAME_ROWS 9004	   // Environment, Lister Display: most rows of a long name
#endif

#endif
