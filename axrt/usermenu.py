#!/usr/bin/env python3
"""usermenu.py <User Menu bank>: archive entries of the stock User Menu
(DOpus5:Buttons/User Menu of basedata.lha) for Linux.

The stock entries LHA add, LHA View, LHA Extract and LZX add run the AmigaDOS
commands lha and lzx, which neither AxRT nor a Linux system has (Linux has no
LZX packer at all). They become:

  View archive      XADOpen      (XAD reads LHA, LZX, zip, tar and more)
  Extract archive   XADExtract
  Pack tar.gz       Linux TERMINAL tar -czvf "<name>.tar.gz" "$@"
  Pack tar.xz       Linux TERMINAL tar -cJvf "<name>.tar.xz" "$@"
  Pack zip          Linux TERMINAL zip -r "<name>.zip" "$@"
  Pack 7z           Linux TERMINAL 7z a "<name>.7z" "$@"
  Pack lha          Linux TERMINAL lha a "<name>.lha" "$@"
  Checksums         Checksum     (MD5, SHA-1, SHA-256, SHA-512 in a window)

The Linux command runs the line in the source directory with the selected
files as its arguments ("$@"), so no file name passes through the shell as
text. The archive goes there under the name asked for (in double quotes:
a name may have spaces and apostrophes); the terminal shows the packer's
output, also when the packer is missing. A bank
whose archive entries are not the stock ones is left as it is. The file is an
IFF FORM EPUS: BTNW, then per button a BUTN chunk followed by one FUNC chunk
per function (Library/config_save.c).
"""
import struct
import sys

STOCK = {
    b"LHA add": b"lha -a -e -x a {d}{RsEnter archive name} {O}",
    b"LHA View": b"LHA v {f}",
    b"LHA Extract": b"lha -x -M x {f}",
    b"LZX add": b"lzx -r -e -x a {d}{RsEnter archive name} {O}",
}
ASK = b'"{RsEnter archive name}'
NEW = [
    (b"View archive", b"XADOpen", 0),
    (b"Extract archive", b"XADExtract", 0),
    (b"Pack tar.gz", b"Linux TERMINAL tar -czvf " + ASK + b'.tar.gz" "$@"', 0),
    (b"Pack tar.xz", b"Linux TERMINAL tar -cJvf " + ASK + b'.tar.xz" "$@"', 0),
    (b"Pack zip", b"Linux TERMINAL zip -r " + ASK + b'.zip" "$@"', 0),
    (b"Pack 7z", b"Linux TERMINAL 7z a " + ASK + b'.7z" "$@"', 0),
    (b"Pack lha", b"Linux TERMINAL lha a " + ASK + b'.lha" "$@"', 0),
    (b"Checksums", b"Checksum", 0),
]
INST_COMMAND = 0


def chunks(data):
    pos, out = 12, []
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack(">I", data[pos + 4:pos + 8])[0]
        out.append([cid, data[pos + 8:pos + 8 + size]])
        pos += 8 + size + (size & 1)
    return out


def label(butn):
    return butn[14:butn.index(b"\0", 14)]


def instruction(func):
    """first instruction string of a FUNC chunk (after the 22-byte CFG_FUNC)"""
    body = func[22:]
    return body[:body.index(b"\0")] if b"\0" in body else b""


def main(path):
    data = open(path, "rb").read()
    if data[:4] != b"FORM" or data[8:12] != b"EPUS":
        sys.exit("usermenu.py: %s is no button bank" % path)
    items = chunks(data)

    # Buttons: [BUTN chunk, FUNC chunks...]
    head, buttons, i = [], [], 0
    while i < len(items) and items[i][0] != b"BUTN":
        head.append(items[i])
        i += 1
    while i < len(items):
        button = [items[i]]
        i += 1
        while i < len(items) and items[i][0] == b"FUNC":
            button.append(items[i])
            i += 1
        buttons.append(button)

    names = [label(b[0][1]) for b in buttons]
    found = {n: b for n, b in zip(names, buttons) if n in STOCK}
    if len(found) != len(STOCK) or any(instruction(found[n][1][1]) != STOCK[n] for n in STOCK):
        print("usermenu.py: the archive entries are not the stock ones, bank left as it is")
        return 0

    # New entries in the place of the stock ones: one function each, with the
    # button and function headers of the stock LHA add entry
    lha = found[b"LHA add"]
    butn_head = bytearray(lha[0][1][:14])
    butn_head[6:8] = struct.pack(">h", 1)
    func_head = lha[1][1][:22]
    new_buttons = []
    for text, command, flags in NEW:
        fh = bytearray(func_head)
        fh[0:4] = struct.pack(">I", flags)
        new_buttons.append([[b"BUTN", bytes(butn_head) + text + b"\0\x01\0"],
                            [b"FUNC", bytes(fh) + command + b"\0" + struct.pack(">h", INST_COMMAND)]])
    first = names.index(b"LHA add")
    rest = [b for n, b in zip(names, buttons) if n not in STOCK]
    keep_before = [b for n, b in zip(names[:first], buttons[:first]) if n not in STOCK]
    result = keep_before + new_buttons + rest[len(keep_before):]

    body = b"EPUS"
    for cid, chunk in head + [c for b in result for c in b]:
        body += cid + struct.pack(">I", len(chunk)) + chunk + (b"\0" if len(chunk) & 1 else b"")
    open(path, "wb").write(b"FORM" + struct.pack(">I", len(body)) + body)
    print("usermenu.py: archive entries for Linux")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
