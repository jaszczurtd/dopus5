/* places-host: checks the mount table rules of Program/linux_places_host.h,
   a host program. DOpus does not look by itself at a place on a network
   share or an automount point (type autofs), where a look mounts the share
   or waits for its server and holds every file of DOpus meanwhile. A place
   takes the longest mount point it lies on, the later of two mounts at the
   same point (a share mounted over its automount point). A mounted local
   disk is looked at, also one mounted over an automount point. Prints
   "result: PASS" when every check passes. */
#include <stdio.h>
#include "host-fixture.h"
#include "linux_places_host.h"

static void quiet_lines(void)
{
	check(placeshost_quiet_mount("systemd-1 /mnt/nas autofs rw,relatime,fd=62,direct 0 0\n"),
		  "an automount point is quiet");
	check(placeshost_quiet_mount("//10.8.0.1/nas /mnt/nas cifs rw,soft 0 0\n"), "an SMB share is quiet");
	check(placeshost_quiet_mount("server:/export /mnt/nfs nfs4 rw 0 0\n"), "an NFS share is quiet");
	check(!placeshost_quiet_mount("/dev/sdb1 /mnt/data ext4 rw,relatime 0 0\n"), "a local disk is not quiet");
	check(!placeshost_quiet_mount("/dev/sdc1 /mnt/autofs ext4 rw 0 0\n"),
		  "a local disk mounted at a directory named autofs is not quiet");
	check(!placeshost_quiet_mount("tmpfs /run tmpfs rw 0 0\n"), "a file system in memory is not quiet");
	check(!placeshost_quiet_mount("autofsx /mnt/x autofsx rw 0 0\n"),
		  "another type that starts with autofs is not quiet");
	check(!placeshost_quiet_mount("broken"), "a line without a type is not quiet");
}

static void paths_in(void)
{
	check(placeshost_path_in("ROOT:mnt/nas", "ROOT:mnt/nas"), "a mount point lies on itself");
	check(placeshost_path_in("ROOT:mnt/nas/docs", "ROOT:mnt/nas"), "a directory below lies on the mount");
	check(!placeshost_path_in("ROOT:mnt/nas-l", "ROOT:mnt/nas"), "nas-l does not lie on nas");
	check(!placeshost_path_in("ROOT:mnt", "ROOT:mnt/nas"), "the parent does not lie on the mount");
	check(placeshost_path_in("ROOT:home/u", "ROOT:"), "every path of ROOT: lies on the root");
	check(placeshost_path_in("/home/u", "/"), "every host path lies on /");
	check(!placeshost_path_in("HOME:Documents", "ROOT:"), "a path of another volume does not");
	check(!placeshost_path_in("ROOT:x", ""), "an empty mount point holds nothing");
}

/* The mount table of a desktop with shares behind automount points: the
   quiet of each path after the whole table */
static const char *const table[][2] = {
	{"/dev/sda2 / ext4 rw 0 0\n", "/"},
	{"systemd-1 /mnt/nas autofs rw,fd=62,direct 0 0\n", "/mnt/nas"},
	{"//10.8.0.1/nas /mnt/nas cifs rw,soft 0 0\n", "/mnt/nas"},
	{"systemd-1 /mnt/garage autofs rw,fd=50,direct 0 0\n", "/mnt/garage"},
	{"/dev/sdb1 /mnt/data ext4 rw 0 0\n", "/mnt/data"},
	{"systemd-1 /mnt/usb autofs rw,fd=70,direct 0 0\n", "/mnt/usb"},
	{"/dev/sdc1 /mnt/usb ext4 rw 0 0\n", "/mnt/usb"},
	{"/dev/sdd1 /mnt/nas/local ext4 rw 0 0\n", "/mnt/nas/local"},
};

static int quiet_after_table(const char *path)
{
	int cover = -1, quiet = 0;

	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
		placeshost_cover(path, table[i][1], placeshost_quiet_mount(table[i][0]), &cover, &quiet);
	return quiet;
}

static void covers(void)
{
	check(quiet_after_table("/mnt/garage"), "an automount point nothing is mounted on is quiet");
	check(quiet_after_table("/mnt/garage/photos"), "a directory below it is quiet");
	check(quiet_after_table("/mnt/nas/docs"), "a share mounted over its automount point is quiet");
	check(!quiet_after_table("/mnt/usb/x"), "a local disk mounted over its automount point is not quiet");
	check(!quiet_after_table("/mnt/data/x"), "a local disk is not quiet");
	check(!quiet_after_table("/mnt/nas/local/x"), "a local disk mounted inside a share is not quiet");
	check(!quiet_after_table("/mnt/nas-l"), "a directory next to a share is not quiet");
	check(!quiet_after_table("/home/u/Documents"), "the home directory is not quiet");
}

int main(void)
{
	quiet_lines();
	paths_in();
	covers();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
