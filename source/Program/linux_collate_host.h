/* Directory Opus 5, AxRT (Linux) port. */
#ifndef LINUX_COLLATE_HOST_H
#define LINUX_COLLATE_HOST_H

/* Order of two UTF-8 names, as strcmp() gives it: their lower case in the
   collation of the session's locale (LC_COLLATE). A byte outside UTF-8
   counts as U+FFFD; names that agree in their first 255 characters are
   equal. */
int linux_collate_names(const char *a, const char *b);

#endif
