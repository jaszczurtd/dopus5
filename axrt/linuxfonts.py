#!/usr/bin/env python3
"""linuxfonts.py <run directory> [shared Environment]

run-dopus calls it before the runtime starts. It writes two outline fonts of
AxRT into USERSYS of the run directory, made from the font files of the host:

  Fonts/Linux Desktop.font    the interface font of the desktop
  Fonts/Linux Monospace.font  its fixed-width font

and names them in the font preferences of the runtime
(Prefs/Env-Archive/SYS/font.prefs, read by the runtime when a program
starts): Linux Desktop is the screen font (title bars, menus, requesters,
the bars of the listers), Linux Monospace the system default font (AxRT
takes only a fixed-width one there). Everything else in font.prefs stays as
AxRT has it; its own copy is kept as font.prefs.axrt.

The shared Environment provides the font switch when supplied. Otherwise,
the dopus/LinuxFonts variable in USERSYS/Prefs/Env-Archive controls it.
With the switch off, the script restores the font preferences of AxRT.

Where the fonts come from: gsettings of Cinnamon, MATE or GNOME (font-name
and monospace-font-name, a Pango description such as "Ubuntu Medium 10"),
otherwise "Sans 10" and "Monospace 10"; fontconfig (fc-match) names the file
and the face, also the named instance of a variable font; the size is the
size of the desktop in pixels at its DPI (Xft.dpi, otherwise 96).

An outline font of AxRT is a .font file of four bytes and an .otag file of
tags for diskfont.library and its freetype2 engine
(workbench/libs/diskfont/bullet.c, workbench/libs/freetype2):
big-endian (tag, data) pairs, the data of indirect tags after them. The
glyphs 0-255 map to Unicode through ISO-8859-2, so the Polish letters show.
If anything is missing (no fontconfig, no outline font file), the font
preferences of AxRT stay and the reason goes to standard error.
"""
import os
import re
import struct
import subprocess
import sys

DESKTOP_FONT = "Linux Desktop"
MONO_FONT = "Linux Monospace"
CODEPAGE = "iso8859_2"
SIZES = (8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24)

# diskfont/diskfonttag.h and freetype2/ftglyphengine.h
_L1, _L2, _IND = 0x80001000, 0x80002000, 0x8000
OT_FileIdent = _L1 | 0x01
OT_Engine = _L1 | _IND | 0x02
OT_Family = _L1 | _IND | 0x03
OT_YSizeFactor = _L1 | 0x11
OT_SpaceWidth = _L2 | 0x12
OT_IsFixed = _L2 | 0x13
OT_SerifFlag = _L1 | 0x14
OT_StemWeight = _L1 | 0x15
OT_SlantStyle = _L1 | 0x16
OT_HorizStyle = _L1 | 0x17
OT_SpaceFactor = _L2 | 0x18
OT_InhibitAlgoStyle = _L2 | 0x19
OT_AvailSizes = _L1 | _IND | 0x20
OT_SpecCount = _L1 | 0x100
OT_Spec1_FontFile = _L1 | _IND | 0x101
OT_Spec2_CodePage = _L1 | _IND | 0x102
OT_Spec4_Metric = _L1 | 0x104
OT_Spec5_BBox = _L1 | 0x105
OT_Spec6_FaceNum = _L1 | 0x106
METRIC_CUSTOM_BBOX = 5

# font.prefs: fp_Type of the FONT chunks (prefs/font.h)
FP_WBFONT, FP_SYSFONT, FP_SCREENFONT = 0, 1, 2

# Pango style words (pango_font_description_from_string): they end a
# description before its size, the family comes first
_STYLE_WORDS = {
    "thin", "ultra-light", "ultralight", "extra-light", "extralight", "light",
    "semi-light", "semilight", "demi-light", "demilight", "book", "regular",
    "normal", "medium", "semi-bold", "semibold", "demi-bold", "demibold",
    "bold", "ultra-bold", "ultrabold", "extra-bold", "extrabold", "heavy",
    "black", "ultra-heavy", "ultraheavy", "extra-heavy", "extraheavy",
    "italic", "oblique", "roman", "small-caps", "ultra-condensed",
    "extra-condensed", "condensed", "semi-condensed", "semi-expanded",
    "expanded", "extra-expanded", "ultra-expanded",
}


def run_command(argv):
    """Standard output of a program, or None if it is missing or fails."""
    try:
        res = subprocess.run(argv, capture_output=True, text=True, timeout=5)
    except (OSError, subprocess.SubprocessError):
        return None
    return res.stdout if res.returncode == 0 else None


def parse_pango(desc):
    """(family, style words, size in points) of a Pango font description."""
    words = desc.replace(",", " , ").split()
    size = 10.0
    if words and re.fullmatch(r"\d+(\.\d+)?", words[-1]):
        size = float(words.pop())
    styles = []
    while words and words[-1].lower() in _STYLE_WORDS:
        styles.insert(0, words.pop())
    family = " ".join(words).split(" , ")[0].strip(" ,") or "Sans"
    return family, styles, size


def desktop_fonts(run=run_command, environ=os.environ):
    """Pango descriptions of the interface and fixed-width fonts."""
    desktop = environ.get("XDG_CURRENT_DESKTOP", "").lower()
    if "cinnamon" in desktop:
        schemas = ["org.cinnamon.desktop.interface", "org.gnome.desktop.interface"]
    elif "mate" in desktop:
        schemas = ["org.mate.interface"]
    else:
        schemas = ["org.gnome.desktop.interface", "org.cinnamon.desktop.interface", "org.mate.interface"]

    def get(key, default):
        for schema in schemas:
            out = run(["gsettings", "get", schema, key])
            if out and out.strip().startswith("'"):
                value = out.strip().strip("'")
                if value:
                    return value
        return default

    return get("font-name", "Sans 10"), get("monospace-font-name", "Monospace 10")


def resolve(family, styles, run=run_command):
    """(file, face index, fixed width) of fontconfig's match, or None."""
    pattern = family + (":style=" + " ".join(styles) if styles else "")
    out = run(["fc-match", "-f", "%{file}\\n%{index}\\n%{spacing}\\n", pattern])
    if not out:
        return None
    lines = out.split("\n")
    if len(lines) < 2 or not lines[0]:
        return None
    try:
        index = int(lines[1] or 0)
    except ValueError:
        index = 0
    return lines[0], index, len(lines) > 2 and lines[2] == "100"


def desktop_dpi(run=run_command):
    out = run(["xrdb", "-query"]) or ""
    m = re.search(r"^Xft\.dpi:\s*(\d+(\.\d+)?)", out, re.M)
    return float(m.group(1)) if m else 96.0


class FontFile:
    """The tables of a TrueType or OpenType font (one face of a collection)."""

    def __init__(self, path, index=0, fixed=False):
        # fixed: fontconfig says the font is monospaced (spacing 100) even if
        # its post table does not
        self.fixed_hint = fixed
        with open(path, "rb") as f:
            self.data = f.read()
        base = 0
        if self.data[:4] == b"ttcf":
            count = struct.unpack(">I", self.data[8:12])[0]
            face = index & 0xFFFF
            if face >= count:
                raise ValueError("no face %d in %s" % (face, path))
            base = struct.unpack(">I", self.data[12 + 4 * face:16 + 4 * face])[0]
        n = struct.unpack(">H", self.data[base + 4:base + 6])[0]
        self.tables = {}
        for i in range(n):
            p = base + 12 + 16 * i
            tag, _, off, length = struct.unpack(">4sIII", self.data[p:p + 16])
            self.tables[tag.decode("latin-1")] = (off, length)
        if "glyf" not in self.tables and "CFF " not in self.tables and "CFF2" not in self.tables:
            raise ValueError("%s has no outlines" % path)

    def table(self, tag):
        off, length = self.tables[tag]
        return self.data[off:off + length]

    def upem(self):
        return struct.unpack(">H", self.table("head")[18:20])[0]

    def ascender_descender(self):
        return struct.unpack(">hh", self.table("hhea")[4:8])

    def fixed(self):
        return self.fixed_hint or (
            "post" in self.tables and struct.unpack(">I", self.table("post")[12:16])[0] != 0)

    def weight(self):
        return struct.unpack(">H", self.table("OS/2")[4:6])[0] if "OS/2" in self.tables else 400

    def glyph(self, code):
        cmap = self.table("cmap")
        n = struct.unpack(">H", cmap[2:4])[0]
        subtables = {}
        for i in range(n):
            pid, eid, off = struct.unpack(">HHI", cmap[4 + 8 * i:12 + 8 * i])
            subtables[(pid, eid)] = off
        for key in ((3, 10), (0, 4), (3, 1), (0, 3)):
            if key not in subtables:
                continue
            s = cmap[subtables[key]:]
            fmt = struct.unpack(">H", s[:2])[0]
            if fmt == 4:
                seg2 = struct.unpack(">H", s[6:8])[0]
                seg = seg2 // 2
                ends = struct.unpack(">%dH" % seg, s[14:14 + seg2])
                starts = struct.unpack(">%dH" % seg, s[16 + seg2:16 + 2 * seg2])
                deltas = struct.unpack(">%dh" % seg, s[16 + 2 * seg2:16 + 3 * seg2])
                ro = 16 + 3 * seg2
                offsets = struct.unpack(">%dH" % seg, s[ro:ro + seg2])
                for k in range(seg):
                    if starts[k] <= code <= ends[k]:
                        if offsets[k] == 0:
                            return (code + deltas[k]) & 0xFFFF
                        p = ro + 2 * k + offsets[k] + 2 * (code - starts[k])
                        g = struct.unpack(">H", s[p:p + 2])[0]
                        return (g + deltas[k]) & 0xFFFF if g else 0
                return 0
            if fmt == 12:
                groups = struct.unpack(">I", s[12:16])[0]
                for k in range(groups):
                    first, last, g = struct.unpack(">III", s[16 + 12 * k:28 + 12 * k])
                    if first <= code <= last:
                        return g + code - first
                return 0
        return 0

    def advance(self, glyph):
        hm = struct.unpack(">H", self.table("hhea")[34:36])[0]
        glyph = min(glyph, hm - 1)
        return struct.unpack(">H", self.table("hmtx")[4 * glyph:4 * glyph + 2])[0]


def engine_em(font, ysize, bounds=None):
    """The pixel em freetype2 renders at YSize using the vertical bounds."""
    upem = font.upem()
    asc, desc = bounds or font.ascender_descender()
    height = asc - desc
    alt = upem * ysize // height
    a = alt * asc // height
    d = alt * (-desc) // height
    return alt - (alt - a - d)


def ysize_for(font, em):
    """The smallest YSize whose pixel em reaches em."""
    for ysize in range(4, 256):
        if engine_em(font, ysize) >= em:
            return ysize
    return em


def padded_bounds(font, ysize):
    """Leave a pixel for low glyphs in the AxRT bitmap at the same em."""
    asc, desc = font.ascender_descender()
    padded = ysize + 1
    bounds = round(asc * padded / ysize), round(desc * padded / ysize)
    target = engine_em(font, ysize)
    if engine_em(font, padded, bounds) != target:
        # glyph.c rounds the ascent and descent down independently. A raw
        # em of target + 1 gives target when the split is fractional.
        units = font.upem() * padded
        low, high = units // (target + 2) + 1, units // (target + 1)
        if low <= high:
            height = min(high, max(low, bounds[0] - bounds[1]))
            top = round(asc * height / (asc - desc))
            if top * (target + 1) % height == 0:
                top += 1 if top < height else -1
            bounds = top, top - height
    if all(-32768 <= n <= 32767 for n in bounds) and engine_em(font, padded, bounds) == target:
        return padded, bounds
    return ysize, (asc, desc)


def nominal_width(font, em):
    """tf_XSize in pixels: the cell of a fixed-width font (bullet.c makes
    every cell that wide), the mean width of the lower-case letters of a
    proportional one (the unit of the layouts of DOpus, layout_routines.c;
    its own space would make every window too narrow)."""
    upem = font.upem()
    if font.fixed():
        widths = [font.advance(font.glyph(0x20))]
    else:
        widths = [font.advance(font.glyph(c)) for c in range(ord("a"), ord("z") + 1)]
    return max(1, round(sum(widths) / len(widths) * em / upem))


def space_width(xsize, ysize):
    """OT_SpaceWidth for which bullet.c computes tf_XSize = xsize at ysize:
    ((width * ysize) / 250) * 72 / 2540 in integers."""
    width = xsize * 250 * 2540 // (72 * ysize)
    while ((width * ysize) // 250) * 72 // 2540 < xsize:
        width += 1
    return width


def otag_bytes(font, path, index, family, ysize, em, bounds, codepage=CODEPAGE):
    """The .otag file of a font file for AxRT."""
    xsize = nominal_width(font, em)
    asc, desc = bounds
    tags = [
        (OT_Engine, b"freetype2\0"),
        (OT_Family, family.encode("latin-1") + b"\0"),
        (OT_YSizeFactor, 0x10001),
        (OT_SpaceWidth, space_width(xsize, ysize)),
        (OT_IsFixed, 1 if font.fixed() else 0),
        (OT_SerifFlag, 0),
        (OT_StemWeight, 0x90 if font.weight() >= 600 else 0x78),
        (OT_SlantStyle, 0),
        (OT_HorizStyle, 0x90),
        (OT_SpaceFactor, 0x10000),
        (OT_InhibitAlgoStyle, 3),
        (OT_SpecCount, 5),
        # before the file: OT_Spec1_FontFile opens it with the face set so far
        (OT_Spec6_FaceNum, index),
        (OT_Spec1_FontFile, ("ROOT:" + path.lstrip("/")).encode("latin-1") + b"\0"),
        (OT_Spec4_Metric, METRIC_CUSTOM_BBOX),
        (OT_Spec5_BBox, (asc << 16) | (desc & 0xFFFF)),
    ]
    if codepage:
        table = [ord(bytes([i]).decode(codepage, "replace")) for i in range(256)]
        # copied as it is into the engine (setinfoa.c): native byte order
        tags.append((OT_Spec2_CodePage, struct.pack("<256H", *table)))
    sizes = sorted(set(SIZES) | {ysize})
    tags.append((OT_AvailSizes, struct.pack(">H%dH" % len(sizes), len(sizes), *sizes)))
    header_len = 8 * (len(tags) + 2)
    pairs, data = [], b""
    for tag, value in tags:
        if tag & _IND:
            pairs.append((tag, header_len + len(data)))
            data += value + (b"\0" if len(value) & 1 else b"")
        else:
            pairs.append((tag, value))
    size = header_len + len(data)
    out = struct.pack(">II", OT_FileIdent, size)
    out += b"".join(struct.pack(">II", t, v & 0xFFFFFFFF) for t, v in pairs)
    return out + struct.pack(">II", 0, 0) + data


def write_font(fonts_dir, name, desc, dpi, run=run_command):
    """Writes <name>.font and <name>.otag for a Pango description; returns
    (YSize, file) or raises ValueError."""
    family, styles, points = parse_pango(desc)
    match = resolve(family, styles, run)
    if not match:
        raise ValueError("fontconfig found no font for %s" % desc)
    path, index, fixed = match
    font = FontFile(path, index, fixed)
    em = max(4, round(points * dpi / 72))
    ysize, bounds = padded_bounds(font, ysize_for(font, em))
    otag = otag_bytes(font, path, index, name, ysize, em, bounds)
    os.makedirs(fonts_dir, exist_ok=True)
    with open(os.path.join(fonts_dir, name + ".otag"), "wb") as f:
        f.write(otag)
    with open(os.path.join(fonts_dir, name + ".font"), "wb") as f:
        f.write(b"\x0f\x03\x00\x00")
    return ysize, path


def prefs_with(prefs, fonts):
    """font.prefs (an IFF FORM PREF) with the name and YSize of the FONT
    chunks whose fp_Type is in fonts ({type: (name, ysize)}) replaced."""
    out = bytearray(prefs)
    if out[:4] != b"FORM" or out[8:12] != b"PREF":
        raise ValueError("not a preferences file")
    i = 12
    while i + 8 <= len(out):
        cid = bytes(out[i:i + 4])
        n = struct.unpack(">I", out[i + 4:i + 8])[0]
        body = i + 8
        if cid == b"FONT" and n == 156:
            fp_type = struct.unpack(">H", out[body + 14:body + 16])[0]
            if fp_type in fonts:
                name, ysize = fonts[fp_type]
                out[body + 24:body + 26] = struct.pack(">H", ysize)
                out[body + 28:body + 156] = (name + ".font").encode("latin-1").ljust(128, b"\0")[:128]
        i = body + n + (n & 1)
    return bytes(out)


def environment_fonts(path):
    """Read the startup font switch from a shared DOpus Environment."""
    env_flags, config_version = 2110, 2126  # CFG_ENVR in the on-disk layout
    with open(path, "rb") as f:
        header = f.read(12)
        if header[:4] != b"FORM" or header[8:12] not in (b"OPUS", b"EPUS"):
            return None
        while len(chunk := f.read(8)) == 8:
            cid, size = struct.unpack(">4sI", chunk)
            if cid == b"ENVR" and size >= config_version + 2:
                data = f.read(config_version + 2)
                if len(data) != config_version + 2:
                    return None
                version, = struct.unpack_from(">h", data, config_version)
                if not 0 < version < 100:
                    return None
                flags, = struct.unpack_from(">I", data, env_flags)
                # An older Environment defaults to the Linux desktop fonts.
                return not (flags & (1 << 28)) or bool(flags & (1 << 29))
            f.seek(size + (size & 1), os.SEEK_CUR)
    return None


def enabled(usersys, environment=None):
    if environment:
        try:
            switch = environment_fonts(environment)
            if switch is not None:
                return switch
        except OSError:
            pass
    try:
        with open(os.path.join(usersys, "Prefs", "Env-Archive", "dopus", "LinuxFonts"), "rb") as f:
            return f.read().strip() not in (b"0", b"off", b"no")
    except OSError:
        return True


def apply(rundir, run=run_command, environ=os.environ, log=sys.stderr, environment=None):
    """Sets up the fonts in a run directory; returns True if the desktop
    fonts are in use."""
    usersys = os.path.join(rundir, "USERSYS")
    prefs = os.path.join(usersys, "Prefs", "Env-Archive", "SYS", "font.prefs")
    saved = prefs + ".axrt"
    if not os.path.exists(saved):
        if not os.path.exists(prefs):
            print("linuxfonts: no %s" % prefs, file=log)
            return False
        with open(prefs, "rb") as src, open(saved, "wb") as dst:
            dst.write(src.read())
    with open(saved, "rb") as f:
        original = f.read()
    new = original
    use = enabled(usersys, environment)
    if use:
        try:
            ui, mono = desktop_fonts(run, environ)
            dpi = desktop_dpi(run)
            fonts_dir = os.path.join(usersys, "Fonts")
            ui_size, _ = write_font(fonts_dir, DESKTOP_FONT, ui, dpi, run)
            mono_size, _ = write_font(fonts_dir, MONO_FONT, mono, dpi, run)
            new = prefs_with(original, {
                FP_WBFONT: (DESKTOP_FONT, ui_size),
                FP_SYSFONT: (MONO_FONT, mono_size),
                FP_SCREENFONT: (DESKTOP_FONT, ui_size),
            })
        except (OSError, ValueError, KeyError, struct.error) as err:
            print("linuxfonts: %s; the fonts of AxRT stay" % err, file=log)
            new, use = original, False
    with open(prefs, "wb") as f:
        f.write(new)
    return use


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    apply(sys.argv[1], environment=sys.argv[2] if len(sys.argv) == 3 else None)
