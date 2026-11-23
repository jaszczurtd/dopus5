#!/usr/bin/env bash
# Tests of the AxRT build: runtime probes, GUI tests and a memcheck run.
#
#   run-tests.sh [--axrt-work <dir>] [--work <dir>] [--display <:n>]
#                [--wm marco] [--only <list>] [--copy-rounds <n>]
#                [--sanitize <kind>]
#
#   --axrt-work    AxRT work directory with the runtime build (default
#                  ~/axrt-work, as build-all.sh leaves it)
#   --work         test work directory, emptied first (default
#                  ${TMPDIR:-/tmp}/dopus5-axrt-tests); the run directory,
#                  the test files and the logs stay there after the run
#   --display      X display to use; default: a new Xvfb 1280x800 display
#   --wm           window manager started on the display for the GUI tests
#                  (marco, as in the MATE session), which adds
#                  gui-windows.sh; default: none
#   --only         comma-separated parts: probes, gui, memcheck (default all)
#   --copy-rounds  rounds of gui-copy-stress.sh (default 1)
#   --sanitize     thread or address: the GUI tests on that diagnostic build
#                  (make ... SANITIZE=<kind>); its reports count as failures.
#                  Only with --only gui
#
# The GUI tests need a 1280x800 screen without other windows in the middle:
# use Xvfb unless you know the display is free. The run gets its own HOME and
# XDG directories with the icon theme fixture as the only icon theme
# (tests/theme.py); AxRT still takes HOME: from the passwd entry, so two runs
# of the same user must not overlap.
# Exit status 0 when every part passed.
set -uo pipefail
export LC_ALL=C.UTF-8

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
tests=$repo/axrt/tests
axrt_work=$HOME/axrt-work
work=${TMPDIR:-/tmp}/dopus5-axrt-tests
display=
only=probes,gui,memcheck
copy_rounds=1
sanitize=
wm=

while [[ $# -gt 0 ]]; do
    case $1 in
    --axrt-work) axrt_work=$(realpath "$2"); shift 2 ;;
    --work) work=$(realpath -m "$2"); shift 2 ;;
    --display) display=$2; shift 2 ;;
    --only) only=$2; shift 2 ;;
    --copy-rounds) copy_rounds=$2; shift 2 ;;
    --sanitize) sanitize=$2; shift 2 ;;
    --wm) wm=$2; shift 2 ;;
    *) echo "run-tests: unknown argument $1" >&2; exit 2 ;;
    esac
done
want() { [[ ,$only, == *,$1,* ]]; }
case $sanitize in
    '') ;;
    thread|address)
        [[ $only == gui ]] || { echo "run-tests: --sanitize needs --only gui" >&2; exit 2; } ;;
    *) echo "run-tests: --sanitize takes thread or address" >&2; exit 2 ;;
esac
case $wm in
    ''|marco) ;;
    *) echo "run-tests: --wm takes marco" >&2; exit 2 ;;
esac

sdk=$axrt_work/alt-runtimelinux-x86_64-d/bin/runtimelinux-x86_64/AROS/Development
tools=(gcc python3 xdotool xwd)
want memcheck && tools+=(valgrind)
[[ -z $display ]] && tools+=(Xvfb)
[[ -n $wm ]] && tools+=("$wm" xprop xlogo)
for t in "${tools[@]}"; do
    command -v "$t" > /dev/null || { echo "run-tests: $t is missing" >&2; exit 2; }
done
[[ -f $sdk/lib/axrt.specs ]] || { echo "run-tests: no AxRT build in $axrt_work" >&2; exit 2; }
case $work in
    /|"$HOME"|"$repo"*) echo "run-tests: refusing work directory $work" >&2; exit 2 ;;
esac

results=()
failed=0
record() { # record <name> <status>
    results+=("$([[ $2 == 0 ]] && echo PASS || echo FAIL) $1")
    [[ $2 == 0 ]] || failed=$((failed + 1))
}

rm -rf "$work"
mkdir -p "$work/logs" "$work/home" "$work/files" "$work/probes"
logs=$work/logs
run=$work/run
echo "work directory: $work"

# The run directory from the current build
SANITIZE=$sanitize "$repo/axrt/prepare-run.sh" "$axrt_work" "$run" > "$logs/prepare-run.log" 2>&1 || {
    tail -n 20 "$logs/prepare-run.log"; echo "run-tests: prepare-run.sh failed" >&2; exit 1; }

# One global hotkey for gui-hotkey.sh: the first button of the default hotkey
# bank (Read "Ram Disk:", Shift+Alt+R) gets BUTNF_GLOBAL in the flags of its
# BUTN chunk; the bytes are checked before the change
hotkeys=$run/DOpus5/Buttons/Hotkeys
if [[ $(dd if="$hotkeys" bs=1 skip=$((0x98)) count=4 2> /dev/null) == BUTN &&
    $(dd if="$hotkeys" bs=1 skip=$((0xae)) count=16 2> /dev/null) == 'Read "Ram Disk:"' &&
    $(od -An -tx1 -j $((0xa5)) -N 1 "$hotkeys") == " 10" ]]; then
    printf '\x30' | dd of="$hotkeys" bs=1 seek=$((0xa5)) conv=notrunc 2> /dev/null
else
    echo "run-tests: unexpected default hotkey bank, gui-hotkey.sh will fail" >&2
fi

# Icon theme fixture and the environment of DOpus and of the tests
python3 "$tests/theme.py" make "$work/xdg"
real_home=$HOME
if [[ -z ${XAUTHORITY:-} && -f $real_home/.Xauthority ]]; then
    export XAUTHORITY=$real_home/.Xauthority
fi
# the window manager reads its GSettings schemas from the system data dirs
host_data_dirs=${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
export HOME=$work/home XDG_CONFIG_HOME=$work/home/.config XDG_CACHE_HOME=$work/home/.cache
export XDG_DATA_HOME=$work/home/.local/share XDG_DATA_DIRS=$work/xdg
export TEST_WORK=$work/files
# xdg-open that only records what DOpus hands to the desktop (gui-open.sh)
mkdir -p "$work/bin"
# shellcheck disable=SC2016 # $PWD and $* belong to the fake script
printf '#!/bin/sh\nprintf "%%s|%%s\\n" "$PWD" "$*" >> "$TEST_WORK/xdg-open.log"\n' > "$work/bin/xdg-open"
chmod +x "$work/bin/xdg-open"
export PATH=$work/bin:$PATH

# running <pid>: the process exists and is not a zombie
running() {
    local st
    st=$(sed 's/.*) //' "/proc/$1/stat" 2>/dev/null) || return 1
    [[ -n $st && ${st:0:1} != Z ]]
}

xvfb_pid=
wm_pid=
test_pid=
cleanup() {
    local p
    [[ -n $test_pid ]] && kill "$test_pid" 2>/dev/null
    for p in $(pgrep -x DirectoryOpus) ${vg_pid:-}; do
        [[ $(readlink "/proc/$p/cwd" 2>/dev/null) == "$run" ]] && kill -KILL "$p" 2>/dev/null
    done
    [[ -n $wm_pid ]] && kill "$wm_pid" 2>/dev/null
    [[ -n $xvfb_pid ]] && kill "$xvfb_pid" 2>/dev/null
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [[ -z $display ]]; then
    for n in $(seq 90 120); do
        [[ -e /tmp/.X11-unix/X$n || -e /tmp/.X$n-lock ]] && continue
        Xvfb ":$n" -screen 0 1280x800x24 -nolisten tcp > "$logs/xvfb.log" 2>&1 &
        xvfb_pid=$!
        display=:$n
        break
    done
    [[ -n $display ]] || { echo "run-tests: no free display for Xvfb" >&2; exit 1; }
fi
export DISPLAY=$display
for i in $(seq 1 50); do xdotool getdisplaygeometry > /dev/null 2>&1 && break; sleep 0.2; done
geometry=$(xdotool getdisplaygeometry 2>/dev/null) || { echo "run-tests: display $DISPLAY does not answer" >&2; exit 1; }
echo "display: $DISPLAY ($geometry)"
[[ $geometry == "1280 800" ]] || echo "run-tests: the GUI tests expect 1280x800" >&2
if [[ -n $wm ]]; then
    XDG_DATA_DIRS=$host_data_dirs "$wm" --replace --no-composite > "$logs/wm.log" 2>&1 &
    wm_pid=$!
    sleep 2
    running "$wm_pid" || { echo "run-tests: $wm did not start (see $logs/wm.log)" >&2; exit 1; }
    echo "window manager: $wm"
fi

# shellcheck source=tests/windows.sh
. "$tests/windows.sh"

# start_dopus <log> <command...>: starts DOpus from the run directory and
# waits until its lister window is on the screen (left of the middle; the
# start-up picture comes first); sets dopus_pid
start_dopus() {
    local log=$1 i
    shift
    (cd "$run" && LD_LIBRARY_PATH=$run/lib AXRT_FORBID_DIAG=1000 exec "$@") > "$log" 2>&1 < /dev/null &
    dopus_pid=$!
    for ((i = 0; i < ${START_LIMIT:-120}; i++)); do
        running "$dopus_pid" || return 1
        lister_window left > /dev/null && { sleep "${START_SETTLE:-5}"; return 0; }
        sleep 1
    done
    return 1
}

# stop_dopus <name> <seconds>: SIGTERM must make DOpus quit cleanly
stop_dopus() {
    local i status
    kill -TERM "$dopus_pid" 2>/dev/null
    for ((i = 0; i < $2 * 2; i++)); do
        running "$dopus_pid" || break
        sleep 0.5
    done
    if running "$dopus_pid"; then
        kill -KILL "$dopus_pid" 2>/dev/null
        wait "$dopus_pid" 2>/dev/null
        record "$1: quit on SIGTERM (still running after $2 s)" 1
        return 1
    fi
    wait "$dopus_pid"; status=$?
    record "$1: quit on SIGTERM (exit status $status)" "$status"
}

# gui_test <log> <script> [args...]; in the background, so that a signal
# to this script does not wait for the test to end
gui_test() {
    local log=$1 script=$2 status
    shift 2
    DOPUS_PID=$dopus_pid DOPUS_LOG=$log "$tests/$script" "$@" > >(tee -a "$logs/gui.log") 2>&1 &
    test_pid=$!
    wait "$test_pid"
    status=$?
    test_pid=
    record "${GUI_PREFIX:-}$script" "$status"
}

if want probes; then
    echo "== probes"
    mkdir -p "$TEST_WORK/meta" "$TEST_WORK/icons"
    cp "$work/xdg/icons/hicolor/48x48/mimetypes/text-x-generic.png" "$TEST_WORK/icons/a.info"
    cp "$work/xdg/icons/hicolor/48x48/mimetypes/image-x-generic.png" "$TEST_WORK/icons/b.info"
    for src in "$tests"/probes/*.c; do
        name=$(basename "$src" .c)
        if ! gcc -specs="$sdk/lib/axrt.specs" -I"$sdk/include" -fPIC -O2 -g -Wall -Wno-pointer-sign "$src" "$sdk/lib/axrt.ld" \
            -L"$sdk/lib" -shared -o "$work/probes/$name" \
            > "$logs/probe-$name-build.log" 2>&1; then
            record "probe $name (build)" 1
            continue
        fi
        (cd "$run" && LD_LIBRARY_PATH=$run/lib META_DIR=ROOT:${TEST_WORK#/}/meta \
            ICON_A=ROOT:${TEST_WORK#/}/icons/a ICON_B=ROOT:${TEST_WORK#/}/icons/b \
            timeout 180 "$work/probes/$name") > "$logs/probe-$name.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-$name.log"
        status=$?
        record "probe $name" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe $name"
    done
    # starting Linux programs: a host program on the host part of DOpus
    if gcc -O2 -g -Wall -I"$repo/source/Program" "$tests/launch-host.c" "$repo/source/Program/linux_launch_host.c" \
        -o "$work/probes/launch-host" > "$logs/probe-launch-host-build.log" 2>&1 &&
        gcc -shared -fPIC -o "$work/probes/libempty.so" -x c /dev/null >> "$logs/probe-launch-host-build.log" 2>&1; then
        "$work/probes/launch-host" "$run/DOpus5/DirectoryOpus" "$work/probes/libempty.so" "$TEST_WORK/launch" \
            > "$logs/probe-launch-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-launch-host.log"
        status=$?
    else
        status=1
    fi
    record "probe launch-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe launch-host"
fi

# the Linux side of drag and drop (gui-drag.sh), a host program
if want gui || want memcheck; then
    export XDND_PEER=$work/xdnd-peer
    gcc -O2 -Wall -o "$XDND_PEER" "$tests/xdnd-peer.c" -lX11 > "$logs/xdnd-peer-build.log" 2>&1 ||
        record "xdnd-peer build" 1
fi

if want gui; then
    echo "== GUI tests${sanitize:+ ($sanitize sanitizer)}"
    log=$logs/dopus-gui.log
    # line counter for screenshots (gui-devlist.sh), a host program
    export XWDLINES=$work/xwdlines
    gcc -O2 -Wall -o "$XWDLINES" "$tests/xwdlines.c" > "$logs/xwdlines-build.log" 2>&1 ||
        record "gui: xwdlines build" 1
    if [[ -n $sanitize ]]; then
        # the sanitizers make DOpus several times slower; run-dopus preloads
        # the runtime, one report file per process
        mkdir -p "$logs/sanitizer"
        export TSAN_OPTIONS="log_path=$logs/sanitizer/r halt_on_error=0 ${TSAN_OPTIONS:-}"
        export ASAN_OPTIONS="log_path=$logs/sanitizer/r halt_on_error=0 ${ASAN_OPTIONS:-}"
        export GUI_WAIT=3 START_LIMIT=600 START_SETTLE=30
        start_cmd=(./run-dopus)
    else
        start_cmd=(./DOpus5/DirectoryOpus)
    fi
    if start_dopus "$log" "${start_cmd[@]}"; then
        gui_test "$log" gui-scenario.sh
        gui_test "$log" gui-stress.sh
        gui_test "$log" gui-mimeicons.sh
        gui_test "$log" gui-copy-stress.sh "$copy_rounds"
        gui_test "$log" gui-devlist.sh
        gui_test "$log" gui-open.sh
        gui_test "$log" gui-drag.sh
        gui_test "$log" gui-hotkey.sh
        # windows next to a Linux program: needs the window manager
        [[ -n $wm ]] && gui_test "$log" gui-windows.sh
        stop_dopus gui 120
    else
        record "gui: DOpus start" 1
        kill -KILL "$dopus_pid" 2>/dev/null
    fi
    if [[ -n $sanitize ]]; then
        # every report ends with a SUMMARY line (AddressSanitizer's warning
        # about makecontext at the start of each process is none)
        reports=$(grep -l "^SUMMARY: " "$logs"/sanitizer/r.* 2>/dev/null | wc -l)
        grep -h "^SUMMARY: " "$logs"/sanitizer/r.* 2>/dev/null | sort | uniq -c
        record "$sanitize sanitizer: no reports ($reports files)" "$([[ $reports == 0 ]] && echo 0 || echo 1)"
    fi
fi

if want memcheck; then
    echo "== memcheck"
    log=$logs/dopus-memcheck.log
    vglog=$logs/memcheck.log
    # the process maps let memcheck-report.py resolve frames Valgrind could
    # not; --fullpath-after= keeps source paths, which tell DOpus code apart.
    # Valgrind runs one thread at a time; without --fair-sched=yes a thread
    # spinning on a runtime spinlock can keep the CPU for seconds while the
    # holder waits, and a GUI step times out
    if START_LIMIT=900 START_SETTLE=30 start_dopus "$log" valgrind --tool=memcheck --fair-sched=yes --leak-check=full --track-origins=yes --fullpath-after= \
        --show-leak-kinds=definite --errors-for-leak-kinds=definite --num-callers=40 \
        --suppressions="$tests/memcheck.supp" --log-file="$vglog" ./DOpus5/DirectoryOpus; then
        vg_pid=$dopus_pid
        GUI_WAIT=6 GUI_PREFIX="memcheck: " gui_test "$log" gui-scenario.sh
        GUI_WAIT=6 GUI_PREFIX="memcheck: " gui_test "$log" gui-mimeicons.sh
        GUI_WAIT=6 GUI_PREFIX="memcheck: " gui_test "$log" gui-drag.sh
        cp "/proc/$dopus_pid/maps" "$logs/memcheck.maps" 2>/dev/null
        stop_dopus memcheck 600
    else
        record "memcheck: DOpus start" 1
        cp "/proc/$dopus_pid/maps" "$logs/memcheck.maps" 2>/dev/null
        kill -KILL "$dopus_pid" 2>/dev/null
    fi
    python3 "$tests/memcheck-report.py" "$vglog" "$logs/memcheck.maps" "$repo/source" > "$logs/memcheck-report.txt"
    status=$?
    cat "$logs/memcheck-report.txt"
    record "memcheck: no errors and no definite leaks" $status
fi

echo
echo "== summary"
printf '%s\n' "${results[@]}"
echo "logs: $logs"
[[ $failed == 0 ]] && echo "run-tests: PASS" || echo "run-tests: FAIL ($failed failed)"
[[ $failed == 0 ]]
