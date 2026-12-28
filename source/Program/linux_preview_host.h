/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1. */
#ifndef DOPUS_LINUX_PREVIEW_HOST_H
#define DOPUS_LINUX_PREVIEW_HOST_H

typedef struct PreviewHost PreviewHost;

typedef struct
{
	int width, height, source_width, source_height;
	long long duration_ms, position_ms, bitrate;
	int video, total_bitrate;
	int icon;			   /* an application icon, with straight alpha and no file resolution */
	int not_file, blocked; /* drop special entries, keep details for unsupported files */
	int counted, partial;
	unsigned long long files, folders, bytes;
	int waiting;		   /* poster until a playback slot becomes available */
	int playing, complete; /* complete marks the final still or paused frame */
	char mime[96], codec[64], access[16], text[512];
	const unsigned char *pixels;
} PreviewFrame;

void previewhost_init(const char *helper);
void previewhost_cleanup(void);
/* Check the desktop and filesystem policy without opening the archive. */
PreviewHost *previewhost_check(const char *path);

/* One caller owns a handle. Only the workers access files and wait for processes.
   With file, a descriptor which stays with the caller, its contents are shown
   and path only names them. */
PreviewHost *
previewhost_open(const char *path, int file, int width, int height, int play, long long start_ms, int folder);
/* 1 for a new frame (ARGB valid until the next successful poll or close),
   0 if unchanged, -1 on failure. Metadata may arrive before the first image. */
int previewhost_poll(PreviewHost *h, PreviewFrame *out);
/* seek_ms < 0 keeps the current position. */
void previewhost_control(PreviewHost *h, int play, long long seek_ms);
void previewhost_close(PreviewHost *h);

/* Per-lister cache for application icons. Only queue visible rows. The
   pixels are a square of size x size, straight alpha in A,R,G,B order,
   borrowed until the next cache operation. A miss uses the theme icon. */
typedef struct PreviewIcons PreviewIcons;
enum { PREVIEW_ICONS_PENDING = 1, PREVIEW_ICONS_CHANGED = 2 };
int previewicons_candidate(const char *name);
const unsigned char *previewicons_get(PreviewIcons **cache,
									  const char *path,
									  int size,
									  unsigned long long revision,
									  int *pending);
int previewicons_poll(PreviewIcons *cache);
void previewicons_free(PreviewIcons *cache);

#endif
