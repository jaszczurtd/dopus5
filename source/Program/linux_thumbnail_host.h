/* File preview queue for the AxRT port. */
#ifndef DOPUS_LINUX_THUMBNAIL_HOST_H
#define DOPUS_LINUX_THUMBNAIL_HOST_H

struct DesktopThumbnail;
void thumbhost_init(const char *program);
/* Register the current revision of a file. Returns 1 for a new PNG
   in out, -1 to restore the file icon, 0 to keep the current image. */
int thumbhost_request(struct DesktopThumbnail **slot, const char *path, char *out, int capacity, int lister);
int thumbhost_changed(struct DesktopThumbnail *job);
void thumbhost_release(struct DesktopThumbnail *job);
void thumbhost_reapply(struct DesktopThumbnail *job);
#define THUMB_REDRAW_DESKTOP 1
#define THUMB_REDRAW_LISTER 2
/* Report the views with pending results and return the next poll interval (ms). */
int thumbhost_poll(int *redraw);
void thumbhost_invalidate(void);
void thumbhost_stop(void);

#endif
