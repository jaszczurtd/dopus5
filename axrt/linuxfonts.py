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

The fonts are written by the dialog helper of DOpus (DOpus5/dopus-dialog
--write-font, Library/linux_font_writer.c), which also makes the fonts the
font fields of DOpus choose: an outline font of AxRT is a .font file of
four bytes and an .otag file of tags for diskfont.library and its freetype2
engine. If anything is missing (no fontconfig, no outline font file, no
helper), the font preferences of AxRT stay and the reason goes to standard
error.
"""
import os
import re
import struct
import subprocess
import sys

DESKTOP_FONT = "Linux Desktop"
MONO_FONT = "Linux Monospace"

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


def write_font(fonts_dir, name, desc, dpi, helper, run=run_command):
    """Writes <name>.font and <name>.otag for a Pango description with the
    dialog helper; returns (YSize, file) or raises ValueError."""
    family, styles, points = parse_pango(desc)
    match = resolve(family, styles, run)
    if not match:
        raise ValueError("fontconfig found no font for %s" % desc)
    path, index, fixed = match
    out = run([helper, "--write-font", fonts_dir, name, path, str(index), "1" if fixed else "0",
               repr(float(points)), repr(float(dpi))])
    if not out or not out.strip().isdigit():
        raise ValueError("%s made no font of %s" % (helper, path))
    return int(out), path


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


def apply(rundir, run=run_command, environ=os.environ, log=sys.stderr, environment=None, helper=None):
    """Sets up the fonts in a run directory; returns True if the desktop
    fonts are in use. helper: the dialog helper, by default the one of the
    run directory."""
    helper = helper or os.path.join(rundir, "DOpus5", "dopus-dialog")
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
            ui_size, _ = write_font(fonts_dir, DESKTOP_FONT, ui, dpi, helper, run)
            mono_size, _ = write_font(fonts_dir, MONO_FONT, mono, dpi, helper, run)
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
