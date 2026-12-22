#!/usr/bin/env bash
# Observe the desktop at a known point in startup, independently of the
# speed of GTK or the window manager. The test owns its copy of the bundle.
set -uo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
DOPUS_PID=0
. "$tests/lib.sh"
start=$TEST_WORK/startup
DOPUS_LOG=$start/dopus.log
bundle=$start/dopus5
mkdir -p "$start"
cp -a "$1" "$bundle" || exit 1
env_file=$bundle/DOpus5/Environment/default

# Give this launch a tiled picture. CFG_ENVR starts after FORM EPUS and
# the ENVR header. Clear only NO_BACKDROP and USE_WBPATTERN.
[[ $(dd if="$env_file" bs=1 skip=8 count=8 status=none) == EPUSENVR ]] || exit 1
opts=$(od -An -tu2 --endian=big -j $((20+1128)) -N2 "$env_file")
printf '%b' "$(printf '\\%03o\\%03o' "$((opts >> 8 & 254))" "$((opts & 254))")" |
    dd of="$env_file" bs=1 seek=$((20+1128)) conv=notrunc status=none || exit 1
printf 'DOpus5:Images/Pattern.small\0' |
    dd of="$env_file" bs=1 seek=$((20+2210)) conv=notrunc status=none || exit 1
printf '\0\0' | dd of="$env_file" bs=1 seek=$((20+3234)) conv=notrunc status=none || exit 1

# GTK looks up the drive icon synchronously. Has Opus already exposed its
# empty desktop while waiting for this lookup? Keep the real GTK answer.
helper=$bundle/DOpus5/dopus-dialog
mv "$helper" "$helper.real" || exit 1
cat > "$helper" <<'EOF'
#!/bin/bash
log=$TEST_WORK/startup/drive
if [[ $1 == --icon-file && $3 == drive-harddisk && ! -e $log ]]; then
    xdotool search --onlyvisible --class '^AxRT_Window$' getwindowgeometry %@ > "$log" 2>/dev/null
fi
exec "$0.real" "$@"
EOF
chmod +x "$helper"

stop() {
    kill -TERM "$DOPUS_PID" 2>/dev/null || return
    wait_until "$(scaled 30)" eval '! running "$DOPUS_PID"' || kill -KILL "$DOPUS_PID" 2>/dev/null
    wait "$DOPUS_PID"
}
# The installed launcher resolves its symlink and uses XDG_DATA_HOME/dopus5.
# Point it at the copy with the test pattern and the instrumented helper.
XDG_DATA_HOME="$start" "$bundle/run-dopus" > "$DOPUS_LOG" 2>&1 < /dev/null &
DOPUS_PID=$!
trap stop EXIT
wait_until "$(scaled 60)" lister_window left >/dev/null || exit 1
[[ -f $start/drive ]] && ! grep -q 'Geometry: 1280x800' "$start/drive"
step "the desktop stays hidden during the first drive icon lookup" $?
painted() {
    xwd -root -silent > "$start/root.xwd" &&
        (( $("$XWDLINES" "$start/root.xwd" 800 740 80 20 hist | wc -l) > 1 )) &&
        (( $(theme_pixels drive-harddisk) >= 48 * 48 ))
}
wait_until "$(scaled 10)" painted
step "the desktop shows the tiled picture and the drive icons" $?
finish gui-startup
