#ifndef DOPUS_LINUX_FRAMES_H
#define DOPUS_LINUX_FRAMES_H

#ifdef DOPUS_AXRT
	#include <intuition/extensions.h>

	#ifndef WA_HostDecoration
		#define WA_HostDecoration (WA_Dummy + 170)
	#endif

/* DOpus publishes this preference for the library and modules. */
static inline BOOL linux_frames_on(void)
{
	char value[4];

	return GetVar("dopus/LinuxFrames", value, sizeof(value), GVF_GLOBAL_ONLY) > 0 && value[0] == '1';
}
#endif

#endif
