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
# Keep user settings and existing installations out of the staging operation.
[[ ! -e $output && ! -L $output ]] || { echo "output already exists: $output" >&2; exit 1; }
mkdir -p "$output"
rsync -a --exclude Development "$runtime/" "$output/AXRTSYS/"
mkdir "$output/USERSYS" "$output/lib"
bash -e "$work/AROS/arch/all-runtimelinux/boot/deb/libaxrt/buildusersys.sh" \
    "$runtime" "$work/AROS" "$output/USERSYS"
[[ -d $output/USERSYS/Locale ]] || { echo "AxRuntime needs the USERSYS fixes" >&2; exit 1; }
bsdtar -xf "$repo/archive/basedata.lha" -C "$output"
# The active Picture filetype opens pictures with MultiView, which AxRT does
# not have; stored, it leaves them to the Linux desktop's viewer (the
# default filetypes, Program/filetypes.c)
mv "$output/DOpus5/Filetypes/Picture" "$output/DOpus5/Storage/filetypes/Picture, MultiView"
mkdir -p "$output/DOpus5/Libs" "$output/DOpus5/Modules"
install -m 755 "$bin/DirectoryOpus" "$bin/DOpusRT5" "$bin/LoadDB" "$bin/viewfont" "$output/DOpus5/"
install -m 755 "$bin/dopus5.library" "$output/DOpus5/Libs/"
install -m 755 "$bin/"*.module "$output/DOpus5/Modules/"
cp -a "$runtime/Development/lib/libaxrt-4.0.so" "$output/lib/"
install -m 755 "$repo/axrt/run-dopus.sh" "$output/run-dopus"
install -m 644 "$repo/axrt/session-client.py" "$output/session-client.py"
[[ -z $san_lib ]] || printf '%s\n%s\n' "$sanitize" "$san_lib" > "$output/sanitizer"
exec_path=$output/run-dopus
exec_path=${exec_path//\\/\\\\}
exec_path=${exec_path//\"/\\\"}
exec_path=${exec_path//\$/\\\$}
exec_path=${exec_path//\`/\\\`}
exec_path=${exec_path//%/%%}
# Desktop Entry string escaping is applied after quoting the Exec argument.
exec_path=${exec_path//\\/\\\\}
# Keep the executable field free of field codes: GLib checks it before
# expanding %% in arguments, so a percent sign in its path would fail.
printf '[Desktop Entry]\nType=Application\nName=Directory Opus\nExec=/usr/bin/env "%s"\nTerminal=false\n' \
    "$exec_path" > "$output/dopus5-axrt.desktop"
echo "Run: $output/run-dopus"
echo "Autostart: copy $output/dopus5-axrt.desktop to ~/.config/autostart/"
