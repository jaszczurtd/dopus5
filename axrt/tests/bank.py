#!/usr/bin/env python3
"""bank.py <template bank> <new bank> <name> <x> <y> <width> <button>...:
a button bank with one column of buttons for the GUI tests, from the
chunks of a bank of the run directory (an IFF FORM EPUS, layout in
axrt/usermenu.py). Each button is "<label>|<flags>|<type>|<instruction>":
flags are the function flags (CFG_FUNC, Program/dopus_config.h, e.g. 1
output window, 2 output to file, 16 run async, 64 CD destination, 65536
wait for close), type the instruction type (0 command, 1 AmigaDOS).
The window opens at x, y with the given width, as tall as the buttons;
with the window flags of a template such as the Vertical bank (no
border), the centre of button n (from 0) is 13 + 12 * n below its top."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from usermenu import chunks  # noqa: E402

BTNW_POS = 32       # struct IBox after name[32]
BTNW_COLUMNS = 124  # after font_name[80], pad[3], font_size


def main(args):
    if len(args) < 7:
        sys.exit(__doc__)
    template, out, name = args[0], args[1], args[2].encode("latin-1")
    x, y, width = (int(v) for v in args[3:6])
    buttons = args[6:]
    items = chunks(open(template, "rb").read())
    btnw = next(bytearray(c) for i, c in items if i == b"BTNW")
    butn = next(c for i, c in items if i == b"BUTN")
    func = next(c for i, c in items if i == b"FUNC")

    btnw[0:32] = name[:31].ljust(32, b"\0")
    # 12 pixels a button and the drag bar, as the Vertical bank
    struct.pack_into(">hhhh", btnw, BTNW_POS, x, y, width, 12 * len(buttons) + 8)
    struct.pack_into(">HH", btnw, BTNW_COLUMNS, 1, len(buttons))
    body = b"EPUS" + b"BTNW" + struct.pack(">I", len(btnw)) + bytes(btnw) + (b"\0" if len(btnw) & 1 else b"")
    for spec in buttons:
        label, flags, itype, instruction = spec.split("|", 3)
        head = bytearray(butn[:14])
        struct.pack_into(">h", head, 6, 1)  # one function
        new_butn = bytes(head) + label.encode("latin-1") + b"\0\x01\0"
        fh = bytearray(func[:22])
        struct.pack_into(">I", fh, 0, int(flags))
        new_func = bytes(fh) + instruction.encode("latin-1") + b"\0" + struct.pack(">h", int(itype))
        for cid, chunk in ((b"BUTN", new_butn), (b"FUNC", new_func)):
            body += cid + struct.pack(">I", len(chunk)) + chunk + (b"\0" if len(chunk) & 1 else b"")
    open(out, "wb").write(b"FORM" + struct.pack(">I", len(body)) + body)


if __name__ == "__main__":
    main(sys.argv[1:])
