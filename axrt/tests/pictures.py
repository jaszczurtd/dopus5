#!/usr/bin/env python3
"""Pictures for gui-images.sh, without libraries beyond Python.

  pictures.py make <dir>      writes alpha.png (24x24 circle with a soft edge,
                              transparent corners), icon.png (24x24 triangle,
                              partly transparent sides, a PNG icon),
                              photo.ppm (24x24 gradient, for a JPEG) and
                              rgb.png (that gradient, a PNG without alpha)
  pictures.py find <screenshot.ppm> <picture.png|.ppm> <x0> <y0> <x1> <y1> [tolerance]
                              looks for the picture in that area of the
                              screenshot by its opaque pixels; prints
                              "<x> <y> <opaque> <worst> <clear> <colours> <part> <worst part>":
                              the position, the largest channel difference
                              of the opaque pixels, the number of fully
                              transparent pixels and of their colours on the
                              screen (one: the background), and the largest
                              difference of the partly transparent pixels
                              from their blend with that background
"""
import math
import re
import struct
import sys
import zlib


def write_png(path, width, height, pixels):
    """pixels: rows of (r, g, b, a), or of (r, g, b) for a PNG without alpha"""
    def chunk(kind, data):
        body = kind + data
        return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body) & 0xffffffff)
    raw = b''.join(b'\0' + bytes(c for p in row for c in p) for row in pixels)
    colour_type = 6 if len(pixels[0][0]) == 4 else 2
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, colour_type, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def read_png(path):
    """Only the PNGs of write_png(): 8-bit RGBA, filter 0"""
    data = open(path, 'rb').read()
    pos, idat, width, height = 8, b'', 0, 0
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b'IHDR':
            width, height = struct.unpack('>II', body[:8])
        elif kind == b'IDAT':
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    rows = []
    for y in range(height):
        line = raw[y * (width * 4 + 1) + 1:(y + 1) * (width * 4 + 1)]
        rows.append([tuple(line[x * 4:x * 4 + 4]) for x in range(width)])
    return width, height, rows


def read_ppm(path):
    data = open(path, 'rb').read()
    m = re.match(rb'P6\s+(\d+)\s+(\d+)\s+\d+\s', data)
    width, height, px = int(m.group(1)), int(m.group(2)), data[m.end():]
    return width, height, [[tuple(px[(y * width + x) * 3:(y * width + x) * 3 + 3]) + (255,)
                            for x in range(width)] for y in range(height)]


def make(d):
    alpha, icon, photo = [], [], []
    for y in range(24):
        a_row, i_row, p_row = [], [], []
        for x in range(24):
            r = math.hypot(x - 11.5, y - 11.5)
            a_row.append((220, 40 + x * 5, 30, 255 if r < 8 else (128 if r < 10 else 0)))
            half = (y - 2) / 2
            inside = 2 <= y < 22 and abs(x - 11.5) <= half + 0.5
            i_row.append((30, 160 + y * 3, 60, (255 if abs(x - 11.5) <= half - 1 else 96) if inside else 0))
            p_row.append((20 + x * 8, 60, 40 + y * 8))
        alpha.append(a_row)
        icon.append(i_row)
        photo.append(p_row)
    write_png(d + '/alpha.png', 24, 24, alpha)
    write_png(d + '/icon.png', 24, 24, icon)
    write_png(d + '/rgb.png', 24, 24, photo)
    with open(d + '/photo.ppm', 'wb') as f:
        f.write(b'P6\n24 24\n255\n' + bytes(c for row in photo for p in row for c in p))


def find(shot_path, pic_path, x0, y0, x1, y1, tol=0):
    sw, sh, shot = read_ppm(shot_path)
    pw, ph, pic = (read_png if pic_path.endswith('.png') else read_ppm)(pic_path)
    def diff(a, b):
        return max(abs(a[i] - b[i]) for i in range(3))
    opaque = [(x, y) for y in range(ph) for x in range(pw) if pic[y][x][3] == 255]
    clear = [(x, y) for y in range(ph) for x in range(pw) if pic[y][x][3] == 0]
    part = [(x, y) for y in range(ph) for x in range(pw) if 0 < pic[y][x][3] < 255]
    sample = opaque[::max(1, len(opaque) // 12)]
    for oy in range(y0, min(y1, sh - ph + 1)):
        for ox in range(x0, min(x1, sw - pw + 1)):
            if all(diff(shot[oy + y][ox + x], pic[y][x]) <= tol for x, y in sample):
                worst = max(diff(shot[oy + y][ox + x], pic[y][x]) for x, y in opaque)
                colours = sorted(set(shot[oy + y][ox + x] for x, y in clear))
                worst_part = 0
                if colours:
                    bg = colours[0]
                    for x, y in part:
                        a = pic[y][x][3] / 255
                        blend = tuple(round(pic[y][x][i] * a + bg[i] * (1 - a)) for i in range(3))
                        worst_part = max(worst_part, diff(shot[oy + y][ox + x], blend))
                print(ox, oy, len(opaque), worst, len(clear), len(colours), len(part), worst_part)
                return 0
    print('not found')
    return 1


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'make':
        make(sys.argv[2])
    elif len(sys.argv) in (8, 9) and sys.argv[1] == 'find':
        sys.exit(find(sys.argv[2], sys.argv[3], *map(int, sys.argv[4:])))
    else:
        sys.exit(__doc__)
