#!/usr/bin/env python3
"""linuxfonts-test.py <run directory>: checks of axrt/linuxfonts.py with the
fonts of the run directory (USERSYS/Fonts/TrueType: Bitstream Vera Sans and
Sans Mono, copied there by the runtime's buildusersys.sh) and its font
preferences. gsettings, fc-match and xrdb are replaced by functions that
answer as those programs would; nothing runs on the host. One line per
check, then "result: PASS" or "result: FAIL"."""
import os
import shutil
import struct
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import linuxfonts as lf  # noqa: E402

run_dir = sys.argv[1]
TT = os.path.join(run_dir, "USERSYS", "Fonts", "TrueType")
SANS, MONO = os.path.join(TT, "VeraSans.ttf"), os.path.join(TT, "VeraMono.ttf")
PREFS = os.path.join(run_dir, "USERSYS", "Prefs", "Env-Archive", "SYS", "font.prefs")
fails = 0


def check(name, ok, detail=""):
    global fails
    print(("PASS " if ok else "FAIL ") + name + (" (%s)" % (detail,) if detail != "" else ""))
    if not ok:
        fails += 1


def fake(answers):
    """A run_command that answers argv tuples from a dict (None: missing)."""
    calls = []

    def run(argv):
        calls.append(tuple(argv))
        for key, value in answers.items():
            if tuple(argv[:len(key)]) == key:
                return value(argv) if callable(value) else value
        return None
    run.calls = calls
    return run


def tags(otag):
    """(tag, data) pairs of an .otag file up to TAG_DONE."""
    out, i = [], 0
    while i + 8 <= len(otag):
        t, d = struct.unpack(">II", otag[i:i + 8])
        out.append((t, d))
        i += 8
        if t == 0:
            break
    return out


def fc_answers(argv):
    pattern = argv[-1]
    if pattern.startswith("Bitstream Vera Sans Mono"):
        return "%s\n0\n100\n" % MONO
    if pattern.startswith("Bitstream Vera Sans"):
        return "%s\n0\n\n" % SANS
    return None


DESKTOP = {
    ("gsettings", "get", "org.cinnamon.desktop.interface", "font-name"): "'Bitstream Vera Sans 10'\n",
    ("gsettings", "get", "org.gnome.desktop.interface", "monospace-font-name"): "'Bitstream Vera Sans Mono 10'\n",
    ("fc-match",): fc_answers,
    ("xrdb", "-query"): "Xft.dpi:\t96\n",
}

# Pango descriptions: the style words end the family, the size comes last
for desc, want in (
        ("Ubuntu 10", ("Ubuntu", [], 10.0)),
        ("Ubuntu Medium 10", ("Ubuntu", ["Medium"], 10.0)),
        ("DejaVu Sans Mono 10", ("DejaVu Sans Mono", [], 10.0)),
        ("Noto Sans Bold Italic 9.5", ("Noto Sans", ["Bold", "Italic"], 9.5)),
        ("Cantarell, Sans 11", ("Cantarell", [], 11.0)),
        ("Sans", ("Sans", [], 10.0))):
    got = lf.parse_pango(desc)
    check("Pango description %r" % desc, got == want, got)

# gsettings of the desktop in use; defaults without gsettings
run = fake(DESKTOP)
got = lf.desktop_fonts(run, {"XDG_CURRENT_DESKTOP": "X-Cinnamon"})
check("Cinnamon: interface font of its schema, fixed-width font of GNOME's",
      got == ("Bitstream Vera Sans 10", "Bitstream Vera Sans Mono 10"), got)
run = fake({("gsettings", "get", "org.mate.interface", "font-name"): "'Ubuntu 10'\n",
            ("gsettings", "get", "org.mate.interface", "monospace-font-name"): "'Monospace 10'\n"})
got = lf.desktop_fonts(run, {"XDG_CURRENT_DESKTOP": "MATE"})
check("MATE: fonts of org.mate.interface", got == ("Ubuntu 10", "Monospace 10"), got)
got = lf.desktop_fonts(fake({}), {})
check("no gsettings: Sans 10 and Monospace 10", got == ("Sans 10", "Monospace 10"), got)

# fontconfig: file, face (with the named instance of a variable font), spacing
run = fake({("fc-match",): "/f/Ubuntu[wdth,wght].ttf\n262144\n\n"})
got = lf.resolve("Ubuntu", ["Medium"], run)
check("fc-match pattern with the style words", run.calls[-1][-1] == "Ubuntu:style=Medium", run.calls[-1][-1])
check("fc-match index kept as the face of the .otag (named instance)", got == ("/f/Ubuntu[wdth,wght].ttf", 262144, False), got)
got = lf.resolve("DejaVu Sans Mono", [], fake({("fc-match",): "/f/m.ttf\n0\n100\n"}))
check("fc-match spacing 100 is fixed width", got == ("/f/m.ttf", 0, True), got)
check("no fontconfig: no font", lf.resolve("Sans", [], fake({})) is None)
check("DPI from Xft.dpi", lf.desktop_dpi(fake({("xrdb", "-query"): "Xft.dpi:\t120\n"})) == 120.0)
check("DPI 96 without xrdb", lf.desktop_dpi(fake({})) == 96.0)

# sizes: the YSize that reaches an em is the smallest one
sans, mono = lf.FontFile(SANS), lf.FontFile(MONO, 0, True)
for font, label in ((sans, "Vera Sans"), (mono, "Vera Sans Mono")):
    y = lf.ysize_for(font, 13)
    check("%s: YSize %d renders em 13, YSize %d less" % (label, y, y - 1),
          lf.engine_em(font, y) >= 13 and lf.engine_em(font, y - 1) < 13)
    padded, bounds = lf.padded_bounds(font, y)
    check("%s: one extra bitmap row without scaling the glyphs" % label,
          padded == y + 1 and lf.engine_em(font, padded, bounds) == lf.engine_em(font, y))

# FreeMono's exact 12:3 baseline split at 15 pixels becomes fractional if
# its bounds are simply rounded to the new bitmap height.
class FreeMonoMetrics:
    def upem(self):
        return 1000

    def ascender_descender(self):
        return 800, -200


font = FreeMonoMetrics()
padded, bounds = lf.padded_bounds(font, 15)
check("padding a 15-pixel FreeMono keeps its 15-pixel em",
      padded == 16 and lf.engine_em(font, padded, bounds) == 15)

# nominal width: the cell of the fixed font, wider than the space of the
# proportional one (its space would shrink every layout of DOpus)
sp = sans.advance(sans.glyph(0x20)) * 13 / sans.upem()
xs = lf.nominal_width(sans, 13)
check("proportional nominal width is a letter, not the space (%d px, space %.1f px)" % (xs, sp), xs > sp + 1)
cell = round(mono.advance(mono.glyph(ord("M"))) * 13 / mono.upem())
check("fixed width nominal width is the cell (%d px)" % cell, lf.nominal_width(mono, 13) == cell)
bad = [(x, y) for x in range(2, 20) for y in range(8, 40)
       if ((lf.space_width(x, y) * y) // 250) * 72 // 2540 != x]
check("OT_SpaceWidth gives tf_XSize exactly through bullet.c's integers", not bad, bad[:3])

# the .otag file
otag = lf.otag_bytes(sans, SANS, 0x40000, "Linux Desktop", 16, 13, sans.ascender_descender())
t = tags(otag)
d = dict(t)
check(".otag: OT_FileIdent first, the file length", t[0] == (lf.OT_FileIdent, len(otag)))
check(".otag: ends with TAG_DONE", t[-1] == (0, 0))
order = [k for k, _ in t]
check(".otag: face before the font file", order.index(lf.OT_Spec6_FaceNum) < order.index(lf.OT_Spec1_FontFile))
check(".otag: face index as given", d.get(lf.OT_Spec6_FaceNum) == 0x40000)
off = d[lf.OT_Spec1_FontFile]
check(".otag: font file as a ROOT: path", otag[off:].split(b"\0")[0] == b"ROOT:" + SANS.lstrip("/").encode())
off = d[lf.OT_AvailSizes]
n = struct.unpack(">H", otag[off:off + 2])[0]
sizes = struct.unpack(">%dH" % n, otag[off + 2:off + 2 + 2 * n])
check(".otag: sizes big-endian and with the YSize", 16 in sizes and list(sizes) == sorted(sizes), sizes)
off = d.get(lf.OT_Spec2_CodePage)
cp = struct.unpack("<256H", otag[off:off + 512]) if off else [0] * 256
check(".otag: ISO-8859-2 codepage in native byte order (0xA1 is U+0104, 0xB3 U+0142)",
      cp[0xA1] == 0x0104 and cp[0xB3] == 0x0142 and cp[0x41] == 0x41, (hex(cp[0xA1]), hex(cp[0xB3])))
check(".otag: proportional font not fixed", d.get(lf.OT_IsFixed) == 0)
check(".otag: fixed font fixed",
      dict(tags(lf.otag_bytes(mono, MONO, 0, "M", 17, 13, mono.ascender_descender()))).get(lf.OT_IsFixed) == 1)
ends = [v for k, v in t if k & lf._IND]
check(".otag: indirect data inside the file", all(len(t) * 8 <= v < len(otag) for v in ends))

# font.prefs: only names and sizes change
original = open(PREFS, "rb").read()
new = lf.prefs_with(original, {lf.FP_SYSFONT: ("Linux Monospace", 17), lf.FP_SCREENFONT: ("Linux Desktop", 16)})


def fonts_of(prefs):
    out, i = {}, 12
    while i + 8 <= len(prefs):
        cid, n = prefs[i:i + 4], struct.unpack(">I", prefs[i + 4:i + 8])[0]
        if cid == b"FONT":
            b = prefs[i + 8:i + 8 + n]
            out[struct.unpack(">H", b[14:16])[0]] = (b[28:].split(b"\0")[0].decode(),
                                                    struct.unpack(">H", b[24:26])[0], b[:24])
        i += 8 + n + (n & 1)
    return out


f_old, f_new = fonts_of(original), fonts_of(new)
check("font.prefs: system and screen fonts replaced",
      f_new[1][:2] == ("Linux Monospace.font", 17) and f_new[2][:2] == ("Linux Desktop.font", 16),
      {k: v[:2] for k, v in f_new.items()})
check("font.prefs: other types and the pens unchanged",
      f_new[0] == f_old[0] and f_new[1][2] == f_old[1][2] and len(new) == len(original))

# the whole: fonts and preferences written, AxRT's kept, the switch, failures
with tempfile.TemporaryDirectory() as tmp:
    sysdir = os.path.join(tmp, "USERSYS", "Prefs", "Env-Archive", "SYS")
    os.makedirs(sysdir)
    shutil.copy(PREFS, sysdir)
    prefs = os.path.join(sysdir, "font.prefs")
    env = {"XDG_CURRENT_DESKTOP": "X-Cinnamon"}
    log = open(os.devnull, "w")
    used = lf.apply(tmp, fake(DESKTOP), env, log)
    fonts = os.path.join(tmp, "USERSYS", "Fonts")
    check("desktop fonts in use", used)
    check("Linux Desktop and Linux Monospace written",
          all(os.path.exists(os.path.join(fonts, n)) for n in
              ("Linux Desktop.font", "Linux Desktop.otag", "Linux Monospace.font", "Linux Monospace.otag")))
    check("the .font file is an outline font header",
          open(os.path.join(fonts, "Linux Desktop.font"), "rb").read() == b"\x0f\x03\x00\x00")
    got = fonts_of(open(prefs, "rb").read())
    check("font.prefs names them", got[2][0] == "Linux Desktop.font" and got[1][0] == "Linux Monospace.font",
          {k: v[:2] for k, v in got.items()})
    check("AxRT's font.prefs kept", open(prefs + ".axrt", "rb").read() == original)
    switch = os.path.join(tmp, "USERSYS", "Prefs", "Env-Archive", "dopus")
    os.makedirs(switch)
    open(os.path.join(switch, "LinuxFonts"), "w").write("0\n")
    used = lf.apply(tmp, fake(DESKTOP), env, log)
    check("dopus/LinuxFonts 0: AxRT's font preferences back", not used and open(prefs, "rb").read() == original)
    open(os.path.join(switch, "LinuxFonts"), "w").write("1\n")
    check("dopus/LinuxFonts 1: desktop fonts again", lf.apply(tmp, fake(DESKTOP), env, log))
    os.remove(os.path.join(switch, "LinuxFonts"))
    used = lf.apply(tmp, fake({k: v for k, v in DESKTOP.items() if k[0] != "fc-match"}), env, log)
    check("no fontconfig: AxRT's font preferences stay", not used and open(prefs, "rb").read() == original)

print("result: %s" % ("PASS" if fails == 0 else "FAIL"))
sys.exit(1 if fails else 0)
