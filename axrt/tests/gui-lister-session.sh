#!/usr/bin/env bash
# Standalone because this test quits and starts the program several times.
set -Eeuo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
bundle=$1
export LC_ALL=C.UTF-8
export XDG_CONFIG_HOME=$TEST_WORK/lister-session/config
export DOPUS_PORTABLE=0
unset DESKTOP_AUTOSTART_ID
profile=$XDG_CONFIG_HOME/dopus5/Environment/default
mkdir -p "${profile%/*}" "$TEST_WORK/lister-session/left-pane" "$TEST_WORK/lister-session/right-pane"
cp "$bundle/DOpus5/Environment/default" "$profile"
# Model an older profile after the user saved a different default size in
# the Environment editor. The original LSTR in basedata.lha is 443x583.
python3 - "$profile" <<'PY'
import struct, sys
p = sys.argv[1]
b = bytearray(open(p, "rb").read())
pos = 12
while pos + 8 <= len(b):
    chunk, size = struct.unpack_from(">4sI", b, pos)
    if chunk == b"ENVR":
        assert struct.unpack_from(">2H", b, pos + 8 + 2122) == (444, 574)
        struct.pack_into(">2H", b, pos + 8 + 2122, 950, 710)
        open(p, "wb").write(b)
        break
    pos += 8 + size + size % 2
else:
    raise ValueError("no Environment settings")
PY
before=$(sha256sum "$profile")
DOPUS_PID=0
stage=setup
. "$tests/lib.sh"
exited() { ! kill -0 "$DOPUS_PID" 2>/dev/null; }
wait_for_exit() {
    if ! wait_until "$(scaled 30)" exited; then
        echo "Directory Opus did not finish quitting"
        kill -KILL "$DOPUS_PID" 2>/dev/null || true
        wait "$DOPUS_PID" 2>/dev/null || true
        DOPUS_PID=0
        return 1
    fi
    wait "$DOPUS_PID"
    DOPUS_PID=0
}
stop() {
    [[ $DOPUS_PID != 0 ]] || return 0
    kill -TERM "$DOPUS_PID" 2>/dev/null || true
    wait_for_exit
}
finish_session_test() {
    local status=$1 line=$2
    if ((status)); then
        printf 'FAIL gui-lister-session during %s at line %s\n' "$stage" "$line" >&2
        xd getmouselocation >&2 || true
        xwininfo -root -tree >&2 || true
    fi
    stop || status=1
    exit "$status"
}
trap 'failed_line=$LINENO' ERR
trap 'finish_session_test "$?" "${failed_line:-$LINENO}"' EXIT
launch() {
    local label=$1
    shift
    stage=$label
    "$bundle/run-dopus" "$@" > "$TEST_WORK/lister-session/$label.log" 2>&1 &
    DOPUS_PID=$!
    if ! wait_until "$(scaled 40)" named_window '^Vertical$' >/dev/null; then
        bash "$tests/hang-dump.sh" "$DOPUS_PID" "$TEST_WORK/lister-session/$label-hang.txt"
        return 1
    fi
    pause 1
}
size_is() {
    local id=$1 w=$2 h=$3
    [[ -n $id ]] || return 1
    local WIDTH=0 HEIGHT=0
    eval "$(window_shell "$id")"
    [[ $WIDTH == "$w" && $HEIGHT == "$h" ]]
}
one_lister() {
    named_window "$1" | cut -d' ' -f1
}
set_folder() {
    local win=$1 side=$2 path=$3
    eval "$(window_shell "$win")"
    xd mousemove $((X + WIDTH * side / 4)) $((Y + HEIGHT - 35)) click 1
    pause .3
    xd key ctrl+x
    xd type --delay 12 "$(aros_path "$path")"
    xd key Return
    wait_until "$(scaled 12)" one_lister "${path##*/}" >/dev/null
}
next_id() {
    local w
    for w in $(new_windows "$1"); do
        size_is "$w" 950 710 && { printf '%s\n' "$w"; return 0; }
    done
    return 1
}
window_named() { [[ $(xd getwindowname "$1") == *"$2"* ]]; }
select_panel() {
    local win=$1 part=$2 title=$3
    local X Y WIDTH HEIGHT
    eval "$(window_shell "$win")"
    # The button bank may open above the left half of this window. Aim
    # near the separator, where neither the bank nor the RAM: lister lies.
    xd windowraise "$win"
    # Click below the few entries in each fixture. A device row performs
    # its own navigation and would change the directories being verified.
    xd mousemove $((X + WIDTH * part / 8)) $((Y + HEIGHT - 95)) click 1
    wait_until "$(scaled 8)" window_named "$win" "$title"
}

launch first
stage="second instance is refused"
first_windows=$(windows_now)
timeout -k 3 12 env DOPUS_PORTABLE=1 "$bundle/run-dopus" > "$TEST_WORK/lister-session/second-launcher.log" 2>&1
grep -q 'Linux Opus is already running' "$TEST_WORK/lister-session/second-launcher.log"
direct=(./DOpus5/DirectoryOpus)
if [[ -f $bundle/sanitizer ]]; then
    # Give the direct start the exact diagnostic runtime and options that
    # run-dopus selected for the first process, including the caller's options.
    mapfile -d '' -t diagnostic_env < <(grep -zE '^(LD_PRELOAD|TSAN_OPTIONS|ASAN_OPTIONS)=' "/proc/$DOPUS_PID/environ")
    direct=(setarch "$(uname -m)" -R env "${diagnostic_env[@]}" "${direct[@]}")
fi
(cd "$bundle" && LD_LIBRARY_PATH=$bundle/lib timeout -k 3 "$(scaled 12)" "${direct[@]}") > "$TEST_WORK/lister-session/second-program.log" 2>&1
grep -q 'Linux Opus is already running' "$TEST_WORK/lister-session/second-program.log"
[[ $(windows_now) == "$first_windows" ]]
kill -0 "$DOPUS_PID"
echo "PASS the launcher and the binary both refuse a second instance"
stage=first
ram=$(one_lister '^[Rr][Aa][Mm]')
size_is "$ram" 950 710 || { echo "stock RAM: lister did not take the configured dimensions"; exit 1; }
# With no active lister the screen's Dual Lister item opens a new one.
screen_menu 70 80 116
wait_until 10 no_requester
pause 1
before_new=$(windows_now)
screen_menu 70 80 196
wait_until "$(scaled 10)" next_id "$before_new"
win=$(next_id "$before_new")
# X reports the new geometry before Intuition finishes laying out both
# panels. A click during that interval hits the device list, not the path.
wait_screen "$(scaled 20)" 1
xd windowsize "$win" 620 490
xd windowmove "$win" 635 70
wait_until 5 size_is "$win" 620 490
wait_screen "$(scaled 20)" 1
set_folder "$win" 1 "$TEST_WORK/lister-session/left-pane"
set_folder "$win" 3 "$TEST_WORK/lister-session/right-pane"
select_panel "$win" 3 left-pane
select_panel "$win" 5 right-pane
before_new=$(windows_now)
screen_menu 70 80 52
wait_until "$(scaled 10)" next_id "$before_new"
ram=$(next_id "$before_new")
wait_screen "$(scaled 20)" 1
xd windowsize "$ram" 519 429
xd windowmove "$ram" 180 60
wait_until 5 size_is "$ram" 519 429
wait_screen "$(scaled 20)" 1
eval "$(window_shell "$ram")"
xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 35)) click 1
pause .3
xd key ctrl+x
xd type --delay 30 "RAM:"
xd key Return
wait_until "$(scaled 10)" one_lister '^[Rr][Aa][Mm]'
# Project / Quit, including the confirmation dialog, saves this session.
screen_menu 15 95 180
wait_until "$(scaled 10)" has_dialog
quit_dialog=$(dialog_window)
xd windowfocus "$quit_dialog"
pause .3
xd key Return
wait_for_exit

launch two
wait_until "$(scaled 12)" one_lister 'left-pane|right-pane'
wait_until "$(scaled 12)" one_lister '^[Rr][Aa][Mm]'
ram=$(one_lister '^[Rr][Aa][Mm]')
win=$(one_lister 'left-pane|right-pane')
size_is "$ram" 519 429 && size_is "$win" 620 490 || { echo "two listers did not restore their sizes and paths"; exit 1; }
select_panel "$win" 3 left-pane
select_panel "$win" 5 right-pane
xd key period
wait_until "$(scaled 12)" window_named "$win" "Cache List"
select_panel "$win" 3 left-pane
stop

# CacheList was in the inactive right panel. Select it before quitting to
# exercise both the DUAL and LSTR representations of the same view.
launch inactive-cache
wait_until "$(scaled 12)" one_lister 'left-pane'
win=$(one_lister 'left-pane')
select_panel "$win" 5 "Cache List"
stop
launch active-cache
wait_until "$(scaled 12)" one_lister 'Cache List'
win=$(one_lister 'Cache List')
select_panel "$win" 3 left-pane
screen_menu 70 80 116
pause 1
stop

launch zero
[[ $(windows_now | wc -l) == 2 ]] || { xwininfo -root -tree; echo "expected only the desktop and the button bank"; exit 1; }
stop
# Named Environments use their own session, even when they are outside the
# bundle. An incomplete write must fall back to that Environment's layout.
custom=$TEST_WORK/lister-session/Named
cp "$profile" "$custom"
launch named "ENVIRONMENT=$(aros_path "$custom")"
ram=$(one_lister '^[Rr][Aa][Mm]')
size_is "$ram" 443 583 || { echo "named Environment did not open its saved layout"; exit 1; }
screen_menu 70 80 116
pause 1
stop
launch named-zero "ENVIRONMENT=$(aros_path "$custom")"
[[ $(windows_now | wc -l) == 2 ]] || { echo "named Environment did not restore its empty session"; exit 1; }
stop
truncate -s -4 "${custom%/*}/.sessions/${custom##*/}"
launch incomplete "ENVIRONMENT=$(aros_path "$custom")"
ram=$(one_lister '^[Rr][Aa][Mm]')
size_is "$ram" 443 583 || { echo "incomplete session hid the named Environment's saved layout"; exit 1; }
stop
[[ $(sha256sum "$profile") == "$before" ]] || { echo "exiting changed the saved Environment"; exit 1; }

views=$TEST_WORK/lister-session/Views
session=${views%/*}/.sessions/Views
cp "$profile" "$views"
fixture=$TEST_WORK/lister-session/fixture
gcc -O2 -Wall -o "$fixture" "$tests/lister-session-fixture.c"
mkdir -p "${session%/*}" "${views%/*}"/{full-dir,brief-dir,plain-dir,kept-dir,unused-dir}
"$fixture" make "$views" "$session" "${views%/*}"
launch views "ENVIRONMENT=$(aros_path "$views")"
for dir in full-dir plain-dir; do
    wait_until "$(scaled 12)" one_lister "$dir"
    win=$(one_lister "$dir")
    select_panel "$win" 5 "Device List"
    select_panel "$win" 3 "$dir"
done
win=$(one_lister 'Device List')
select_panel "$win" 3 brief-dir
select_panel "$win" 5 "Device List"
wait_until "$(scaled 12)" one_lister 'kept-dir'
stop
# The actual buffer flags after the GUI restore distinguish FULL/BRIEF and
# the icon lister retains its own path when it cannot open the second panel.
"$fixture" list "$session" | sort -n | diff -u /dev/fd/3 - 3<<'VIEWS'
20 0 full-dir 0 2 -
230 4098 - 1 0 brief-dir
440 0 plain-dir 0 1 -
620 128 kept-dir
VIEWS
echo "PASS gui-lister-session (sizes, Quit and SIGTERM, directories, device and cache lists, single-panel fallback, empty and named sessions, unchanged Environment)"
