#!/usr/bin/env python3
"""envcolours.py <environment file>: gives a DOpus environment file the
colours of the Linux package: the user pens and their colours (Palette), the
pens and custom colours of the lister (Lister Colours) and the pens of icon
labels (Icon Display). prepare-run.sh runs it on the environments of the
package, DOpus5/Environment/default and workbench from
archive/basedata.lha.

The fields are in the ENVR chunk (CFG_ENVR, Include/libraries/dopus5.h),
big-endian in the 68000 layout of two-byte alignment. The file becomes
version 19 (CONFIG_VERSION_19), so that L_UpdateEnvironment() does not put
the default colours of the striped rows and of user pens 9-16 over these
(Library/config_default.c); from version 16 the only other step it skips
clears the clock format, which this does too. A file of another layout or
version stays as it was and the exit status is 2."""
import struct
import sys

ENVR_SIZE = 4834  # sizeof(CFG_ENVR)
VERSION, CLOCK_FORMAT = 2126, (3650, 80)

# RGB32 colours of the user pens 1-8 (palette[25..48]) and 9-16 (palette2)
USER_PENS = [
    (0xEFFFFFFF, 0xAFFFFFFF, 0x4FFFFFFF),
    (0x7FFFFFFF, 0x00000000, 0x7FFFFFFF),
    (0xFFFFFFFF, 0xFFFFFFFF, 0x00000000),
    (0xCFFFFFFF, 0x2FFFFFFF, 0x00000000),
    (0xFFFFFFFF, 0x8FFFFFFF, 0x00000000),
    (0xFFFFFFFF, 0x00000000, 0xFFFFFFFF),
    (0x9FFFFFFF, 0x6FFFFFFF, 0x3FFFFFFF),
    (0xFF000000, 0xFF000000, 0xFF000000),
    (0x35000000, 0x96000000, 0x96000000),
    (0xFFFFFFFF, 0x0FFFFFFF, 0x0FFFFFFF),
    (0x0FFFFFFF, 0xFFFFFFFF, 0x0FFFFFFF),
    (0x0FFFFFFF, 0x0FFFFFFF, 0x0FFFFFFF),
    (0xFFFFFFFF, 0x6FFFFFFF, 0x0FFFFFFF),
    (0xAFFFFFFF, 0xAFFFFFFF, 0xAFFFFFFF),
    (0x5FFFFFFF, 0x5FFFFFFF, 0x5FFFFFFF),
    (0xF6000000, 0xF6000000, 0xF6000000),
]
PALETTE, PALETTE2 = 12, 3730
# palette_count (on disk at most eight) and palette_count_extra
PEN_COUNTS = (308, ">hH", (8, 0))

# Text and background pens of the lister: 0-3 pens of the screen, 252-255
# its top four, 4 and up the user pens
PEN_PAIRS = {
    "source_col": (304, 1, 253),
    "dest_col": (306, 2, 252),
    "files_unsel": (1140, 1, 2),
    "files_sel": (1142, 2, 1),
    "dirs_unsel": (1144, 1, 2),
    "dirs_sel": (1146, 2, 3),
    "devices_col": (2118, 254, 2),
    "volumes_col": (2120, 1, 2),
    "gauge_col": (2128, 3, 3),
    "tooltip_col": (2154, 1, 2),
    "stripe_col": (2156, 1, 2),
}
# Pen, background pen and draw mode of icon labels, on the desktop and in
# windows
ICON_PENS = {"icon": (2130, (2, 1, 2)), "iconw": (2138, (1, 0, 0))}

# Custom colours, env_Colours[ENVCOL_*][text, background] in RGB32, and
# env_ColourFlag: bit n uses the custom text colour of element n, bit n + 16
# its background. Only the background of the striped rows (ENVCOL_STRIPE)
CUSTOM_COLOURS, CUSTOM_FLAGS, CUST_PENS = 632, 1016, 16
ENVCOL_STRIPE = 10
CUSTOM = {ENVCOL_STRIPE: ((0, 0, 0), (0xF3000000, 0xF3000000, 0xF3000000))}
FLAGS = 1 << (ENVCOL_STRIPE + CUST_PENS)

# Border colour of the background pictures, env_BackgroundBorderColour
BORDER = (3378, (0, 0, 0, 0))


def colour(body):
    """Puts the colours into the ENVR chunk body (a bytearray)."""
    for n, rgb in enumerate(USER_PENS):
        at = PALETTE + (25 + n * 3) * 4 if n < 8 else PALETTE2 + (n - 8) * 12
        struct.pack_into(">3I", body, at, *rgb)
    struct.pack_into(PEN_COUNTS[1], body, PEN_COUNTS[0], *PEN_COUNTS[2])
    for at, text, background in PEN_PAIRS.values():
        struct.pack_into(">2B", body, at, text, background)
    for at, values in ICON_PENS.values():
        struct.pack_into(">3B", body, at, *values)
    for element in range(CUST_PENS):
        text, background = CUSTOM.get(element, ((0, 0, 0), (0, 0, 0)))
        struct.pack_into(">6I", body, CUSTOM_COLOURS + element * 24, *text, *background)
    struct.pack_into(">I", body, CUSTOM_FLAGS, FLAGS)
    struct.pack_into(">4I", body, BORDER[0], *BORDER[1])


def environment_body(data):
    """Find a single ENVR and check every chunk, including odd-byte padding."""
    pos, body = 12, None
    while pos < len(data):
        if len(data) - pos < 8:
            return None
        cid, size = struct.unpack_from(">4sI", data, pos)
        pos += 8
        end = pos + size
        if cid == b"ENVR":
            # OpenEnvironment reads every ENVR, so a later copy would
            # silently replace the colours written to the first one.
            if body is not None or size != ENVR_SIZE:
                return None
            body = memoryview(data)[pos:end]
        pos = end + (size & 1)
    return body if pos == len(data) else None


def main(argv):
    if len(argv) != 1:
        sys.exit(__doc__)
    path = argv[0]
    data = bytearray(open(path, "rb").read())
    # an environment of the current schema, FORM EPUS, whose length is that
    # of the file
    if len(data) < 12 or data[:4] != b"FORM" or data[8:12] != b"EPUS" or \
            struct.unpack_from(">I", data, 4)[0] + 8 != len(data):
        print("envcolours: %s is no environment (FORM EPUS of the length of the file)" % path, file=sys.stderr)
        return 2
    chunk = environment_body(data)
    if chunk is None:
        print("envcolours: invalid chunks or missing unique ENVR in %s" % path, file=sys.stderr)
        return 2
    version = struct.unpack_from(">h", chunk, VERSION)[0]
    if not 16 <= version <= 19:
        print("envcolours: unexpected ENVR in %s (%d bytes, version %d)" % (path, len(chunk), version),
              file=sys.stderr)
        return 2
    colour(chunk)
    if version < 17:
        chunk[CLOCK_FORMAT[0]:CLOCK_FORMAT[0] + CLOCK_FORMAT[1]] = bytes(CLOCK_FORMAT[1])
    struct.pack_into(">h", chunk, VERSION, 19)
    open(path, "wb").write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
