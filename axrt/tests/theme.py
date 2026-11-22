#!/usr/bin/env python3
"""Icon theme fixture for gui-mimeicons.sh and screen colour count.

  theme.py make <data dir>    writes <data dir>/icons/hicolor: index.theme and
                              one 48x48 PNG of a single colour per icon name
  theme.py png <file>         writes a 48x48 grey PNG (a picture file to show)
  theme.py count <xwd file>   prints "<icon name> <pixels>" for each colour of
                              those icons found in a screenshot (xwd -root)
"""
import struct
import sys
import zlib

SIZE = 48
# Colours that DOpus and AxRT do not use for anything else
ICONS = {
    'text-x-generic': (250, 10, 240),
    'image-x-generic': (10, 240, 20),
    'application-x-executable': (240, 200, 10),
    'application-x-generic': (10, 20, 250),
    'text-x-script': (200, 90, 10),
    'folder': (90, 10, 200),
}


def png(rgb):
    def chunk(kind, data):
        body = kind + data
        return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body) & 0xffffffff)
    row = b'\0' + bytes(rgb + (255,)) * SIZE
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', SIZE, SIZE, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(row * SIZE)) + chunk(b'IEND', b''))


def make(data):
    import os
    base = os.path.join(data, 'icons', 'hicolor')
    dirs = {'folder': 'places'}
    for sub in ('mimetypes', 'places'):
        os.makedirs(os.path.join(base, '48x48', sub), exist_ok=True)
    with open(os.path.join(base, 'index.theme'), 'w') as f:
        f.write('[Icon Theme]\nName=Hicolor\nComment=Test fixture\n'
                'Directories=48x48/mimetypes,48x48/places\n\n'
                '[48x48/mimetypes]\nSize=48\nContext=MimeTypes\nType=Threshold\n\n'
                '[48x48/places]\nSize=48\nContext=Places\nType=Threshold\n')
    for name, rgb in ICONS.items():
        with open(os.path.join(base, '48x48', dirs.get(name, 'mimetypes'), name + '.png'), 'wb') as f:
            f.write(png(rgb))


def count(path):
    d = open(path, 'rb').read()
    # XWD header: 25 big-endian 32-bit fields, then the window name
    h = struct.unpack('>25I', d[:100])
    header_size, width, height = h[0], h[4], h[5]
    bpp, bpl, ncolors = h[11], h[12], h[19]
    rmask, gmask, bmask = h[14], h[15], h[16]
    order = '<' if h[7] == 0 else '>'  # byte_order: 0 = LSBFirst
    if bpp != 32:
        sys.exit('theme.py: %d bits per pixel, only 32 is handled' % bpp)
    pix = d[header_size + ncolors * 12:]

    def shift(mask):
        return (mask & -mask).bit_length() - 1
    rs, gs, bs = shift(rmask), shift(gmask), shift(bmask)
    want = {((r << rs) | (g << gs) | (b << bs)): n for n, (r, g, b) in ICONS.items()}
    found = dict.fromkeys(ICONS, 0)
    mask = rmask | gmask | bmask
    for y in range(height):
        for (v,) in struct.iter_unpack(order + 'I', pix[y * bpl:y * bpl + width * 4]):
            n = want.get(v & mask)
            if n:
                found[n] += 1
    for n, c in found.items():
        print(n, c)


def grey(path):
    with open(path, 'wb') as f:
        f.write(png((128, 128, 128)))


if __name__ == '__main__':
    modes = {'make': make, 'png': grey, 'count': count}
    if len(sys.argv) != 3 or sys.argv[1] not in modes:
        sys.exit(__doc__)
    modes[sys.argv[1]](sys.argv[2])
