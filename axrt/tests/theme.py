#!/usr/bin/env python3
"""Icon theme fixture for gui-mimeicons.sh and screen colour count.

  theme.py make <data dir>    writes <data dir>/icons/hicolor: index.theme and
                              one 48x48 PNG of a single colour per icon name,
                              and the theme dopus-test-alt (drive-harddisk
                              in another colour, the rest from hicolor)
  theme.py png <file>         writes a 48x48 grey PNG (a picture file to show)
  theme.py count <xwd file>   prints "<icon name> <pixels> <x> <y>" for each
                              colour of those icons found in a screenshot
                              (xwd -root), x y the middle of those pixels
                              ("- -" without any); the icons of
                              dopus-test-alt as "<icon name>@alt", the
                              selected state of each icon (icon.library
                              lightens a PNG without a selected image:
                              each channel c/2 + 128) as "<icon name>@selected"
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
    'user-home': (60, 170, 15),
    'folder-documents': (70, 120, 235),
    # devices of the desktop (Program/backdrop.c) and the program of a
    # desktop file (Icon=, gui-themeicons.sh)
    'drive-harddisk': (20, 230, 230),
    'drive-removable-media': (230, 120, 160),
    # the Trash of the desktop, empty and full (gui-trash.sh)
    'user-trash': (110, 230, 190),
    'user-trash-full': (230, 60, 60),
    # the corner of the assign icon in a device list (Program/linux_mime.c):
    # no channel at 0 or 255, so a wrong alpha byte changes the colour
    'emblem-symbolic-link': (40, 200, 130),
    'dopus-test-app': (130, 250, 60),
    # only as SVG: the dialog helper of the library draws it (dopus-dialog
    # --icon, Program/linux_mime_host.c)
    'dopus-test-svg': (200, 30, 90),
}
SVG_ONLY = ('dopus-test-svg',)
# a second theme for a change of the theme in the session
# (gui-themeicons.sh): the icons named here in colours of their own
ALT_THEME = 'dopus-test-alt'
ALT_ICONS = {
    'drive-harddisk': (250, 250, 120),
    'folder': (240, 160, 40),
}
PREVIEWS = {'preview': (22, 185, 184), 'preview-alt': (235, 32, 201)}


def png(rgb, width=SIZE, height=SIZE):
    def chunk(kind, data):
        body = kind + data
        return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body) & 0xffffffff)
    row = b'\0' + bytes(rgb + (255,)) * width
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(row * height)) + chunk(b'IEND', b''))


def make(data):
    import os
    base = os.path.join(data, 'icons', 'hicolor')
    dirs = {'folder': 'places', 'user-home': 'places', 'folder-documents': 'places',
            'user-trash': 'places', 'user-trash-full': 'places',
            'drive-harddisk': 'devices', 'drive-removable-media': 'devices',
            'dopus-test-app': 'apps', 'emblem-symbolic-link': 'emblems'}
    for sub in ('mimetypes', 'places', 'devices', 'apps', 'emblems'):
        os.makedirs(os.path.join(base, '48x48', sub), exist_ok=True)
    os.makedirs(os.path.join(base, 'scalable', 'apps'), exist_ok=True)
    with open(os.path.join(base, 'index.theme'), 'w') as f:
        f.write('[Icon Theme]\nName=Hicolor\nComment=Test fixture\n'
                'Directories=48x48/mimetypes,48x48/places,48x48/devices,48x48/apps,48x48/emblems,scalable/apps\n\n'
                '[48x48/mimetypes]\nSize=48\nContext=MimeTypes\nType=Threshold\n\n'
                '[48x48/places]\nSize=48\nContext=Places\nType=Threshold\n\n'
                '[48x48/devices]\nSize=48\nContext=Devices\nType=Threshold\n\n'
                '[48x48/emblems]\nSize=48\nContext=Emblems\nType=Threshold\n\n'
                '[48x48/apps]\nSize=48\nContext=Applications\nType=Threshold\n\n'
                '[scalable/apps]\nSize=48\nMinSize=8\nMaxSize=512\nContext=Applications\nType=Scalable\n')
    for name, rgb in ICONS.items():
        if name in SVG_ONLY:
            with open(os.path.join(base, 'scalable', 'apps', name + '.svg'), 'w') as f:
                f.write('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48">'
                        '<rect width="48" height="48" fill="#%02x%02x%02x"/></svg>\n' % rgb)
            continue
        with open(os.path.join(base, '48x48', dirs.get(name, 'mimetypes'), name + '.png'), 'wb') as f:
            f.write(png(rgb))
    # The GTK file chooser falls back to image-missing for icons outside
    # the fixture. Its icon painter requires that fallback to exist.
    with open(os.path.join(base, '48x48', 'mimetypes', 'image-missing.png'), 'wb') as f:
        f.write(png((128, 128, 128)))
    alt = os.path.join(data, 'icons', ALT_THEME)
    os.makedirs(os.path.join(alt, '48x48', 'devices'), exist_ok=True)
    os.makedirs(os.path.join(alt, '48x48', 'places'), exist_ok=True)
    with open(os.path.join(alt, 'index.theme'), 'w') as f:
        f.write('[Icon Theme]\nName=%s\nComment=Test fixture\nInherits=hicolor\n'
                'Directories=48x48/devices,48x48/places\n\n'
                '[48x48/devices]\nSize=48\nContext=Devices\nType=Threshold\n\n'
                '[48x48/places]\nSize=48\nContext=Places\nType=Threshold\n' % ALT_THEME)
    for name, rgb in ALT_ICONS.items():
        # A parent's PNG competes with the active theme's SVG for this name.
        with open(os.path.join(alt, '48x48', dirs[name], name + '.svg'), 'w') as f:
            f.write('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48">'
                    '<rect width="48" height="48" fill="#%02x%02x%02x"/></svg>\n' % rgb)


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
    colours = dict(ICONS)
    colours.update(PREVIEWS)
    colours.update({n + '@alt': rgb for n, rgb in ALT_ICONS.items()})
    colours.update({n + '@selected': tuple((c >> 1) + 128 for c in rgb) for n, rgb in ICONS.items()})
    want = {((r << rs) | (g << gs) | (b << bs)): n for n, (r, g, b) in colours.items()}
    found = {n: [0, 0, 0] for n in colours}  # pixels, sum of x, sum of y
    mask = rmask | gmask | bmask
    for y in range(height):
        for x, (v,) in enumerate(struct.iter_unpack(order + 'I', pix[y * bpl:y * bpl + width * 4])):
            n = want.get(v & mask)
            if n:
                f = found[n]
                f[0] += 1
                f[1] += x
                f[2] += y
    for n, (c, sx, sy) in found.items():
        print(n, c, *((sx // c, sy // c) if c else ('-', '-')))


def grey(path):
    with open(path, 'wb') as f:
        f.write(png((128, 128, 128)))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] in PREVIEWS:
        with open(sys.argv[2], 'wb') as f:
            f.write(png(PREVIEWS[sys.argv[1]], 96, 48))
        sys.exit(0)
    modes = {'make': make, 'png': grey, 'count': count}
    if len(sys.argv) != 3 or sys.argv[1] not in modes:
        sys.exit(__doc__)
    modes[sys.argv[1]](sys.argv[2])
