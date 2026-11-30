#ifndef DOPUS_LINUX_WINDOW_HOST_H
#define DOPUS_LINUX_WINDOW_HOST_H

#include <stdint.h>

void linux_window_set_transient(uintptr_t window, uintptr_t parent);

#endif
