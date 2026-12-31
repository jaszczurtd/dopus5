/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_WAKE_H
#define DOPUS_LINUX_WAKE_H

/* The answers of a helper program come in on a descriptor of Linux, which
   Wait() knows nothing of. A process of DOpus waits for such descriptors
   and signals the message port of the task that reads one, so that the task
   answers at once and has nothing to do in between. */

struct LinuxWake
{
	struct MinNode node;
	struct MsgPort *port;  // NULL: nothing is waited for
	int fd;
};

void linux_wake_init(void);
void linux_wake_cleanup(void);
/* From now on port gets its signal, without a message, when something came
   in on fd, its other end closed or it takes bytes again. FALSE when that
   can not be: the task has to look at times. */
BOOL linux_wake_add(struct LinuxWake *wake, int fd, struct MsgPort *port);
/* Before fd is closed; port gets no signal after this */
void linux_wake_remove(struct LinuxWake *wake);

#endif
