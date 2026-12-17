/*

Directory Opus 5
AxRT (Linux) port: Back and Forward of a lister

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_LISTER_NAV_H
#define DOPUS_LINUX_LISTER_NAV_H

/* A directory the lister shows (lister_add_history()): after the current
   one, the directories Forward had leave. Showing the current one again
   (Back and Forward read theirs) changes nothing. */
void lister_nav_visit(Lister *lister, const char *path);

/* Whether Back (step -1) or Forward (step 1) has a directory */
BOOL lister_nav_can(Lister *lister, short step);

/* Back (step -1) or Forward (step 1): the lister reads that directory;
   FALSE when there is none or the lister is busy */
BOOL lister_nav_go(Lister *lister, short step);

/* The lister closes */
void lister_nav_free(Lister *lister);

#endif
