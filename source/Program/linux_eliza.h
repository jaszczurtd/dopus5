/*

Directory Opus 5
AxRT (Linux) port: Eliza of the CLI in a console of the Linux desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_ELIZA_H
#define DOPUS_LINUX_ELIZA_H

#ifdef DOPUS_AXRT
// The console of the CLI, already in eliza mode, as if "help me eliza!" had
// been typed in it (Execute Command takes that line on Linux, which has no
// CLI window). Runs in the process ipc until the console closes, "quit" is
// entered or DOpus quits.
void linux_eliza(IPCData *ipc);
#endif

#endif
