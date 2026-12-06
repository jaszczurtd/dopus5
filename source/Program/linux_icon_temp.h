/* Private PNG transfers between the Linux helpers and icon.library. */
#ifndef DOPUS_LINUX_ICON_TEMP_H
#define DOPUS_LINUX_ICON_TEMP_H

void icon_cache_mkdirs(const char *directory);
/* The returned .info filename belongs to the caller, which unlinks and frees it. */
char *icon_temp_create(const char *directory, const char *kind);
void icon_temp_prune(const char *directory, const char *kind, int include_self);

#endif
