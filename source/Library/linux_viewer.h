/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_VIEWER_H
#define DOPUS_LINUX_VIEWER_H

#include "linux_dialog_host.h"

/* A negative result leaves the same file to the classic decoder. */
enum { LINUX_VIEWER_UNAVAILABLE = -1, LINUX_VIEWER_CLOSE, LINUX_VIEWER_NEXT };
int linux_viewer(IPCData *ipc, const char *name, struct DialogViewer *request);

#endif
