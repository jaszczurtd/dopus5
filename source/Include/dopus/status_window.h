/* Directory Opus 5. Status messages owned by an operation. */
#ifndef DOPUS_STATUS_WINDOW_H
#define DOPUS_STATUS_WINDOW_H

#include <proto/dopus5.h>

#ifdef DOPUS_AXRT
typedef APTR OpusStatusWindow;
#else
typedef struct Window *OpusStatusWindow;
#endif

static inline OpusStatusWindow opus_status_open(char *title, char *text, struct Screen *screen, ULONG flags)
{
#ifdef DOPUS_AXRT
	(void)flags;
	return OpenProgressWindowTags(PW_Screen,
								  (IPTR)screen,
								  PW_Title,
								  (IPTR)(title ? title : "Directory Opus"),
								  PW_Info,
								  (IPTR)text,
								  PW_Flags,
								  PWF_INFO | PWF_NOABORT,
								  TAG_END);
#else
	return OpenStatusWindow(title, text, screen, 0, flags);
#endif
}

static inline void opus_status_close(OpusStatusWindow status)
{
#ifdef DOPUS_AXRT
	CloseProgressWindow(status);
#else
	CloseConfigWindow(status);
#endif
}

static inline struct Window *opus_status_parent(OpusStatusWindow status, struct Window *owner)
{
#ifdef DOPUS_AXRT
	(void)status;
	return owner;
#else
	(void)owner;
	return status;
#endif
}

#endif
