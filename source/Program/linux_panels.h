/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_PANELS_H
#define DOPUS_LINUX_PANELS_H

BOOL linux_bank_open(Buttons *buttons, struct Screen *screen);
void linux_bank_close(Buttons *buttons);
void linux_bank_restore(Buttons *buttons, BOOL visible);
BOOL linux_bank_poll(Buttons *buttons);
void linux_bank_geometry(Buttons *buttons);
void linux_bank_update(Buttons *buttons, BOOL reopen);

BOOL linux_group_open(GroupData *group);
void linux_group_close(GroupData *group);
void linux_group_changed(GroupData *group);
BOOL linux_group_poll(GroupData *group);

#endif
