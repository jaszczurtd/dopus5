/* Run the panel's real host and decoder on ordinary files. The YUV4MPEG2
   stream has a red first second and a blue second, without a test encoder. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "linux_preview_host.h"

#define CHECK(test) check(!!(test), #test, __LINE__)

static void check(int ok, const char *test, int line)
{
	if (!ok)
	{
		fprintf(stderr, "preview-host.c:%d: %s\n", line, test);
		exit(1);
	}
}

static void write_movie(void)
{
	FILE *file = fopen("test.y4m", "wb");
	CHECK(file);
	unsigned char yuv[64 * 32 * 3 / 2];
	fputs("YUV4MPEG2 W64 H32 F10:1 Ip A1:1 C420jpeg\n", file);
	for (int i = 0; i < 20; ++i)
	{
		fputs("FRAME\n", file);
		memset(yuv, i < 10 ? 81 : 41, 2048);
		memset(yuv + 2048, i < 10 ? 90 : 240, 512);
		memset(yuv + 2560, i < 10 ? 240 : 110, 512);
		CHECK(fwrite(yuv, 1, sizeof(yuv), file) == sizeof(yuv));
	}
	CHECK(!fclose(file));
}

static PreviewHost *open_job(const char *file, int play, int folder)
{
	char *dir = getcwd(NULL, 0);
	CHECK(dir);
	char *path = malloc(strlen(dir) + strlen(file) + 2);
	CHECK(path);
	sprintf(path, "%s/%s", dir, file);
	PreviewHost *job = previewhost_open(path, -1, 48, 48, play, 0, folder);
	free(path);
	free(dir);
	CHECK(job);
	return job;
}

static PreviewHost *start(const char *file, int play)
{
	return open_job(file, play, 0);
}

static PreviewFrame wait_frame(PreviewHost *job, int counts)
{
	PreviewFrame frame;
	for (int n = 0; n < 500; ++n)
	{
		int status = previewhost_poll(job, &frame);
		CHECK(status >= 0);
		if (status && (frame.complete || frame.pixels || (counts && frame.counted)))
			return frame;
		usleep(10000);
	}
	fprintf(stderr, "timed out waiting for a preview\n");
	exit(1);
}

static PreviewFrame receive(PreviewHost *job)
{
	return wait_frame(job, 0);
}

static void poster(PreviewHost *job)
{
	PreviewFrame f = receive(job);
	CHECK(f.video && f.complete && !f.playing && f.pixels);
	CHECK(f.width == 48 && f.height == 24 && f.source_width == 64 && f.source_height == 32);
	CHECK(f.duration_ms == 2000 && f.position_ms == 0 && !strcmp(f.codec, "rawvideo"));
	CHECK(f.pixels[0] == 255 && f.pixels[1] > 220 && f.pixels[3] < 40);
	previewhost_control(job, 0, 1200);
	f = receive(job);
	CHECK(f.complete && !f.playing && f.position_ms == 1200 && f.pixels[3] > 220);
}

static void movie(void)
{
	write_movie();
	PreviewHost *job = start("test.y4m", 0);
	poster(job);
	previewhost_control(job, 1, -1);
	PreviewFrame f = receive(job);
	CHECK(f.playing && f.pixels[3] > 220 && f.position_ms >= 1200);
	/* A consumer may stay busy across a loop. The borrowed pixels stay
	   blue until the next successful poll, even when the new frame is red. */
	usleep(1100000);
	CHECK(f.pixels[3] > 220);
	f = receive(job);
	CHECK(f.playing && f.position_ms < 1000 && f.pixels[1] > 220);
	previewhost_control(job, 0, -1);
	PreviewFrame paused = receive(job);
	CHECK(paused.complete && !paused.playing && paused.position_ms == f.position_ms);
	previewhost_control(job, 1, 0);
	f = receive(job);
	CHECK(f.playing && f.position_ms < 1000);
	previewhost_close(job);
}

static void make_file(const char *name, const char *text)
{
	FILE *file = fopen(name, "wb");
	CHECK(file);
	fputs(text, file);
	CHECK(!fclose(file));
}

static PreviewFrame still(const char *name)
{
	PreviewHost *job = start(name, 0);
	PreviewFrame frame = receive(job);
	CHECK(frame.complete && !frame.pixels);
	previewhost_close(job);
	return frame;
}

/* The contents of an entry of an archive: a file that has no name any more */
static void handed_over(void)
{
	make_file("unpacked", "From an archive");
	int fd = open("unpacked", O_RDWR | O_CLOEXEC);
	CHECK(fd >= 0 && !unlink("unpacked"));
	PreviewHost *job = previewhost_open("pack.lha:drawer/notes.txt", fd, 48, 48, 0, 0, 0);
	CHECK(job && !close(fd));
	PreviewFrame frame = receive(job);
	CHECK(frame.complete && !strcmp(frame.text, "From an archive") && !frame.access[0]);
	previewhost_close(job);
}

static void files(void)
{
	make_file("notes.txt", "Zażółć\nDruga linia");
	CHECK(!chmod("notes.txt", 0640));
	PreviewFrame frame = still("notes.txt");
	CHECK(!strcmp(frame.access, "rw-r-----") && !strcmp(frame.text, "Zażółć\nDruga linia"));
	make_file("photo.ppm", "P6\n2 1\n255\n\x20\x60\xb0\x20\x60\xb0");
	PreviewHost *job = start("photo.ppm", 0);
	frame = receive(job);
	CHECK(frame.pixels && !frame.video && frame.width == 48 && frame.height == 24);
	CHECK(!memcmp(frame.pixels, "\xff\x20\x60\xb0", 4));
	previewhost_close(job);

	CHECK(still("missing.mp4").not_file);
	CHECK(still(".").not_file);
	CHECK(!mkfifo("pipe.mp4", 0600));
	CHECK(still("pipe.mp4").not_file);
	make_file("broken.mp4", "not a movie");
	frame = still("broken.mp4");
	CHECK(frame.blocked && !frame.not_file);
	make_file("playlist.mp4", "#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXTINF:2,\ntest.y4m\n#EXT-X-ENDLIST\n");
	CHECK(still("playlist.mp4").blocked);
}

static PreviewFrame folder(const char *path)
{
	PreviewHost *job = open_job(path, 0, 1);
	PreviewFrame frame = receive(job);
	CHECK(frame.complete && !frame.pixels && !frame.not_file);
	previewhost_close(job);
	return frame;
}

static void folders(void)
{
	CHECK(!mkdir("tree", 0700));
	PreviewFrame f = folder("tree");
	CHECK(f.counted && !f.blocked && !f.partial && !f.files && !f.folders && !f.bytes);
	CHECK(!strcmp(f.access, "rwx------"));
	CHECK(!chmod("tree", 0755));
	CHECK(!strcmp(folder("tree").access, "rwxr-xr-x"));
	CHECK(!chmod("tree", 03755));
	CHECK(!strcmp(folder("tree").access, "rwxr-sr-t"));
	CHECK(!chmod("tree", 0700));
	CHECK(!mkdir("tree/dir", 0700) && !mkdir("tree/dir/sub", 0700));
	CHECK(!mkdir("tree/empty", 0700));
	make_file("tree/.hidden", "abc");
	make_file("tree/file", "12345");
	make_file("tree/dir/nested", "abcd");
	make_file("tree/dir/sub/large", "");
	CHECK(!truncate("tree/dir/sub/large", 1LL << 33));
	CHECK(!symlink("dir", "tree/link") && !mkfifo("tree/pipe", 0600));
	f = folder("tree");
	CHECK(f.counted && !f.blocked && !f.partial);
	CHECK(f.files == 2 && f.folders == 2 && f.bytes == (1ULL << 33) + 12);
	if (geteuid())
	{
		CHECK(!chmod("tree/dir", 0000));
		f = folder("tree");
		CHECK(f.partial && !f.blocked && f.bytes == 8);
		CHECK(folder("tree/dir").blocked);
		CHECK(!chmod("tree/dir", 0700));
	}
}

static void cancel_jobs(void)
{
	PreviewHost *jobs[16];
	for (int i = 0; i < 16; ++i)
		jobs[i] = start("test.y4m", 1);
	/* Two playing decoders still leave room for posters. */
	PreviewFrame f = receive(jobs[15]);
	CHECK(f.video && f.pixels && f.complete && !f.playing && f.waiting);
	for (int i = 14; i >= 0; --i)
		previewhost_close(jobs[i]);
	/* Cancelling older selections should let the last one start playing. */
	f = receive(jobs[15]);
	CHECK(f.playing && !f.waiting && f.pixels);
	previewhost_close(jobs[15]);
}

static void slow_folder(void)
{
	CHECK(!mkdir("slow", 0700) && !mkdir("slow/sub", 0700) && !mkdir("next", 0700));
	make_file("slow/file", "abc");
	make_file("slow/sub/stalled", "xyz");
	PreviewHost *job = open_job("slow", 0, 1);
	PreviewFrame f = wait_frame(job, 1);
	CHECK(!f.complete && f.counted && f.files == 1 && f.folders == 1);
	PreviewHost *queued = open_job("next", 0, 1);
	CHECK(!strcmp(still("notes.txt").text, "visible"));
	CHECK(!previewhost_poll(queued, &f));
	previewhost_close(job);
	f = receive(queued);
	CHECK(f.counted && !f.blocked && !f.bytes && !f.files && !f.folders);
	previewhost_close(queued);
}

static void mounted_share(void)
{
	make_file("never.txt", "hidden");
	CHECK(still("never.txt").blocked);
	make_file("notes.txt", "visible");
	CHECK(!strcmp(still("notes.txt").text, "visible"));
	CHECK(!mkdir("never", 0700) && folder("never").blocked);
	slow_folder();
	write_movie();
	PreviewHost *job = start("test.y4m", 1);
	PreviewFrame frame = receive(job);
	CHECK(frame.playing && frame.pixels);
	previewhost_close(job);
}

int main(int argc, char **argv)
{
	CHECK((argc == 3 || argc == 4) && argv[1][0] == '/');
	CHECK(!mkdir(argv[2], 0700) && !chdir(argv[2]));
	previewhost_init(argv[1]);
	if (argc == 4)
	{
		CHECK(!setenv("LD_PRELOAD", argv[3], 1));
		mounted_share();
	}
	else
	{
		movie();
		files();
		handed_over();
		folders();
		cancel_jobs();
	}
	previewhost_cleanup();
	CHECK(waitpid(-1, NULL, WNOHANG) < 0 && errno == ECHILD);
	puts("result: PASS");
	return 0;
}
