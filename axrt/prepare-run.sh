#!/usr/bin/env bash
# prepare-run.sh <AxRT work directory> <new output directory>
# SANITIZE=thread (or address) takes the binaries of that diagnostic build
# and makes run-dopus preload the sanitizer runtime.
set -euo pipefail
export LC_ALL=C.UTF-8
if [[ $# != 2 ]]; then
    echo "usage: $0 <AxRT work directory> <new output directory>" >&2
    exit 2
fi
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=$(realpath "$1")
output=$(realpath -m "$2")
case $output in
    *$'\n'*|*$'\r'*) echo "output path contains a line break" >&2; exit 2 ;;
esac
runtime=$work/alt-runtimelinux-x86_64-d/bin/runtimelinux-x86_64/AROS
sanitize=${SANITIZE:-}
case $sanitize in
    '') san_lib= ;;
    thread) san_lib=libtsan.so ;;
    address) san_lib=libasan.so ;;
    *) echo "SANITIZE must be thread or address" >&2; exit 2 ;;
esac
bin=$repo/source/bin.x86_64-axrt${sanitize:+-$sanitize}
if [[ -n $san_lib ]]; then
    # the runtime has to come first, before libaxrt, so it is preloaded
    san_lib=$(realpath -e "$(gcc -print-file-name=$san_lib)") || { echo "no $san_lib in gcc" >&2; exit 1; }
fi
for file in "$runtime/Development/lib/libaxrt-4.0.so" "$runtime/Libs/xadmaster.library" \
    "$work/AROS/arch/all-runtimelinux/boot/deb/libaxrt/buildusersys.sh" \
    "$repo/archive/basedata.lha" "$bin/DirectoryOpus" "$bin/dopus5.library"; do
    [[ -f $file ]] || { echo "missing: $file" >&2; exit 1; }
done
# A stale runtime can build and run here but fail on glibc 2.41 at the
# first dlopen. Check the ELF header before creating the run directory.
exec_lib=$runtime/boot/runtimelinux/Libs/exec.library
if ! readelf -lW "$exec_lib" | awk '$1 == "GNU_STACK" { ok = ($(NF-1) == "RW") } END { exit !ok }'; then
    echo "prepare-run: rebuild AxRuntime with a non-executable stack in $exec_lib" >&2
    exit 1
fi
# Keep user settings and existing installations out of the staging operation.
[[ ! -e $output && ! -L $output ]] || { echo "output already exists: $output" >&2; exit 1; }
mkdir -p "$output"
rsync -a --exclude Development "$runtime/" "$output/AXRTSYS/"
mkdir "$output/USERSYS" "$output/lib"
# jpeg.datatype uses the libjpeg ABI selected by its build headers. Mint
# and Debian ship different ABIs. Keep the matching library private to
# this datatype so GTK and other programs still use their system libraries.
jpeg=$output/AXRTSYS/Classes/DataTypes/jpeg.datatype
soname=$(patchelf --print-needed "$jpeg" | grep -E '^libjpeg\.so\.[0-9]+$') ||
    { echo "prepare-run: missing JPEG dependency of $jpeg" >&2; exit 1; }
library=$(gcc -print-file-name="$soname")
[[ $library == /* && -f $library && $(patchelf --print-soname "$library") == "$soname" ]] ||
    { echo "prepare-run: cannot locate $soname" >&2; exit 1; }
library=$(realpath -e "$library")
owner=$(dpkg-query -S "$library")
mkdir "$output/lib/jpeg"
cp -L "$library" "$output/lib/jpeg/$soname"
cp "/usr/share/doc/${owner%%:*}/copyright" "$output/lib/jpeg/copyright"
patchelf --set-rpath '$ORIGIN/../../../lib/jpeg' "$jpeg"
resolved=$(env -u LD_LIBRARY_PATH ldd "$jpeg" |
    sed -n 's/^[[:space:]]*libjpeg\.so\.[0-9]* => \(.*\) (0x[0-9a-fA-F]*)$/\1/p')
if [[ ! $resolved -ef $output/lib/jpeg/$soname ]]; then
    echo "prepare-run: $jpeg cannot find its private $soname" >&2
    exit 1
fi
bash -e "$work/AROS/arch/all-runtimelinux/boot/deb/libaxrt/buildusersys.sh" \
    "$runtime" "$work/AROS" "$output/USERSYS"
[[ -d $output/USERSYS/Locale ]] || { echo "AxRuntime needs the USERSYS fixes" >&2; exit 1; }
bsdtar -xf "$repo/archive/basedata.lha" -C "$output"
# The original full-colour Workbench AppIcon, including its alpha channel.
# AxRT reads these CARDINALs before creating any window on the Linux desktop.
PYTHONDONTWRITEBYTECODE=1 python3 - "$repo/archive/tools/magicwb_iconset.py" "$output" <<'PY'
import runpy
import struct
import sys
import zlib
from pathlib import Path

icons = runpy.run_path(sys.argv[1])
output = Path(sys.argv[2])
icon = (output / "DOpus5/Icons/AppIcon.info").read_bytes()
form = icon.find(b"FORM")
if form < 0 or icon[form + 8:form + 12] != b"ICON":
    raise SystemExit("AppIcon.info has no colour icon")
end = form + 8 + struct.unpack_from(">I", icon, form + 4)[0]
if end > len(icon):
    raise SystemExit("Truncated colour icon")
width = height = 0
for kind, offset, size in icons["chunks"](icon, form + 12, end):
    if offset + size > end:
        raise SystemExit("Truncated colour icon chunk")
    if kind == b"FACE" and size >= 2:
        width, height = (value + 1 for value in icon[offset:offset + 2])
    if kind == b"ARGB" and width and height:
        codec, length, _ = struct.unpack_from(">IIH", icon, offset)
        if size < 10 or codec != 1 or length + 11 != size:
            raise SystemExit("Invalid ARGB icon")
        expected = width * height * 4
        decoder = zlib.decompressobj()
        pixels = decoder.decompress(icon[offset + 10:offset + size], expected + 1)
        if not decoder.eof or len(pixels) != expected:
            raise SystemExit("Invalid ARGB pixel data")
        # File bytes are in ARGB order. X11 wants native CARDINAL words.
        argb = b"".join(pixels[i:i + 4][::-1] for i in range(0, expected, 4))
        (output / "window-icon.argb").write_bytes(struct.pack("<II", width, height) + argb)
        break
else:
    raise SystemExit("AppIcon.info has no ARGB image")
PY
# An active filetype takes a double-click before the Linux desktop does
# (Program/linux_launch.c). basedata.lha activates many (text, pictures,
# sounds, documents ...); on AxRT only those whose commands DOpus runs itself
# on files and devices of DOpus or the Amiga stay active (archives through
# XAD, fonts, versions, themes, group items, icons, the device menu), the
# others wait in the storage drawer. The active Picture filetype opens
# pictures with MultiView, which AxRT does not have.
filetypes=$output/DOpus5/Filetypes
storage=$(find "$output/DOpus5/Storage" -mindepth 1 -maxdepth 1 -type d -iname filetypes | head -n 1)
[[ -n $storage ]] || { echo "no DOpus5/Storage/Filetypes in basedata.lha" >&2; exit 1; }
mv "$filetypes/Picture" "$storage/Picture, MultiView"
for file in "$filetypes"/*; do
    case ${file##*/} in
        "All" | "All, Directories" | "Archive, XAD" | "Font" | "Version" | "DOpus5, Theme" | \
            "DOpus5, GroupItem" | "System, Icon" | "FileSystem, ALL") ;;
        *) mv -f "$file" "$storage/" ;;
    esac
done
# The archive entries of the User Menu run the AmigaDOS commands lha and lzx;
# on Linux they view and extract through XAD and pack with Linux programs
# (usermenu.py)
python3 "$repo/axrt/usermenu.py" "$output/DOpus5/Buttons/User Menu" > /dev/null
# On Linux an AmigaDOS instruction is a command line of the Linux shell; the
# stock ones that call Amiga programs (Ed, MultiView, Version, newshell) get
# their Linux counterparts, also in the filetypes waiting in storage
# (linuxconfig.py)
python3 "$repo/axrt/linuxconfig.py" "$output/DOpus5/Buttons/"* "$output/DOpus5/Filetypes/"* "$storage/"* > /dev/null
# The colours of the Linux package in its environments (envcolours.py)
for env_file in default workbench; do
    python3 -B "$repo/axrt/envcolours.py" "$output/DOpus5/Environment/$env_file"
done
# Render the shared AmigaGuide with the Linux-specific changes applied to a
# temporary copy. The bundle contains only the generated HTML for Linux.
(
    guide=$(mktemp)
    trap 'rm -f -- "$guide"' EXIT
    patch --silent --batch --forward --fuzz=0 --reject-file=- --output "$guide" \
        "$repo/documents/DOpus5.guide" "$repo/axrt/help/linux-guide.patch"
    python3 "$repo/axrt/guide2html.py" "$guide" "$output/DOpus5/Help/html/DOpus5" \
        "$repo/documents/DOpusM2_ARexx.guide" > /dev/null
)
python3 "$repo/axrt/guide2html.py" "$repo/documents/DOpusM2_ARexx.guide" "$output/DOpus5/Help/html/DOpusM2_ARexx" > /dev/null
mkdir -p "$output/DOpus5/Libs" "$output/DOpus5/Modules"
install -m 755 "$bin/DirectoryOpus" "$bin/DOpusRT5" "$bin/LoadDB" "$bin/viewfont" "$output/DOpus5/"
install -m 755 "$bin/dopus5.library" "$output/DOpus5/Libs/"
# the dialog helper of the library (dialogs of the Linux desktop, Library/linux_dialog.c)
install -m 755 "$bin/dopus-dialog" "$bin/dopus-thumbnail" "$bin/dopus-preview" "$output/DOpus5/"
install -m 755 "$bin/"*.module "$output/DOpus5/Modules/"
cp -a "$runtime/Development/lib/libaxrt-4.0.so" "$output/lib/"
install -m 755 "$repo/axrt/run-dopus.sh" "$output/run-dopus"
install -m 644 "$repo/axrt/session-client.py" "$output/session-client.py"
install -m 644 "$repo/axrt/linuxfonts.py" "$output/linuxfonts.py"
[[ -z $san_lib ]] || printf '%s\n%s\n' "$sanitize" "$san_lib" > "$output/sanitizer"
# The desktop entry for start at login, which run-dopus writes again when
# the directory moves
DOPUS_WRITE_AUTOSTART_ENTRY=1 "$output/run-dopus" ||
    { echo "prepare-run: no desktop entry $output/dopus5-axrt.desktop" >&2; exit 1; }
echo "Run: $output/run-dopus"
echo "Autostart: copy $output/dopus5-axrt.desktop to ~/.config/autostart/"
