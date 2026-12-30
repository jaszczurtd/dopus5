#!/usr/bin/env python3
"""envflags.py <environment file> [+NAME|-NAME ...]: env_flags of a DOpus
environment file. Without changes it prints the names of the flags that are
on; +NAME turns one on, -NAME off (LINUX_FONTS, LINUX_FONTS_SET,
LINUX_FRAMES, LINUX_GTK, BACKDROP, AUTO_SNAPSHOT, LOOK_HARMONISED,
LOOK_BIT_MOVED, TERMINAL_CLOSE;
Program/dopus_config.h).

The flags are in the ENVR chunk (CFG_ENVR) at offset 2110, big-endian: the
file keeps the 68000 layout of two-byte alignment. The config version at
offset 2126 (small and positive) shows that the layout is the expected one;
otherwise nothing changes and the exit status is 2."""
import struct
import sys

FLAGS = {
    "BACKDROP": 1 << 1,
    "AUTO_SNAPSHOT": 1 << 8,
    "LOOK_BIT_MOVED": 1 << 20,
    "LOOK_HARMONISED": 1 << 21,
    "LINUX_GTK": 1 << 22,
    "LINUX_FRAMES": 1 << 27,
    "LINUX_FONTS_SET": 1 << 28,
    "LINUX_FONTS": 1 << 29,
    "TERMINAL_CLOSE": 1 << 30,
}
ENV_FLAGS, VERSION = 2110, 2126


def main(argv):
    if not argv:
        sys.exit(__doc__)
    path, changes = argv[0], argv[1:]
    data = bytearray(open(path, "rb").read())
    pos = 12
    while pos + 8 <= len(data):
        cid = bytes(data[pos:pos + 4])
        size = struct.unpack(">I", data[pos + 4:pos + 8])[0]
        if cid == b"ENVR":
            body = pos + 8
            if size < VERSION + 2 or not 0 < struct.unpack(">h", data[body + VERSION:body + VERSION + 2])[0] < 100:
                print("envflags: unexpected ENVR layout in %s" % path, file=sys.stderr)
                return 2
            flags = struct.unpack(">I", data[body + ENV_FLAGS:body + ENV_FLAGS + 4])[0]
            for change in changes:
                bit = FLAGS[change[1:]]
                flags = flags | bit if change[0] == "+" else flags & ~bit
            if changes:
                data[body + ENV_FLAGS:body + ENV_FLAGS + 4] = struct.pack(">I", flags)
                open(path, "wb").write(data)
            else:
                print(" ".join(n for n, b in sorted(FLAGS.items()) if flags & b))
            return 0
        pos += 8 + size + (size & 1)
    print("envflags: no ENVR chunk in %s" % path, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
