#!/usr/bin/env python3
"""linuxconfig.py <file>...: the AmigaDOS instructions of the stock button
banks and filetypes of DOpus (basedata.lha) for Linux. On Linux an AmigaDOS
instruction is a command line of the Linux shell (Program/function_script.c),
so the stock ones that call Amiga programs become their Linux counterparts:

  Ed (edit)            the text editor of the desktop (default for text/plain)
  MultiView            xdg-open, the program of the desktop for the type
  Version FILE FULL    file
  newshell             the internal command Linux TERMINAL

The stock Archive, XAD double-click opens in the current lister and also
recognizes TAR and compressed streams that the Linux reader supports.

Ctrl+H shows or hides hidden files in a lister, as in the file managers of
Linux (Program/lister_idcmp.c), while no function has that key; the stock
HexRead button gives it up and keeps no key.

Only instructions with exactly the stock text change, so those a user wrote
stay; files that are no button bank or filetype (IFF FORM with FUNC chunks,
layout in usermenu.py) stay as they are. Prints the number of changed
instructions per changed file."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from usermenu import chunks  # noqa: E402

INST_COMMAND, INST_AMIGADOS = 0, 1
EDITOR = 'gtk-launch "$(xdg-mime query default text/plain)"'
NEW_FILE = 'f="%s"; touch -- "$f" && ' + EDITOR + ' "$f"'
LINUX = {
    "Ed {F}": (INST_AMIGADOS, 'set -- {F}; ' + EDITOR + ' "$@" || xdg-open "$1"'),
    "Ed {f}": (INST_AMIGADOS, 'f={f}; ' + EDITOR + ' "$f" || xdg-open "$f"'),
    "Ed {RsEnter filename to create new file:Untitled}":
        (INST_AMIGADOS, NEW_FILE % "{RsEnter filename to create new file:Untitled}"),
    "Ed {Rs Enter filename for the new file}":
        (INST_AMIGADOS, NEW_FILE % "{Rs Enter filename for the new file}"),
    "SYS:Utilities/MultiView {f} PUBSCREEN {Qs}": (INST_AMIGADOS, "xdg-open {f}"),
    "Version FILE FULL {f}": (INST_AMIGADOS, "file -- {f}"),
    "newshell": (INST_COMMAND, "Linux TERMINAL"),
}
FUNC_HEAD = 22  # CFG_FUNC before the instructions
FUNC_KEY = 12  # CFG_FUNC.code and CFG_FUNC.qual
FUNC_TYPE = 16  # CFG_FUNC.func_type
CTRL_H = struct.pack(">HH", 0x25, 0x0008)  # rawkey H, IEQUALIFIER_CONTROL
NO_KEY = struct.pack(">HH", 0xFFFF, 0)
DOUBLE_CLICK = b"\0\x02"
XAD_TYPE_NAME = b"Archive, XAD"
XAD_STOCK_PATTERN = b"#?.(7z|lha|lzh|lzx|rar|xz|zip)"
XAD_LINUX_PATTERN = b"#?.(7z|lha|lzh|lzx|rar|xz|zip|gz|gzip|tar|tgz|bz2|tbz|tbz2|txz|zst|tzst)"


def convert_func(chunk):
    """the FUNC chunk with stock instructions replaced, and their number"""
    out, pos, changed = bytearray(chunk[:FUNC_HEAD]), FUNC_HEAD, 0
    while pos < len(chunk):
        end = chunk.find(b"\0", pos)
        if end < 0 or end + 3 > len(chunk):
            return chunk, 0  # not the layout expected: leave it
        text, itype = chunk[pos:end], struct.unpack(">h", chunk[end + 1:end + 3])[0]
        new = LINUX.get(text.decode("latin-1")) if itype == INST_AMIGADOS else None
        if new:
            itype, text = new[0], new[1].encode("latin-1")
            changed += 1
        out += text + b"\0" + struct.pack(">h", itype)
        pos = end + 3
    return bytes(out), changed


def convert(path):
    data = open(path, "rb").read()
    if data[:4] != b"FORM" or len(data) < 12:
        return 0
    items, changed = chunks(data), 0
    body = data[8:12]
    xad_type = False
    for cid, chunk in items:
        if cid == b"TYPE":
            xad_type = (data[8:12] == b"OPUS" and
                        chunk[:32].split(b"\0", 1)[0] == XAD_TYPE_NAME and
                        chunk[32:40].split(b"\0", 1)[0] == b"XAD")
            if xad_type and XAD_STOCK_PATTERN + b"\xff" in chunk:
                chunk = chunk.replace(XAD_STOCK_PATTERN + b"\xff", XAD_LINUX_PATTERN + b"\xff", 1)
                changed += 1
        if cid == b"FUNC":
            if (xad_type and chunk[FUNC_TYPE:FUNC_TYPE + 2] == DOUBLE_CLICK and
                    chunk[FUNC_HEAD:] == b"XADOpen\0\0\0"):
                chunk = chunk[:FUNC_HEAD] + b"XADOpenInLister\0\0\0"
                changed += 1
            if chunk[FUNC_KEY:FUNC_KEY + 4] == CTRL_H and chunk[FUNC_HEAD:] == b"HexRead\0\0\0":
                chunk = chunk[:FUNC_KEY] + NO_KEY + chunk[FUNC_KEY + 4:]
                changed += 1
            chunk, n = convert_func(chunk)
            changed += n
        body += cid + struct.pack(">I", len(chunk)) + chunk + (b"\0" if len(chunk) & 1 else b"")
    if changed:
        open(path, "wb").write(b"FORM" + struct.pack(">I", len(body)) + body)
        print("linuxconfig.py: %s: %d instructions for Linux" % (path, changed))
    return changed


def main(paths):
    if not paths:
        sys.exit(__doc__)
    for path in paths:
        if os.path.isfile(path):
            convert(path)


if __name__ == "__main__":
    main(sys.argv[1:])
