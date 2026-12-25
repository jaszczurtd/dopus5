#!/usr/bin/env python3
"""lha.py [--root <directory>] [--note <file> <bits> <comment>]... <archive>
<file>...: an LHA archive for the XAD tests (gui-scenario.sh), using paths
relative to --root if supplied. Each --note gives one of the files its AmigaOS
protection bits (a number) and a comment, as LhA of the Amiga stores them.
Method -lh0- (stored, no compression)
with level 0 headers, which every LHA reader takes; the file times are
those of the files (MS-DOS format, local time)."""
import argparse
import os
import struct
import sys
import time


def crc16(data):
    """CRC-16 of LHA (polynomial 0xA001, as in ARC)"""
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def dos_time(t):
    tm = time.localtime(t)
    return ((tm.tm_year - 1980) << 25 | tm.tm_mon << 21 | tm.tm_mday << 16 |
            tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec // 2)


def entry(path, root, bits=0x20, comment=""):
    data = open(path, "rb").read()
    name = (os.path.relpath(path, root) if root else os.path.basename(path)).encode("latin-1")
    if comment:
        name += b"\0" + comment.encode("latin-1")
    body = (b"-lh0-" + struct.pack("<IIIBBB", len(data), len(data), dos_time(os.path.getmtime(path)),
                                   bits, 0, len(name)) + name + struct.pack("<H", crc16(data)))
    return struct.pack("<BB", len(body), sum(body) & 0xFF) + body + data


def main(args):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root")
    parser.add_argument("--note", nargs=3, action="append", default=[])
    parser.add_argument("archive")
    parser.add_argument("files", nargs="+")
    options = parser.parse_args(args)
    notes = {path: (int(bits, 0), comment) for path, bits, comment in options.note}
    with open(options.archive, "wb") as out:
        for path in options.files:
            out.write(entry(path, options.root, *notes.get(path, ())))
        out.write(b"\0")


if __name__ == "__main__":
    main(sys.argv[1:])
