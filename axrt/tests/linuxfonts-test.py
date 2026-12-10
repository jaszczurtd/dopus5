#!/usr/bin/env python3
"""linuxfonts-test.py <run directory>: checks of axrt/linuxfonts.py with the
fonts of the run directory (USERSYS/Fonts/TrueType: Bitstream Vera Sans and
Sans Mono, copied there by the runtime's buildusersys.sh), its font
preferences and its dialog helper (DOpus5/dopus-dialog, which writes the
fonts; font-writer.c checks how). gsettings, fc-match and xrdb are replaced
by functions that answer as those programs would; only the helper runs.
One line per check, then "result: PASS" or "result: FAIL"."""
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
HELPER = os.path.join(run_dir, "DOpus5", "dopus-dialog")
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
    (HELPER, "--write-font"): lf.run_command,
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

# the helper writes the font from the file fontconfig names, at the size in
# points and the DPI of the desktop; its answer is the YSize
run = fake({("fc-match",): fc_answers, (HELPER, "--write-font"): "17\n"})
got = lf.write_font("/f", "Linux Desktop", "Bitstream Vera Sans 10.5", 120.0, HELPER, run)
check("write_font: the YSize the helper answers, the file of fontconfig", got == (17, SANS), got)
check("write_font: helper arguments",
      run.calls[-1] == (HELPER, "--write-font", "/f", "Linux Desktop", SANS, "0", "0", "10.5", "120.0"),
      run.calls[-1])
run = fake({("fc-match",): fc_answers, (HELPER, "--write-font"): None})
try:
    lf.write_font("/f", "M", "Bitstream Vera Sans Mono 10", 96.0, HELPER, run)
    check("write_font: a helper that fails is an error", False)
except ValueError:
    check("write_font: a helper that fails is an error", True)
check("write_font: a monospaced match is fixed for the helper", run.calls[-1][6] == "1", run.calls[-1])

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
    used = lf.apply(tmp, fake(DESKTOP), env, log, helper=HELPER)
    fonts = os.path.join(tmp, "USERSYS", "Fonts")
    check("desktop fonts in use", used)
    check("Linux Desktop and Linux Monospace written",
          all(os.path.exists(os.path.join(fonts, n)) for n in
              ("Linux Desktop.font", "Linux Desktop.otag", "Linux Monospace.font", "Linux Monospace.otag")))
    check("the .font file is an outline font header",
          open(os.path.join(fonts, "Linux Desktop.font"), "rb").read() == b"\x0f\x03\x00\x00")
    otag = open(os.path.join(fonts, "Linux Desktop.otag"), "rb").read()
    check("the .otag names the file of the desktop font", (b"ROOT:" + SANS.lstrip("/").encode() + b"\0") in otag)
    got = fonts_of(open(prefs, "rb").read())
    check("font.prefs names them", got[2][0] == "Linux Desktop.font" and got[1][0] == "Linux Monospace.font",
          {k: v[:2] for k, v in got.items()})
    check("font.prefs: the YSizes of the helper (Vera at 10 points and 96 DPI: 18)",
          got[2][1] == 18 and got[1][1] == 18, {k: v[:2] for k, v in got.items()})
    check("AxRT's font.prefs kept", open(prefs + ".axrt", "rb").read() == original)
    switch = os.path.join(tmp, "USERSYS", "Prefs", "Env-Archive", "dopus")
    os.makedirs(switch)
    open(os.path.join(switch, "LinuxFonts"), "w").write("0\n")
    used = lf.apply(tmp, fake(DESKTOP), env, log, helper=HELPER)
    check("dopus/LinuxFonts 0: AxRT's font preferences back", not used and open(prefs, "rb").read() == original)
    open(os.path.join(switch, "LinuxFonts"), "w").write("1\n")
    check("dopus/LinuxFonts 1: desktop fonts again", lf.apply(tmp, fake(DESKTOP), env, log, helper=HELPER))
    os.remove(os.path.join(switch, "LinuxFonts"))
    used = lf.apply(tmp, fake({k: v for k, v in DESKTOP.items() if k[0] != "fc-match"}), env, log, helper=HELPER)
    check("no fontconfig: AxRT's font preferences stay", not used and open(prefs, "rb").read() == original)
    used = lf.apply(tmp, fake(DESKTOP), env, log, helper=os.path.join(tmp, "no-helper"))
    check("no helper: AxRT's font preferences stay", not used and open(prefs, "rb").read() == original)

print("result: %s" % ("PASS" if fails == 0 else "FAIL"))
sys.exit(1 if fails else 0)
