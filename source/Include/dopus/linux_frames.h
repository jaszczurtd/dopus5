#ifndef DOPUS_LINUX_FRAMES_H
#define DOPUS_LINUX_FRAMES_H

#ifdef DOPUS_AXRT
	#include <intuition/extensions.h>

	#ifndef WA_HostDecoration
		#define WA_HostDecoration (WA_Dummy + 170)
	#endif

/* DOpus publishes these preferences for the library and modules
   (environment_linux_vars()). */
static inline BOOL linux_frames_on(void)
{
	char value[4];

	return GetVar("dopus/LinuxFrames", value, sizeof(value), GVF_GLOBAL_ONLY) > 0 && value[0] == '1';
}

/* The runtime has the fonts of the desktop (dopus/LinuxFonts): DOpus draws
   in them, and its text goes to the dialog helper as ISO-8859-2 (the latin2
   of the dialog requests) rather than ISO-8859-1. */
static inline BOOL linux_fonts_on(void)
{
	char value[4];

	return GetVar("dopus/LinuxFonts", value, sizeof(value), GVF_GLOBAL_ONLY) > 0 && value[0] == '1';
}
#endif

#endif
