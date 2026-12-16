#!/usr/bin/env python3
"""mountns.py: mounts or unmounts tmpfs file systems in the mount namespace of
DOpus, which run-tests.sh starts in a user and mount namespace of its own
(unshare --user --map-current-user --mount), as a desktop mounts a medium.

  mountns.py <pid> mount <dir>...    a tmpfs on each directory in turn
                                     (made first when missing); after
                                     --source <name>, the next ones have
                                     that source (a device file, as a disk)
  mountns.py <pid> umount <dir>...   unmounts each directory in turn
  mountns.py private-tmp <dir> <command>...
                                     runs a test with its own /tmp and shared X sockets
                                     inside unshare --user --map-current-user --mount --keep-caps

Takes the namespaces with setns() and mounts in this process: nsenter would
run the mount command, and running a program as a user other than root
drops the capabilities the user namespace gives."""
import ctypes
import os
import sys

libc = ctypes.CDLL(None, use_errno=True)
libc.mount.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_ulong, ctypes.c_char_p]
libc.umount2.argtypes = [ctypes.c_char_p, ctypes.c_int]


def check(result, what):
    if result != 0:
        sys.exit(f"mountns.py: {what}: {os.strerror(ctypes.get_errno())}")


if len(sys.argv) >= 4 and sys.argv[1] == "private-tmp":
    # Keep Xvfb's UNIX sockets visible in every namespace so they reserve
    # a display across the VM. Temporary DOpus files stay in the test's /tmp.
    private = os.fsencode(os.path.realpath(sys.argv[2]))
    if private in (b"/", b"/tmp") or private.startswith(b"/tmp/"):
        sys.exit("mountns.py: use a scratch directory outside /tmp")
    sockets = b"/tmp/.X11-unix"
    private_sockets = private + b"/.X11-unix"
    os.mkdir(private_sockets)
    ms_bind, ms_rec = 4096, 16384
    check(libc.mount(sockets, private_sockets, None, ms_bind, None), "share X sockets")
    check(libc.mount(private, b"/tmp", None, ms_bind | ms_rec, None), "mount private /tmp")
    # unshare keeps ambient namespace capabilities until the mounts finish.
    check(libc.prctl(47, 4, 0, 0, 0), "clear ambient capabilities")
    os.execvp(sys.argv[3], sys.argv[3:])


if len(sys.argv) < 4 or sys.argv[2] not in ("mount", "umount"):
    sys.exit(__doc__)
pid, action, dirs = sys.argv[1], sys.argv[2], sys.argv[3:]

for name, flag in (("user", os.CLONE_NEWUSER), ("mnt", os.CLONE_NEWNS)):
    fd = os.open(f"/proc/{pid}/ns/{name}", os.O_RDONLY)
    try:
        os.setns(fd, flag)
    except OSError as error:
        sys.exit(f"mountns.py: {name} namespace of {pid}: {error.strerror}")
    os.close(fd)
os.chdir("/")

source = b"dopus-test"
while dirs:
    path = dirs.pop(0)
    if path == "--source" and dirs and action == "mount":
        source = dirs.pop(0).encode()
    elif action == "mount":
        os.makedirs(path, exist_ok=True)
        check(libc.mount(source, path.encode(), b"tmpfs", 0, b"mode=0755,size=1m"), f"mount {path}")
    else:
        check(libc.umount2(path.encode(), 0), f"umount {path}")
