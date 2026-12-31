/* Directory Opus 5, AxRT (Linux) port: descriptors of Linux a process waits
   for on behalf of other tasks (linux_wake.c). Host headers only behind it. */
#ifndef DOPUS_LINUX_WAKE_HOST_H
#define DOPUS_LINUX_WAKE_HOST_H

int wakehost_start(void);
/* The next wakehost_wait(), or the one that waits, returns NULL */
void wakehost_stop(void);
int wakehost_add(int fd, void *waiter);
void wakehost_remove(int fd);
/* Waits until something came in on a descriptor, its other end closed or it
   takes bytes again, and returns its waiter. Each such change is told once:
   the waiter reads until nothing is left. */
void *wakehost_wait(void);
/* Milliseconds of a clock nobody sets */
unsigned long wakehost_now_ms(void);

#endif
