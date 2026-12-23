#!/usr/bin/env bash
# make-deb.sh [--work <dir>] [--out <dir>] [--clean-runtime]
#             [--ports-sources <dir>]
# The Debian package of Linux Opus (amd64), from this repository in one go:
# the build dependencies (apt installs the missing ones, through sudo unless
# root), AxRuntime from the submodule third_party/AxRuntime and DOpus5
# (build-all.sh, whose log goes to <work>/logs/build-all.log), the package,
# a check of it. The last line is the status, "make-deb: PASS <package>" or
# "make-deb: FAIL (<step>) ...", and the exit status 0 or 1.
#
#   --work           AxRuntime work directory (default $WORK or ~/axrt-work).
#                    A runtime built there from the same submodule files is
#                    kept; DOpus5 is always built clean
#   --out            directory of the package (default <work>/deb)
#   --clean-runtime  build the runtime again also when it could be kept
#   --ports-sources  as in build-all.sh
#
# The package installs the run directory of prepare-run.sh in
# /usr/lib/linux-opus; the command linux-opus (run-dopus) runs it from a
# directory of each user's own, since DOpus and the runtime write into the
# directory they run from. Install it with apt, which brings the libraries:
#   sudo apt install ./linux-opus_<version>_amd64.deb
# The package version comes from axrt/version (LINUX_OPUS_VERSION) and the
# release tags linux-opus-v*: 0.1-1 on the commit tagged linux-opus-v0.1,
# 0.1+3.g1234abc-1 three commits later, 0.0+git.1234abc-1 before the first
# tag, with .dirty when the tree differs from its commit, and
# <version>+local.<build time>-1 outside a git checkout; each sorts after the
# one before. A commit tagged linux-opus-v* must carry that version in
# axrt/version, else the script stops. VERSION sets the whole Debian version
# instead, DEB_MAINTAINER the maintainer as "Name <address>" (default:
# user.name and user.email of the git configuration, else the user and
# host), SOURCE_DATE_EPOCH the build time.
set -euo pipefail
export LC_ALL=C.UTF-8
umask 022
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=${WORK:-$HOME/axrt-work}
out=
build_args=(--install-missing --reuse-runtime)
while [[ $# -gt 0 ]]; do
    case $1 in
    --work) work=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    --clean-runtime) build_args=(--install-missing); shift ;;
    --ports-sources) build_args+=("$1" "$(realpath -e "$2")"); shift 2 ;;
    *) echo "make-deb: unknown argument $1" >&2; exit 2 ;;
    esac
done
work=$(realpath -m "$work")
out=$(realpath -m "${out:-$work/deb}")
name=linux-opus

# The status line on every exit
phase="start"
stage=
deb=
finish() {
    local status=$?
    [[ -n $stage ]] && rm -rf -- "$stage"
    if [[ $status == 0 ]]; then
        echo "make-deb: PASS $deb"
    else
        echo "make-deb: FAIL ($phase)${log:+, log: $log}"
    fi
}
trap finish EXIT
log=

phase="build"
mkdir -p "$work/logs"
log=$work/logs/build-all.log
echo "make-deb: dependencies, AxRuntime and DOpus5 (build-all.sh, log $log)"
WORK=$work "$repo/axrt/build-all.sh" "${build_args[@]}" > "$log" 2>&1 ||
    { tail -n 20 "$log"; exit 1; }
log=

phase="package"
for tool in dpkg-deb dpkg-shlibdeps python3 gzip; do
    command -v "$tool" > /dev/null || { echo "make-deb.sh needs $tool" >&2; exit 1; }
done
epoch=${SOURCE_DATE_EPOCH:-$(date +%s)}
release=$(sed -n 's/^LINUX_OPUS_VERSION=\([0-9][0-9.]*\)$/\1/p' "$repo/axrt/version")
[[ $release =~ ^[0-9]+\.[0-9]+$ ]] || { echo "make-deb: no LINUX_OPUS_VERSION in axrt/version" >&2; exit 1; }
if git -C "$repo" rev-parse --git-dir > /dev/null 2>&1; then
    # A release tag has to name the version in axrt/version
    tag=$(git -C "$repo" describe --tags --exact-match --match 'linux-opus-v[0-9]*' 2> /dev/null || true)
    if [[ -n $tag && ${tag#linux-opus-v} != "$release" ]]; then
        echo "make-deb: the commit is tagged $tag, but axrt/version says $release" >&2
        exit 1
    fi
    described=$(git -C "$repo" describe --tags --match 'linux-opus-v[0-9]*' 2> /dev/null || true)
    if [[ -n $tag ]]; then
        upstream=$release
    elif [[ $described =~ ^linux-opus-v([0-9.]+)-([0-9]+)-g([0-9a-f]+)$ ]]; then
        upstream=${BASH_REMATCH[1]}+${BASH_REMATCH[2]}.g${BASH_REMATCH[3]}
    else
        upstream=$release+git.$(git -C "$repo" rev-parse --short HEAD)
    fi
    # local changes, also in the submodule, make another package
    git -C "$repo" diff --quiet HEAD -- || upstream=$upstream.dirty
else
    upstream=$release+local.$(date -u -d "@$epoch" +%Y%m%d%H%M)
fi
version=${VERSION:-$upstream-1}
[[ $version =~ ^[0-9][A-Za-z0-9.+~]*(-[A-Za-z0-9.+~]+)?$ ]] || { echo "not a Debian version: $version" >&2; exit 1; }
maintainer=${DEB_MAINTAINER:-}
if [[ -z $maintainer ]]; then
    user=$(git -C "$repo" config user.name 2> /dev/null || true)
    address=$(git -C "$repo" config user.email 2> /dev/null || true)
    if [[ -n $user && -n $address ]]; then
        maintainer="$user <$address>"
    else
        maintainer="$(id -un) <$(id -un)@$(hostname)>"
    fi
fi
[[ $maintainer =~ ^[^\<\>]+\ \<[^\<\>@\ ]+@[^\<\>\ ]+\>$ ]] ||
    { echo "set DEB_MAINTAINER to \"Name <address>\"" >&2; exit 1; }

stage=$(mktemp -d)
pkg=$stage/debian/$name
lib=$pkg/usr/lib/$name
doc=$pkg/usr/share/doc/$name
mkdir -p "$pkg/usr/lib" "$pkg/usr/bin" "$pkg/usr/share/applications" "$pkg/usr/share/man/man1" \
    "$doc/axruntime" "$pkg/DEBIAN"

"$repo/axrt/prepare-run.sh" "$work" "$lib" > "$stage/prepare-run.log" 2>&1 ||
    { tail -n 20 "$stage/prepare-run.log" >&2; echo "make-deb.sh: prepare-run.sh failed" >&2; exit 1; }
# the autostart entry of a run directory names its absolute path
rm -f -- "$lib/dopus5-axrt.desktop"
# the version tells run-dopus when to copy the program again
printf '%s %s\n' "$name" "$version" > "$lib/installed"
ln -s "../lib/$name/run-dopus" "$pkg/usr/bin/$name"

cat > "$pkg/usr/share/applications/$name.desktop" << EOF
[Desktop Entry]
Type=Application
Name=Linux Opus
GenericName=File Manager
Comment=File manager with the look and feel of AmigaOS
Exec=$name %U
TryExec=$name
Icon=$name
Terminal=false
Categories=System;FileTools;FileManager;
MimeType=inode/directory;
EOF

# The window icon (CARDINALs of native byte order, prepare-run.sh) as a PNG,
# in the icon theme when it is square
size=$(python3 -I - "$lib/window-icon.argb" "$stage/$name.png" << 'PY'
import struct
import sys
import zlib

data = open(sys.argv[1], "rb").read()
width, height = struct.unpack_from("<II", data)
pixels = data[8:]
if len(pixels) != width * height * 4:
    raise SystemExit("window-icon.argb: wrong size")
rows = b"".join(
    b"\0" + b"".join(pixels[p + 2:p + 3] + pixels[p + 1:p + 2] + pixels[p:p + 1] + pixels[p + 3:p + 4]
                     for p in range(y * width * 4, (y + 1) * width * 4, 4))
    for y in range(height))

def chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
open(sys.argv[2], "wb").write(png)
print(f"{width}x{height}")
PY
)
case $size in
    32x32 | 48x48 | 64x64 | 128x128 | 256x256) icons=$pkg/usr/share/icons/hicolor/$size/apps ;;
    *) icons=$pkg/usr/share/pixmaps ;;
esac
mkdir -p "$icons"
mv "$stage/$name.png" "$icons/"

cat > "$stage/$name.1" << EOF
.TH LINUX-OPUS 1 "$(date -u -d "@$epoch" +%Y-%m-%d)" "Linux Opus $version" "User Commands"
.SH NAME
linux-opus \- file manager with the look and feel of AmigaOS
.SH SYNOPSIS
.B linux-opus
.RI [ arguments ]
.RI [ path ...]
.RB [ \-\-open
.IR path ]
.RB [ \-\-show
.IR path ]
.RB [ \-\-command
.IR command ]
.SH DESCRIPTION
Linux Opus is the Linux port of the dopus5 file manager. It runs the
program through a build of AxRuntime installed with it, in an X11 session.
The arguments go to the program, for example
.BR ENVIRONMENT= name .
.PP
A path or a file: URI opens a folder in a new lister, or shows a file
selected in a lister of its folder;
.B \-\-open
and
.B \-\-show
choose which, and
.B \-\-command
runs a command of Linux Opus, as Execute Command does. When Linux Opus runs
already, it takes them and the command ends; else they wait until the new
Linux Opus has started.
.PP
On the first start the command makes the user's own run directory: links
to the installed program and runtime, and copies of the settings, which
then belong to the user. A later version of the package replaces the
program in that directory and leaves the settings alone.
.SH ENVIRONMENT
.TP
.B XDG_DATA_HOME
The run directory is \fI\$XDG_DATA_HOME/dopus5\fR (default
\fI~/.local/share/dopus5\fR).
.TP
.B XDG_CONFIG_HOME
The default environment is \fI\$XDG_CONFIG_HOME/dopus5/Environment/default\fR
(default \fI~/.config/dopus5\fR), shared with run directories unpacked
elsewhere.
.SH FILES
.TP
.I /usr/lib/linux-opus
The installed program, runtime and default settings.
.TP
.I /etc/xdg/autostart/linux-opus.desktop
Present when Linux Opus starts at login for every user, the answer given at
installation (change it with
.BR "dpkg-reconfigure linux-opus" ).
.TP
.I ~/.config/autostart/linux-opus.desktop
The user's own choice, from "Start at login" on the Startup page of the
Environment editor; it overrides the default of the system.
.TP
.I ~/.config/mimeapps.list
"Open folders of other programs" on the same page makes Linux Opus the
program for folders there (inode/directory), and Linux Opus then also
answers org.freedesktop.FileManager1 on the session bus.
.SH SEE ALSO
.BR xdg-open (1)
EOF
gzip -9n -c "$stage/$name.1" > "$pkg/usr/share/man/man1/$name.1.gz"

# Licences: the program under the APL 1.1, the runtime (AROS) under the APL
# with parts under the GPL and LGPL, and the notices of third-party parts
cp "$repo/COPYING" "$repo/THIRD_PARTY_NOTICES.md" "$repo/README.md" "$doc/"
for licence in "$work"/AROS/LICENSE*; do
    [[ -f $licence ]] && cp "$licence" "$doc/axruntime/"
done
[[ -f $doc/axruntime/LICENSE ]] || { echo "no LICENSE in $work/AROS" >&2; exit 1; }
{
    cat << EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Linux Opus
Source: https://github.com/jaszczurtd/dopus5

Files: *
Copyright: 1993-2012 GP Software
           2012-2026 the contributors of dopus5 and Linux Opus
License: APL-1.1
Comment: Third-party parts and their notices are listed in
 /usr/share/doc/$name/THIRD_PARTY_NOTICES.md.

Files: usr/lib/$name/AXRTSYS/* usr/lib/$name/USERSYS/* usr/lib/$name/lib/*
Copyright: 1995-2026 The AROS Development Team
           2019-2026 Krzysztof Smiechowicz and the AxRuntime contributors
License: APL-1.1
Comment: AxRuntime is built from AROS. Some of its parts are under the GNU
 GPL or LGPL; their texts are in /usr/share/doc/$name/axruntime/.

Files: usr/lib/$name/lib/jpeg/*
Copyright: See /usr/lib/$name/lib/jpeg/copyright
License: libjpeg-turbo
 See /usr/lib/$name/lib/jpeg/copyright for individual licenses and notices.

License: APL-1.1
EOF
    sed -e 's/[[:space:]]*$//' -e 's/^$/./' -e 's/^/ /' "$repo/COPYING"
} > "$doc/copyright"
{
    printf '%s (%s) unstable; urgency=medium\n\n' "$name" "$version"
    printf '  * Build of the dopus5 tree with AxRuntime %s.\n\n' \
        "$(sed -n 's/^AXRT_COMMIT=//p' "$work/logs/versions.txt")"
    printf ' -- %s  %s\n' "$maintainer" "$(date -u -R -d "@$epoch")"
} | gzip -9n > "$doc/changelog.Debian.gz"

# Only exempt the private JPEG ABI when the copy matches the distribution's
# libjpeg-turbo package. Use the exact SONAME, including its ABI number.
jpeg_files=("$lib"/lib/jpeg/libjpeg.so.*)
jpeg_abi=${jpeg_files[0]##*/}
[[ ${#jpeg_files[@]} == 1 && $jpeg_abi =~ ^libjpeg\.so\.[0-9]+$ ]] ||
    { echo "make-deb: expected one private JPEG library" >&2; exit 1; }
jpeg_path=$(realpath -e "$(gcc -print-file-name="$jpeg_abi")")
jpeg_owner=$(dpkg-query -S "$jpeg_path")
jpeg_package=${jpeg_owner%%: /*}
if [[ $(dpkg-query -W -f='${source:Package}' "$jpeg_package") != libjpeg-turbo ]] ||
    ! cmp -s "$jpeg_path" "${jpeg_files[0]}" ||
    ! dpkg-query --control-show "$jpeg_package" md5sums |
        grep -Fx "$(md5sum < "${jpeg_files[0]}" | cut -d' ' -f1)  ${jpeg_path#/}" > /dev/null; then
    echo "make-deb: $jpeg_abi does not match the distribution's libjpeg-turbo" >&2
    exit 1
fi

# Deliberate departures from Debian policy, for lintian
mkdir -p "$pkg/usr/share/lintian/overrides"
cat > "$pkg/usr/share/lintian/overrides/$name" << EOF
# The binaries keep their symbols, so stack traces from tests stay readable
$name: unstripped-binary-or-object [usr/lib/$name/*]
# AxRuntime: AROS programs and libraries in ELF form (with debug copies,
# .dbg), loaded by the runtime itself; its libraries carry their own zlib and
# FreeType for the Amiga API
$name: binary-with-bad-dynamic-table [usr/lib/$name/AXRTSYS/*]
$name: embedded-library * [usr/lib/$name/AXRTSYS/*]
# jpeg.datatype alone needs the build system's JPEG ABI across distributions.
$name: embedded-library libjpeg [usr/lib/$name/lib/jpeg/$jpeg_abi]
EOF

chmod -R u+rwX,go+rX,go-w "$pkg"

# Shared libraries of the host that the ELF files need (the runtime's own
# libaxrt is in the package)
elves=()
while IFS= read -r -d '' file; do
    magic=$(head -c 4 -- "$file" | od -An -tx1 | tr -d ' \n')
    [[ $magic == 7f454c46 ]] || continue
    kind=$(od -An -tu2 -j 16 -N 2 -- "$file" | tr -d ' ')
    [[ $kind == 2 || $kind == 3 ]] && elves+=(-e "$file")
done < <(find "$pkg/usr" -type f -print0)
((${#elves[@]})) || { echo "no ELF files in the package" >&2; exit 1; }
printf 'Source: %s\n\nPackage: %s\nArchitecture: amd64\n' "$name" "$name" > "$stage/debian/control"
(cd "$stage" && dpkg-shlibdeps -O --ignore-missing-info -l"$lib/lib" -l"$lib/lib/jpeg" "${elves[@]}") \
    > "$stage/shlibs" 2> "$stage/shlibs.log" ||
    { cat "$stage/shlibs.log" >&2; echo "make-deb.sh: dpkg-shlibdeps failed" >&2; exit 1; }
shlibs=$(sed -n 's/^shlibs:Depends=//p' "$stage/shlibs")
[[ -n $shlibs ]] || { echo "make-deb.sh: no shared library dependencies found" >&2; exit 1; }

# The X11 driver opens libXxf86vm.so.1 at startup through HostLib_Open, and
# libxkbcommon.so.0 for the characters of the keyboard layout. There is no
# DT_NEEDED entry for dpkg-shlibdeps to find. GIO loads TLS from
# glib-networking when the check for a new version asks GitHub.
cat > "$pkg/DEBIAN/control" << EOF
Package: $name
Version: $version
Architecture: amd64
Maintainer: $maintainer
Installed-Size: $(du -sk "$pkg/usr" | cut -f1)
Depends: $shlibs, libxxf86vm1, libxkbcommon0, glib-networking, ffmpeg, ffmpegthumbnailer, python3, debconf (>= 0.5) | debconf-2.0
Recommends: python3-gi, xdg-utils, libglib2.0-bin
Section: utils
Priority: optional
Homepage: https://github.com/jaszczurtd/dopus5
Description: file manager with the look and feel of AmigaOS
 Linux Opus is a port of the dopus5 file manager for AmigaOS to Linux. It
 runs through a build of AxRuntime installed with it and keeps the listers,
 button banks, menus and filetypes of the Amiga program, while it opens
 files with Linux programs and can draw the desktop of an X11 session.
EOF
# Start at login: the installation asks (debconf) whether every user's
# session starts Linux Opus, and puts the menu entry into the system
# autostart directory for yes. A user's own choice (Environment, Startup
# page: Library/linux_autostart_host.c) is a copy in ~/.config/autostart,
# which overrides it. The question has no translations and stays in ASCII:
# Captain of Linux Mint shows it through PackageKit's pk-debconf-helper,
# which runs the debconf frontend without the locale of the session, and
# debconf in the C locale drops every text that is not ASCII, so a question
# translated for the language of the installation shows without words.
cat > "$pkg/DEBIAN/templates" << 'EOF'
Template: linux-opus/autostart
Type: boolean
Default: false
Description: Start Linux Opus when a user logs in?
 Linux Opus can start with the X11 session of every user of this system.
 .
 Each user can still choose otherwise with "Start at login" on the Startup
 page of the Environment editor (Settings menu). To change this default
 later, run "dpkg-reconfigure linux-opus".
EOF
cat > "$pkg/DEBIAN/config" << 'EOF'
#!/bin/sh
set -e
. /usr/share/debconf/confmodule
db_input high linux-opus/autostart || true
db_go || true
EOF
cat > "$pkg/DEBIAN/postinst" << 'EOF'
#!/bin/sh
# The answer to linux-opus/autostart: the menu entry in the system autostart
# directory, or none
set -e
. /usr/share/debconf/confmodule
entry=/etc/xdg/autostart/linux-opus.desktop
if [ "$1" = configure ] || [ "$1" = reconfigure ]; then
	db_get linux-opus/autostart
	if [ "$RET" = true ]; then
		mkdir -p /etc/xdg/autostart
		cp /usr/share/applications/linux-opus.desktop "$entry.dpkg-new"
		chmod 644 "$entry.dpkg-new"
		mv -f "$entry.dpkg-new" "$entry"
	else
		rm -f "$entry"
	fi
fi
db_stop
EOF
cat > "$pkg/DEBIAN/postrm" << 'EOF'
#!/bin/sh
# The autostart entry of the system goes with the package (a reinstallation
# makes it again from the stored answer), the answer with a purge
set -e
if [ "$1" = remove ] || [ "$1" = purge ]; then
	rm -f /etc/xdg/autostart/linux-opus.desktop
fi
if [ "$1" = purge ] && [ -e /usr/share/debconf/confmodule ]; then
	. /usr/share/debconf/confmodule
	db_purge
fi
EOF
(cd "$pkg" && find usr -type f -print0 | LC_ALL=C sort -z | xargs -0 md5sum) > "$pkg/DEBIAN/md5sums"
chmod 644 "$pkg/DEBIAN/control" "$pkg/DEBIAN/md5sums" "$pkg/DEBIAN/templates"
chmod 755 "$pkg/DEBIAN/config" "$pkg/DEBIAN/postinst" "$pkg/DEBIAN/postrm"

# the new package replaces those of earlier runs in the output directory
mkdir -p "$out"
rm -f -- "$out/${name}"_*_amd64.deb "$out/${name}"_*_amd64.deb.sha256
package=$out/${name}_${version}_amd64.deb
dpkg-deb --root-owner-group -Zxz --build "$pkg" "$package" > /dev/null
(cd "$out" && sha256sum "${package##*/}" > "${package##*/}.sha256")

phase="check"
depends=$(dpkg-deb --field "$package" Depends)
[[ $(dpkg-deb --field "$package" Package) == "$name" && $(dpkg-deb --field "$package" Version) == "$version" &&
    -n $depends ]] || { echo "make-deb: wrong control fields" >&2; exit 1; }
[[ ", $depends, " == *", libxxf86vm1, "* && ", $depends, " == *", glib-networking, "* && ", $depends" != *", libjpeg"* ]] ||
    { echo "make-deb: unexpected XFree86, TLS or JPEG dependency in $depends" >&2; exit 1; }
for dep in libxkbcommon0 ffmpeg ffmpegthumbnailer; do
    [[ ", $depends, " == *", $dep, "* ]] || { echo "make-deb: missing dependency $dep" >&2; exit 1; }
done
contents=$(dpkg-deb --contents "$package")
for entry in "./usr/bin/$name -> ../lib/$name/run-dopus" "./usr/lib/$name/DOpus5/DirectoryOpus" \
    "./usr/lib/$name/DOpus5/dopus-preview" "./usr/lib/$name/lib/jpeg/copyright" "./usr/lib/$name/lib/jpeg/libjpeg.so." \
    "./usr/lib/$name/lib/libaxrt-4.0.so" "./usr/lib/$name/AXRTSYS/AROS.boot" "./usr/share/applications/$name.desktop"; do
    grep -qF -- " $entry" <<< "$contents" || { echo "make-deb: no $entry in the package" >&2; exit 1; }
done
[[ $(dpkg-deb --fsys-tarfile "$package" | tar -xOf - "./usr/lib/$name/installed") == "$name $version" ]] ||
    { echo "make-deb: wrong usr/lib/$name/installed" >&2; exit 1; }
for control in config postinst postrm; do
    listing=$(dpkg-deb --ctrl-tarfile "$package" | tar -tvf - "./$control" 2> /dev/null || true)
    [[ $listing == -rwxr-xr-x* ]] || { echo "make-deb: no executable $control in the package" >&2; exit 1; }
done
templates=$(dpkg-deb --info "$package" templates 2> /dev/null || true)
[[ $templates == "Template: $name/autostart"$'\n'* ]] ||
    { echo "make-deb: no question $name/autostart in the package" >&2; exit 1; }
[[ $templates != *[![:ascii:]]* ]] ||
    { echo "make-deb: the debconf templates have text that is not ASCII" >&2; exit 1; }
(cd "$out" && sha256sum -c --quiet "${package##*/}.sha256")
deb=$package
