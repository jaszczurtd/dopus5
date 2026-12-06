/* Desktop thumbnail queue for the AxRT port. */
#ifndef DOPUS_LINUX_THUMBNAIL_HOST_H
#define DOPUS_LINUX_THUMBNAIL_HOST_H

struct DesktopThumbnail;
void thumbhost_init(const char *program);
/* Register the current revision of a desktop file. Returns 1 for a new PNG
   in out, -1 to restore the file icon, 0 to keep the current image. */
int thumbhost_request(struct DesktopThumbnail **slot, const char *path, char *out, int capacity);
void thumbhost_release(struct DesktopThumbnail *job);
void thumbhost_reapply(struct DesktopThumbnail *job);
/* Drive the one asynchronous helper and return the next poll interval (ms). */
int thumbhost_poll(int *redraw);
void thumbhost_invalidate(void);
void thumbhost_stop(void);

#endif
