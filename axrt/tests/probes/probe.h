/* Helpers of the AxRuntime probes. Each probe is one program that includes
   this file: run-tests.sh builds every probes/<name>.c as a probe, so the
   shared code stays in this header. */
#ifndef PROBE_H
#define PROBE_H

#include <proto/dos.h>
#include <stdio.h>

// probe_step: the step file <prefix><n> exists (and is removed). run-tests.sh
// asks a probe for step n with it; a NULL prefix asks for nothing.
static inline int probe_step(const char *prefix, int n)
{
	char name[512];
	BPTR lock;

	if (!prefix)
		return 0;
	snprintf(name, sizeof(name), "%s%d", prefix, n);
	if (!(lock = Lock((STRPTR)name, ACCESS_READ)))
		return 0;
	UnLock(lock);
	DeleteFile((STRPTR)name);
	return 1;
}

// probe_read: the text of the file at path in out (len bytes with the
// terminating 0), empty when the file cannot be read
static inline void probe_read(const char *path, char *out, int len)
{
	BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
	LONG got = 0;

	out[0] = 0;
	if (fh)
	{
		got = Read(fh, out, len - 1);
		Close(fh);
	}
	out[got > 0 ? got : 0] = 0;
}

#endif
