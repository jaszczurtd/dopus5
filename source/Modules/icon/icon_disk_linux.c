/* Directory Opus 5, AxRT (Linux) port. */
#define _DEFAULT_SOURCE
#include "icon_disk_linux.h"

#include <endian.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static time_t ext_created_time(int fd)
{
	/* Linux ext4 superblock, shared with ext2 and ext3. */
	unsigned char superblock[1024];
	uint16_t magic;
	uint32_t revision, seconds_low;
	uint64_t seconds;

	if (pread(fd, superblock, sizeof(superblock), 1024) != sizeof(superblock))
		return 0;
	memcpy(&magic, superblock + 0x38, sizeof(magic));
	memcpy(&revision, superblock + 0x4c, sizeof(revision));
	if (le16toh(magic) != 0xef53 || le32toh(revision) != 1)
		return 0;

	memcpy(&seconds_low, superblock + 0x108, sizeof(seconds_low));
	seconds = le32toh(seconds_low) | ((uint64_t)superblock[0x276] << 32);
	return (time_t)seconds;
}

void icon_linux_disk_date(const char *mountpoint, const char *device, const char *fstype, char *date, size_t size)
{
	struct stat mount, block;
	struct tm local;
	time_t created = 0;
	int fd;

	date[0] = 0;
	if ((strcmp(fstype, "ext2") && strcmp(fstype, "ext3") && strcmp(fstype, "ext4")) || strncmp(device, "/dev/", 5) ||
		stat(mountpoint, &mount) || stat(device, &block) || !S_ISBLK(block.st_mode) || block.st_rdev != mount.st_dev)
		return;

	fd = open(device, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0)
		return;
	if (!fstat(fd, &block) && S_ISBLK(block.st_mode) && block.st_rdev == mount.st_dev)
		created = ext_created_time(fd);
	close(fd);

	if (created && localtime_r(&created, &local) && !strftime(date, size, "%Y-%m-%d %H:%M:%S", &local))
		date[0] = 0;
}
