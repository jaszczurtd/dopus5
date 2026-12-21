/*

Directory Opus 5
AxRT (Linux) port: NewIcons data in a Workbench Tool Types list

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_DIALOG_TOOLTYPES_H
#define DOPUS_LINUX_DIALOG_TOOLTYPES_H

#include <string.h>

/* Both the editor and the writer stop at the embedded images. Some
   icons have the image lines without the warning. */
#define NEWICONS_MARKER "*** DON'T EDIT THE FOLLOWING LINES!! ***"

static inline int icon_tool_is_image(const char *text)
{
	return !strcmp(text, NEWICONS_MARKER) || !strncmp(text, "IM1=", 4) || !strncmp(text, "IM2=", 4);
}

#endif
