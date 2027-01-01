#!/usr/bin/env bash
# Tests of the AxRT build: runtime probes, GUI tests, quitting with
# requesters open and during the start, a memcheck run, and the fonts of the
# Linux desktop.
#
#   run-tests.sh [--axrt-work <dir>] [--work <dir>] [--display <:n>]
#                [--wm marco] [--only <list>] [--gui-tests <list>]
#                [--copy-rounds <n>] [--sanitize <kind>] [--deb <package>]
#
#   --axrt-work    AxRT work directory with the runtime build (default
#                  ~/axrt-work, as build-all.sh leaves it)
#   --work         test work directory, emptied first (default
#                  ${TMPDIR:-/tmp}/dopus5-axrt-tests); the run directory,
#                  the test files and the logs stay there after the run
#   --display      X display to use; default: a new Xvfb 1280x800 display
#   --wm           window manager started on the display for the GUI tests
#                  (marco, as in the MATE session), which adds
#                  gui-windows.sh, gui-frames.sh and the frame of the
#                  window manager (frames_host); default: none
#   --only         comma-separated parts: probes, gui, quit, memcheck, fonts
#                  (default all)
#   --gui-tests    comma-separated GUI tests of the gui, quit and memcheck
#                  parts, by the name of tests/gui-<name>.sh, e.g.
#                  scenario,mimeicons (default all); the tests run in their
#                  usual order
#   --copy-rounds  rounds of gui-copy-stress.sh (default 1)
#   --sanitize     thread or address: the GUI tests on that diagnostic build
#                  (make ... SANITIZE=<kind>); its reports count as failures.
#                  Only with --only gui
#   --deb          the tests on a package of make-deb.sh instead of the current
#                  build: the package unpacked read-only, DOpus run from the
#                  directory its command makes for the user
#
# The GUI tests need a 1280x800 screen without other windows in the middle:
# use Xvfb unless you know the display is free. The run gets its own HOME and
# XDG directories with the icon theme fixture as the only icon theme.
# AxRT takes HOME: from passwd. Tests that write there use their own fixture.
# Isolate /tmp when overlapping a run with the probes that inspect it.
# Exit status 0 when every part passed.
set -uo pipefail
export LC_ALL=C.UTF-8

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
tests=$repo/axrt/tests
axrt_work=$HOME/axrt-work
work=${TMPDIR:-/tmp}/dopus5-axrt-tests
display=
only=probes,gui,quit,memcheck,fonts
gui_tests=
copy_rounds=1
sanitize=
wm=
deb=

while [[ $# -gt 0 ]]; do
    case $1 in
    --axrt-work) axrt_work=$(realpath "$2"); shift 2 ;;
    --work) work=$(realpath -m "$2"); shift 2 ;;
    --display) display=$2; shift 2 ;;
    --only) only=$2; shift 2 ;;
    --gui-tests) gui_tests=$2; shift 2 ;;
    --copy-rounds) copy_rounds=$2; shift 2 ;;
    --sanitize) sanitize=$2; shift 2 ;;
    --wm) wm=$2; shift 2 ;;
    --deb) deb=$(realpath -e "$2"); shift 2 ;;
    *) echo "run-tests: unknown argument $1" >&2; exit 2 ;;
    esac
done
want() { [[ ,$only, == *,$1,* ]]; }
for name in ${gui_tests//,/ }; do
    [[ -f $repo/axrt/tests/gui-$name.sh ]] || { echo "run-tests: no GUI test gui-$name.sh" >&2; exit 2; }
done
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
[[ -z $deb || -z $sanitize ]] || { echo "run-tests: --deb and --sanitize do not go together" >&2; exit 2; }

sdk=$axrt_work/alt-runtimelinux-x86_64-d/bin/runtimelinux-x86_64/AROS/Development
tools=(gcc python3 xdotool xwd xwininfo dbus-daemon)
want memcheck && tools+=(valgrind xprop)
want probes && tools+=(xlogo xprop)
want gui && tools+=(xprop xlogo)
if want gui && [[ -z $gui_tests || ,$gui_tests, == *,preview,* ]]; then
    tools+=(ffmpeg)
fi
[[ -z $display ]] && tools+=(Xvfb)
[[ -n $wm ]] && tools+=("$wm" xprop xlogo wmctrl)
[[ -n $deb ]] && tools+=(dpkg-deb)
for t in "${tools[@]}"; do
    command -v "$t" > /dev/null || { echo "run-tests: $t is missing" >&2; exit 2; }
done
[[ -f $sdk/lib/axrt.specs ]] || { echo "run-tests: no AxRT build in $axrt_work" >&2; exit 2; }
case $work in
    /|"$HOME"|"$repo"|"$repo"/*) echo "run-tests: refusing work directory $work" >&2; exit 2 ;;
esac

results=()
failed=0
record() { # record <name> <status>
    results+=("$([[ $2 == 0 ]] && echo PASS || echo FAIL) $1")
    [[ $2 == 0 ]] || failed=$((failed + 1))
}

# the installation of an earlier --deb run is read-only
[[ -d $work/root ]] && chmod -R u+w -- "$work"
rm -rf "$work"
mkdir -p "$work/logs" "$work/home" "$work/files" "$work/probes"
logs=$work/logs
run=$work/run
echo "work directory: $work"

if [[ -n $deb ]]; then
    # The run directory of a system installation: the package unpacked and
    # made read-only, and the user's directory that its command makes
    # (axrt/make-deb.sh, run-dopus); the tests reach it as run
    run=$work/home/.local/share/dopus5
    { dpkg-deb -x "$deb" "$work/root" && chmod -R a-w -- "$work/root" &&
        HOME=$work/home XDG_DATA_HOME=$work/home/.local/share DOPUS_INSTANCE_ONLY=1 \
            "$work/root/usr/bin/linux-opus" && ln -s "$run" "$work/run"; } > "$logs/prepare-run.log" 2>&1 || {
        tail -n 20 "$logs/prepare-run.log"; echo "run-tests: the installation of $deb failed" >&2; exit 1; }
else
    # The run directory from the current build
    SANITIZE=$sanitize "$repo/axrt/prepare-run.sh" "$axrt_work" "$run" > "$logs/prepare-run.log" 2>&1 || {
        tail -n 20 "$logs/prepare-run.log"; echo "run-tests: prepare-run.sh failed" >&2; exit 1; }
fi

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

# The GUI tests click where the fonts of the default environment (topaz)
# put things, so the fonts of the Linux desktop stay off for them: DOpus
# turns them on once in a new environment (Program/environment.c), and both
# environments get that done with the option off; the fonts part turns them
# on itself
for env_file in "$run/DOpus5/Environment/default" "$run/DOpus5/Environment/workbench"; do
    [[ -f $env_file ]] || continue
    python3 -B "$tests/envflags.py" "$env_file" +LINUX_FONTS_SET -LINUX_FONTS ||
        echo "run-tests: unexpected environment $env_file, the GUI tests will fail" >&2
done
# and so do the screen and system fonts: the sanitizer runs start DOpus
# through run-dopus, whose linuxfonts.py takes those of the desktop unless
# dopus/LinuxFonts is 0 (DOpus keeps it at 0 with the option off)
fonts_switch=$run/USERSYS/Prefs/Env-Archive/dopus/LinuxFonts
mkdir -p "${fonts_switch%/*}"
echo 0 > "$fonts_switch"

# Pictures of gui-images.sh (pictures.py): the lister toolbar shows a PNG
# with an alpha channel (Parent), a JPEG (All) and a PNG icon (both Root
# buttons, as RootX.info: a name of the same length keeps the button bank a
# valid IFF file)
export PICTURES=$work/pictures
mkdir -p "$PICTURES"
if { want gui || want memcheck; } && [[ -z $gui_tests || ,$gui_tests, == *,images,* ]]; then
    # The decoder test also makes the ILBM and its reference pixels for Show.
    if ! { gcc -O2 -Wall -Wextra -I"$repo/source/Library" "$tests/dialog-ilbm.c" \
            "$repo/source/Library/linux_dialog_ilbm.c" -o "$work/probes/dialog-ilbm" \
            $(pkg-config --cflags --libs gdk-pixbuf-2.0) &&
            "$work/probes/dialog-ilbm" --make "$PICTURES"; } > "$logs/dialog-ilbm.log" 2>&1; then
        cat "$logs/dialog-ilbm.log" >&2
        exit 1
    fi
fi
toolbar=$run/DOpus5/Buttons/Toolbar
if python3 "$tests/pictures.py" make "$PICTURES" &&
    pnmtojpeg -quality=100 -sample=1x1 "$PICTURES/photo.ppm" > "$PICTURES/photo.jpg" 2> /dev/null &&
    jpegtopnm "$PICTURES/photo.jpg" > "$PICTURES/photo-decoded.ppm" 2> /dev/null &&
    python3 -c 'import sys
s = open(sys.argv[1], "rb").read()
if s.count(b"dopus5:images/Root.small") != 2:
    sys.exit(1)
open(sys.argv[1], "wb").write(s.replace(b"dopus5:images/Root.small", b"dopus5:images/RootX.info"))' "$toolbar"; then
    cp "$PICTURES/alpha.png" "$run/DOpus5/Images/Parent.small"
    cp "$PICTURES/photo.jpg" "$run/DOpus5/Images/All.small"
    cp "$PICTURES/icon.png" "$run/DOpus5/Images/RootX.info"
else
    echo "run-tests: pictures for gui-images.sh not made, gui-images.sh will fail" >&2
fi

# Icon theme fixture and the environment of DOpus and of the tests
python3 "$tests/theme.py" make "$work/xdg"
# GTK reads the MIME database and the compiled GSettings schemas from the
# isolated XDG data directory, alongside the test icon theme.
cp -RL -- /usr/share/mime "$work/xdg/mime" &&
    cp -R -- /usr/share/thumbnailers "$work/xdg/thumbnailers" &&
    install -D -m 644 -- /usr/share/glib-2.0/schemas/gschemas.compiled "$work/xdg/glib-2.0/schemas/gschemas.compiled" || {
    echo "run-tests: could not copy the GTK data files" >&2; exit 1; }
real_home=$HOME
if [[ -z ${XAUTHORITY:-} && -f $real_home/.Xauthority ]]; then
    export XAUTHORITY=$real_home/.Xauthority
fi
# the window manager reads its GSettings schemas from the system data dirs
host_data_dirs=${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
export HOME=$work/home XDG_CONFIG_HOME=$work/home/.config XDG_CACHE_HOME=$work/home/.cache
# also where the start watchdog of AxRT saves its report
export XDG_STATE_HOME=$work/home/.local/state
export DOPUS_PORTABLE=1
unset DOPUS_ENVIRONMENT_DIR
export XDG_DATA_HOME=$work/home/.local/share XDG_DATA_DIRS=$work/xdg
mkdir -p "$XDG_CONFIG_HOME/gtk-3.0"
printf '[Settings]\ngtk-icon-theme-name=hicolor\n' > "$XDG_CONFIG_HOME/gtk-3.0/settings.ini"
export TEST_WORK=$work/files
printf 'XDG_DOCUMENTS_DIR="%s/mime/drawer"\n' "$TEST_WORK" > "$XDG_CONFIG_HOME/user-dirs.dirs"
# start at login (Environment, Startup page; gui-environment.sh): the entry
# run-dopus names, for DOpus started without it; the user's autostart
# directory is in the run's HOME
if [[ -n $deb ]]; then
    autostart_entry=$work/root/usr/share/applications/linux-opus.desktop
    # GIO resolves TryExec and Exec through PATH, as on an installed system.
    export PATH=$work/root/usr/bin:$PATH
else
    autostart_entry=$run/dopus5-axrt.desktop
fi
export DOPUS_AUTOSTART_ENTRY=$autostart_entry
# a failing GUI step leaves a screenshot here (lib.sh)
export SHOT_DIR=$logs/shots
# RAM: of the AxRT programs of the tests (probes, DOpus), apart from the one
# of the session: the runtime takes a directory of the user with mode 0700
export AXRT_RAM_DIR=$work/ram
mkdir -m 700 "$AXRT_RAM_DIR"
# the XDG desktop directory, which the desktop of DOpus shows (gui-desktop.sh)
mkdir -p "$HOME/Desktop"
# xdg-open, gio, the terminal, lp, gnome-disks and code of the desktop that
# only record what DOpus hands to the desktop (gui-open.sh, gui-execute.sh,
# gui-menus.sh, gui-media.sh): "<working directory>|<arguments>" in
# $TEST_WORK/<name>.log
mkdir -p "$work/bin"
for fake in xdg-open gio x-terminal-emulator lp gnome-disks code; do
    # shellcheck disable=SC2016 # $PWD and $* belong to the fake script
    printf '#!/bin/sh\nprintf "%%s|%%s\\n" "$PWD" "$*" >> "$TEST_WORK/%s.log"\n' "$fake" > "$work/bin/$fake"
    chmod +x "$work/bin/$fake"
done
# the terminal also runs what it gets after -e, as a terminal does, with
# its output in $TEST_WORK/x-terminal-emulator.out (its input is /dev/null:
# "Press Enter" ends at once)
# shellcheck disable=SC2016 # $1, $@ and $TEST_WORK belong to the fake script
printf '[ "$1" = -e ] && shift && exec "$@" >> "$TEST_WORK/x-terminal-emulator.out" 2>&1\n' >> "$work/bin/x-terminal-emulator"
# lp also keeps what it prints in $TEST_WORK/lp.out: PrintDir hands it a
# temporary file of the listing that DOpus deletes (gui-wrap.sh)
# shellcheck disable=SC2016 # $f and $TEST_WORK belong to the fake script
printf 'for f; do [ -f "$f" ] && cat "$f" >> "$TEST_WORK/lp.out"; done\n' >> "$work/bin/lp"
export PATH=$work/bin:$PATH
# No check for a new version in the run: it would ask GitHub a minute after
# each start (gui-update.sh points it at update-fake.c)
export DOPUS_UPDATE_URL=
# The desktop application of the run, for plain text, PNG pictures and MP4
# video. Tests record which files reach xdg-open.
mkdir -p "$XDG_DATA_HOME/applications"
printf '[Desktop Entry]\nType=Application\nName=DOpus Test Viewer\nExec=true %%f\nMimeType=text/plain;image/png;video/mp4;\n' \
    > "$XDG_DATA_HOME/applications/dopus-test-viewer.desktop"
printf '[MIME Cache]\ntext/plain=dopus-test-viewer.desktop;\nimage/png=dopus-test-viewer.desktop;\nvideo/mp4=dopus-test-viewer.desktop;\n' \
    > "$XDG_DATA_HOME/applications/mimeinfo.cache"

# running <pid>: the process exists and is not a zombie
running() {
    local st
    st=$(sed 's/.*) //' "/proc/$1/stat" 2>/dev/null) || return 1
    [[ -n $st && ${st:0:1} != Z ]]
}

xvfb_pid=
wm_pid=
bus_pid=
system_bus_pid=
test_pid=
cleanup() {
    local p
    [[ -n $test_pid ]] && kill "$test_pid" 2>/dev/null
    for p in $(pgrep -x DirectoryOpus) ${vg_pid:-}; do
        [[ $(readlink "/proc/$p/cwd" 2>/dev/null) == "$run" ]] && kill -KILL "$p" 2>/dev/null
    done
    [[ -n $wm_pid ]] && kill "$wm_pid" 2>/dev/null
    [[ -n $bus_pid ]] && kill "$bus_pid" 2>/dev/null
    [[ -n $system_bus_pid ]] && kill "$system_bus_pid" 2>/dev/null
    [[ -n $xvfb_pid ]] && kill "$xvfb_pid" 2>/dev/null
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [[ -z $display ]]; then
    # Xvfb chooses a free display and reports it after it starts listening.
    Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp \
        3> "$logs/xvfb.display" > "$logs/xvfb.log" 2>&1 &
    xvfb_pid=$!
    for i in $(seq 50); do
        if read -r n < "$logs/xvfb.display" && [[ $n =~ ^[0-9]+$ ]]; then
            display=:$n
            break
        fi
        running "$xvfb_pid" || break
        sleep 0.2
    done
    [[ -n $display ]] || { echo "run-tests: Xvfb did not open a display (see $logs/xvfb.log)" >&2; exit 1; }
fi
export DISPLAY=$display
# A session bus of the run, with the services of the system as on the bus of
# a desktop: the DOpus of the tests puts its icon in the tray of gui-tray.sh
# (tray-watcher.c), not in a panel of the desktop
mkdir -p "$work/bus"
read -r bus_address bus_pid < <(XDG_DATA_DIRS=$host_data_dirs dbus-daemon --session \
    --address="unix:dir=$work/bus" --fork --print-address=1 --print-pid=1 2> "$logs/dbus.log" | paste -sd ' ')
[[ $bus_pid =~ ^[0-9]+$ ]] || { echo "run-tests: dbus-daemon did not start (see $logs/dbus.log)" >&2; exit 1; }
export DBUS_SESSION_BUS_ADDRESS=$bus_address
# A system bus of the run without the services of the system: UDisks2 there
# is the one of the tests (udisks-fake.c), so a test never renames a disk
mkdir -p "$work/system-bus"
read -r system_bus_address system_bus_pid < <(XDG_DATA_HOME=$work/system-bus XDG_DATA_DIRS=$work/system-bus \
    dbus-daemon --session --address="unix:dir=$work/system-bus" --fork --print-address=1 --print-pid=1 \
    2> "$logs/system-dbus.log" | paste -sd ' ')
[[ $system_bus_pid =~ ^[0-9]+$ ]] || { echo "run-tests: the system bus did not start (see $logs/system-dbus.log)" >&2; exit 1; }
export DBUS_SYSTEM_BUS_ADDRESS=$system_bus_address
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

# The GUI tests run DOpus in a user and mount namespace of its own when the
# system gives one to a user (not in the container), which adds
# gui-media.sh: it mounts a medium there (tests/mountns.py)
mount_ns=()
if unshare --user --map-current-user --mount true 2> /dev/null; then
    mount_ns=(unshare --user --map-current-user --mount --)
fi

# The container runs as root. The programs under test must still observe
# read-only Trash directories and unreadable icon files.
respect_modes=()
if ((EUID == 0)); then
    respect_modes=(setpriv "--bounding-set=-dac_override,-dac_read_search")
fi

# start_dopus <log> <command...>: starts DOpus from the run directory and
# waits until its lister window is on the screen (left of the middle; the
# start-up picture comes first); sets dopus_pid. The start watchdog of AxRT
# reports a start still in the runtime after half of START_LIMIT; a DOpus
# without a lister at the limit leaves the stacks of its threads in
# <log>-hang.txt (tests/hang-dump.sh).
start_dopus() {
    local log=$1 i limit=${START_LIMIT:-120}
    # These independent GUI cases start with the Environment's saved layout.
    # The session test below exercises restarts against its own profile.
    rm -f -- "$run/DOpus5/Environment/.sessions/default"
    # Clear the test cache before startup. Once an icon is in memory,
    # showing it again does not recreate a removed .info file.
    rm -rf -- "$work/home/.cache/dopus5/mime-icons"
    shift
    (cd "$run" && LD_LIBRARY_PATH=$run/lib AXRT_WINDOW_ICON=$run/window-icon.argb AXRT_FORBID_DIAG=1000 \
        AXRT_START_WATCHDOG=$((limit * 500)) exec "$@") > "$log" 2>&1 < /dev/null &
    dopus_pid=$!
    for ((i = 0; i < limit; i++)); do
        running "$dopus_pid" || return 1
        lister_window left > /dev/null && { sleep "${START_SETTLE:-5}"; return 0; }
        sleep 1
    done
    bash "$tests/hang-dump.sh" "$dopus_pid" "${log%.log}-hang.txt"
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
    local log=$1 script=$2 status name
    shift 2
    name=${script#gui-}; name=${name%.sh}
    [[ -z $gui_tests || ,$gui_tests, == *,$name,* ]] || return 0
    DOPUS_PID=$dopus_pid DOPUS_LOG=$log "$tests/$script" "$@" > >(tee -a "$logs/gui.log") 2>&1 &
    test_pid=$!
    wait "$test_pid"
    status=$?
    test_pid=
    record "${GUI_PREFIX:-}$script" "$status"
}

# build_xwdlines: the line counter for screenshots (tests/xwdlines.c), a
# host program, unless it is there already; sets XWDLINES
build_xwdlines() {
    export XWDLINES=$work/xwdlines
    [[ -x $XWDLINES ]] || gcc -O2 -Wall -o "$XWDLINES" "$tests/xwdlines.c" > "$logs/xwdlines-build.log" 2>&1
}

# build_probe <name>: tests/probes/<name>.c for AxRT into the work directory
build_probe() {
    local -a extra=()
    if [[ $1 == xadreader ]]; then
        local xad=$repo/source/Modules/xadopus
        extra=(-DDOPUS_AXRT -DARCH=x86_64 -I"$xad" -I"$repo/source/Include" -I"$repo/source" "$xad/XADopus_linux.c" -larchive)
    elif [[ $1 == ftpprogress || $1 == ftperrors || $1 == groupfile || $1 == appiconlabel || $1 == getsizes || $1 == toolbar ]]; then
        # hold sources of the module or of DOpus, whose other functions are missing
        extra=(-DDOPUS_AXRT -DARCH=x86_64 -Wno-cpp -I"$repo/source/Include" -I"$repo/source/Modules/ftp/init" -I"$repo/source"
            -fno-strict-aliasing "-Wl,-z,lazy,--unresolved-symbols=ignore-all")
    elif [[ $1 == wake ]]; then
        extra=(-DDOPUS_AXRT -DARCH=x86_64 -Wno-cpp -I"$repo/source/Include" -I"$repo/source"
            "$repo/source/Program/linux_wake.c" "$repo/source/Program/linux_wake_host.c")
    fi
    gcc -specs="$sdk/lib/axrt.specs" -I"$sdk/include" -idirafter "$repo/source/Include" -fPIC -O2 -g -Wall -Wno-pointer-sign "$tests/probes/$1.c" \
        "${extra[@]}" "$sdk/lib/axrt.ld" -L"$sdk/lib" -shared -o "$work/probes/$1" > "$logs/probe-$1-build.log" 2>&1
}

# frames_start <log name> [variable=value...]: starts probes/frames.c,
# whose steps follow the files frames-step<n> (frames_step <n>); sets
# frames_pid, and frames_window to the X window once the probe is ready.
# frames_wait <log> <pattern> [limit s] waits for a line of the probe;
# frames_end ends it. frame_sum <window> <rows>: checksum of the top rows
# of an X window
frames_step() { touch "$work/frames-step$1"; }
frames_wait() {
    local i
    for ((i = 0; i < ${3:-20} * 10; i++)); do
        grep -q "$2" "$1" && return 0
        kill -0 "$frames_pid" 2>/dev/null || return 1
        sleep 0.1
    done
    return 1
}
frames_start() {
    local log=$logs/probe-frames-$1.log
    shift
    rm -f "$work"/frames-step*
    (cd "$run" && LD_LIBRARY_PATH=$run/lib FRAMES_STEP=ROOT:${work#/}/frames-step env "$@" \
        timeout 180 "$work/probes/frames") > "$log" 2>&1 < /dev/null &
    frames_pid=$!
    frames_window=
    frames_wait "$log" '^ready' 60 &&
        frames_window=$(xdotool search --name '^frames probe$' 2>/dev/null | head -n 1)
    [[ -n $frames_window ]]
}
frames_end() { frames_step 9; wait "$frames_pid"; rm -f "$work"/frames-step*; }
frame_sum() { xwd -silent -id "$1" 2>/dev/null | xwdtopnm 2>/dev/null | pnmcut -top 0 -height "$2" 2>/dev/null | md5sum; }
# frames_midway <xwininfo line> <value>: that number of the window during a
# drag, as soon as it is larger than the value or after 5 s
frames_midway() {
    local i now=
    for ((i = 0; i < 50; i++)); do
        now=$(xwininfo -id "$frames_window" 2>/dev/null | sed -n "s/^ *$1: *//p")
        ((${now:-0} > $2)) && break
        sleep 0.1
    done
    echo "$now"
}
# frame_extents <window>: _NET_FRAME_EXTENTS of a window as "l, r, t, b",
# nothing without the property
frame_extents() { xprop -id "$1" _NET_FRAME_EXTENTS 2>/dev/null | sed -n 's/.*= //p'; }

# frames_host: the frame of the window manager (AxRT WA_HostDecoration),
# under the window manager of --wm: probes/frames.c with FRAMES_HOST. The
# window manager draws the title bar, so _NET_FRAME_EXTENTS has a top and
# Intuition a thin top border, where the same window without the frame has
# no frame of the window manager; the window stays at the place it asked
# for; the actions of the frame follow the gadgets (no close without a close
# gadget); closing from the window manager (as the panel does) sends
# IDCMP_CLOSEWINDOW only with a close gadget; maximise and back resize the
# window in Intuition; minimise and restore; a drag of the title bar of the
# frame and of the size gadget of Intuition move and resize the window
frames_host() {
    local log plain_top top ext box actions r g
    build_probe frames || { record "frames: probe build" 1; return; }
    # without the frame; maximised from the window manager (a key), the
    # window in Intuition takes the new place and size at once
    log=$logs/probe-frames-wm-plain.log
    r=1
    box=
    if frames_start wm-plain; then
        sleep 1
        read -r _ plain_top <<< "$(grep '^ready' "$log")"
        # no extents at all, or all of them 0
        ext=$(frame_extents "$frames_window")
        [[ -z $ext || $ext == "0, 0, 0, 0" ]] && r=0
        wmctrl -i -r "$frames_window" -b add,maximized_vert,maximized_horz
        sleep 1.5
        frames_step 2; sleep 1
        box=$(grep '^box' "$log" | tail -n 1)
    fi
    frames_end
    record "frames: a window of Intuition has no frame of the window manager (extents ${ext:-none})" $r
    read -r _ bx by bw bh <<< "$box"
    r=1; [[ $bx == 0 && $by == 0 && ${bw:-0} -gt 1000 && ${bh:-0} -gt 600 ]] && r=0
    record "frames: maximised by the window manager, the window of Intuition moves and grows ($box)" $r
    # the drag bar and the size gadget of Intuition under the window manager:
    # it moves and resizes the X window during the drag (AxRT,
    # _NET_WM_MOVERESIZE), Intuition knows the new box afterwards, and the
    # next click reaches a gadget (the release went to the window manager)
    log=$logs/probe-frames-wm-drag.log
    if frames_start wm-drag; then
        sleep 1
        # a quick click on the drag bar stays a click: nothing moves
        xdotool mousemove 210 66 click 1; sleep 1
        frames_step 2; sleep 1
        box=$(grep '^box' "$log" | tail -n 1)
        r=1; [[ $box == "box 60 60 300 160" ]] && r=0
        record "frames: a quick click on the drag bar of Intuition moves nothing ($box)" $r
        xdotool mousemove 210 66 mousedown 1; sleep 0.4
        xdotool mousemove 230 76; sleep 0.4; xdotool mousemove 250 86
        mid=$(frames_midway 'Absolute upper-left X' 60)
        xdotool mousemove 290 106; sleep 0.4; xdotool mouseup 1
        sleep 1.5
        frames_step 2; sleep 1
        box=$(grep '^box' "$log" | tail -n 1)
        r=1; [[ ${mid:-60} -gt 60 && $box == "box 140 100 300 160" ]] && r=0
        record "frames: the drag bar of Intuition moves the window with the window manager, during the drag (x ${mid:-?} midway, $box)" $r
        # no outline left on the screen: left of the window, where the old
        # place was, the root window stays black
        left=$(xwd -silent -root 2>/dev/null | xwdtopnm 2>/dev/null |
            pnmcut -left 0 -top 40 -width 135 -height 240 2>/dev/null | pamsumm -sum -brief 2>/dev/null)
        r=1; [[ $left == 0 ]] && r=0
        record "frames: no outline of the drag left on the screen (sum of the pixels left of the window ${left:-?})" $r
        # the size gadget, bottom right corner: 50 wider, 30 higher
        xdotool mousemove $((140 + 300 - 5)) $((100 + 160 - 5)) mousedown 1; sleep 0.4
        xdotool mousemove $((140 + 300 + 15)) $((100 + 160 + 10))
        midw=$(frames_midway Width 300)
        xdotool mousemove $((140 + 300 + 45)) $((100 + 160 + 25)); sleep 0.4; xdotool mouseup 1
        r=1; frames_wait "$log" '^event newsize 350 190' 10 && [[ ${midw:-300} -gt 300 ]] && r=0
        record "frames: the size gadget of Intuition resizes the window with the window manager, during the drag (width ${midw:-?} midway)" $r
        # a click on the close gadget afterwards arrives (its middle: the
        # gadget starts about 8 pixels from the left edge)
        sleep 1
        xdotool mousemove $((140 + 15)) $((100 + 15)) click 1
        r=1; frames_wait "$log" '^event closewindow' 10 && r=0
        record "frames: after the drags a click reaches the close gadget (no button left down)" $r
    else
        record "frames: window for the drags" 1
    fi
    frames_end
    # with the frame
    log=$logs/probe-frames-wm-host.log
    if ! frames_start wm-host FRAMES_HOST=1; then
        frames_end
        record "frames: window with the frame of the window manager" 1
        return
    fi
    sleep 1.5
    read -r _ top <<< "$(grep '^ready' "$log")"
    ext=$(frame_extents "$frames_window")
    r=1; [[ $ext =~ ^[0-9]+,\ [0-9]+,\ ([0-9]+),\ [0-9]+$ ]] && ((BASH_REMATCH[1] > 0 && top < plain_top)) && r=0
    record "frames: the window manager draws the title bar, Intuition a thin top border (extents ${ext:-none}, BorderTop $top, without the frame $plain_top)" $r
    g=$(xwininfo -id "$frames_window" 2>/dev/null | awk '/Absolute upper-left [XY]/ { printf "%s ", $4 }')
    r=1; [[ $g == "60 60 " ]] && r=0
    record "frames: the window at the place it asked for, the frame around it (${g:-none})" $r
    actions=$(xprop -id "$frames_window" _NET_WM_ALLOWED_ACTIONS 2>/dev/null)
    r=0
    for a in CLOSE MAXIMIZE_HORZ MAXIMIZE_VERT MINIMIZE MOVE RESIZE; do
        [[ $actions == *_NET_WM_ACTION_$a* ]] || r=1
    done
    record "frames: the frame closes, maximises, minimises, moves and resizes" $r
    wmctrl -i -c "$frames_window"
    r=1; frames_wait "$log" '^event closewindow' 10 && r=0
    record "frames: closing from the window manager sends IDCMP_CLOSEWINDOW" $r
    wmctrl -i -r "$frames_window" -b add,maximized_vert,maximized_horz
    r=1
    if frames_wait "$log" '^event newsize' 10; then
        sleep 1
        frames_step 2
        frames_wait "$log" '^box' 10 && box=$(grep '^box' "$log" | tail -n 1)
        read -r _ _ _ bw bh <<< "$box"
        ((${bw:-0} > 1000 && ${bh:-0} > 600)) && r=0
    fi
    record "frames: maximised from the window manager, the window in Intuition grows ($box)" $r
    wmctrl -i -r "$frames_window" -b remove,maximized_vert,maximized_horz
    sleep 1.5
    frames_step 2; sleep 1
    box=$(grep '^box' "$log" | tail -n 1)
    r=1; [[ $box == "box 60 60 300 160" ]] && r=0
    record "frames: back from maximised, the window as before ($box)" $r
    xdotool windowminimize "$frames_window"
    sleep 1
    r=1; xprop -id "$frames_window" WM_STATE 2>/dev/null | grep -q 'Iconic' && r=0
    wmctrl -i -a "$frames_window"; sleep 1
    xprop -id "$frames_window" WM_STATE 2>/dev/null | grep -q 'Normal' || r=1
    record "frames: minimised from the window manager and restored" $r
    # a drag of the title bar of the frame, 80 to the right and 40 down
    read -r _ _ etop _ <<< "${ext//,/}"
    [[ $etop =~ ^[0-9]+$ ]] || etop=0
    xdotool mousemove 160 $((60 - etop / 2)) mousedown 1 mousemove 200 $((80 - etop / 2)) mousemove 240 $((100 - etop / 2)) mouseup 1
    sleep 1.5
    frames_step 2; sleep 1
    box=$(grep '^box' "$log" | tail -n 1)
    r=1; [[ $box == "box 140 100 300 160" ]] && r=0
    record "frames: a drag of the title bar of the window manager moves the window ($box)" $r
    # the size gadget of Intuition, bottom right corner, 50 wider, 30 higher;
    # Intuition follows a drag in steps (quick ones end it unchanged)
    xdotool mousemove 434 254; sleep 0.5
    xdotool mousedown 1; sleep 0.5
    xdotool mousemove 450 264; sleep 0.4
    xdotool mousemove 470 276; sleep 0.4
    xdotool mousemove 484 284; sleep 0.5
    xdotool mouseup 1
    sleep 1.5
    frames_step 2; sleep 1
    box=$(grep '^box' "$log" | tail -n 1)
    r=1; [[ $box == "box 140 100 350 190" ]] && r=0
    record "frames: the size gadget of Intuition resizes the window in the frame ($box)" $r
    frames_end
    # without a close gadget: no close action, and a close from the window
    # manager does not reach the window
    log=$logs/probe-frames-wm-noclose.log
    r=1
    if frames_start wm-noclose FRAMES_HOST=1 FRAMES_NOCLOSE=1; then
        sleep 1.5
        actions=$(xprop -id "$frames_window" _NET_WM_ALLOWED_ACTIONS 2>/dev/null)
        wmctrl -i -c "$frames_window"
        sleep 2
        [[ -n $actions && $actions != *_NET_WM_ACTION_CLOSE* ]] && ! grep -q '^event closewindow' "$log" && r=0
    fi
    frames_end
    record "frames: without a close gadget the frame does not close the window" $r
}

# hold_pl_layout: the pl layout of X for a probe that types; no_keys is 1
# when the server did not take it (pl_layout). Xvfb resets its keymap when
# its last client leaves, so xprop holds the display while the layout is
# set. release_pl_layout gives the display its own layout again
hold_pl_layout() {
    # xprop is connected once it prints its first line
    stdbuf -oL xprop -root -spy > "$work/keyboard-holder" 2>&1 &
    holder=$!
    for _ in $(seq 50); do
        [[ -s $work/keyboard-holder ]] && break
        sleep 0.1
    done
    layout=$(setxkbmap -query | awk '$1 == "layout:" { print $2 }')
    setxkbmap -layout pl
    no_keys=1; pl_layout && no_keys=
}
release_pl_layout() {
    setxkbmap -layout "${layout:-us}"
    kill "$holder" 2> /dev/null
    wait "$holder" 2> /dev/null
    rm -f "$work/keyboard-holder"
}

if want probes; then
    echo "== probes"
    # T: is the /tmp of the host; Execute's temporary scripts (Startup-Sequence
    # runs S:User-Startup) must not stay there after a program
    tmp_scripts() { find /tmp -maxdepth 1 -name 'Tmp1*' -user "$(id -u)" 2>/dev/null | sort; }
    scripts_before=$(tmp_scripts)
    mkdir -p "$TEST_WORK/meta" "$TEST_WORK/icons"
    cp "$work/xdg/icons/hicolor/48x48/mimetypes/text-x-generic.png" "$TEST_WORK/icons/a.info"
    cp "$work/xdg/icons/hicolor/48x48/mimetypes/image-x-generic.png" "$TEST_WORK/icons/b.info"
    for src in "$tests"/probes/*.c; do
        name=$(basename "$src" .c)
        if ! build_probe "$name"; then
            record "probe $name (build)" 1
            continue
        fi
        [[ $name == windowbox || $name == frames || $name == dialogs || $name == mounts || $name == startwatchdog ||
            $name == keyboard ]] && continue # below
        probe_prefix=()
        if [[ $name == cleanup ]]; then
            probe_prefix=("${respect_modes[@]}")
        elif [[ $name == xadreader ]]; then
            head -c 102400 /dev/zero > "$TEST_WORK/large.bin"
            printf 'expected\n' > "$TEST_WORK/small.txt"
            bsdtar -cf "$run/sample.tar" -C "$TEST_WORK" large.bin small.txt
        elif [[ $name == requester ]]; then
            hold_pl_layout
            probe_prefix=(env REQUESTER_NO_KEYS="$no_keys")
            [[ -z $no_keys ]] || echo "SKIP probe requester, the keys: the X server did not take the pl layout"
        fi
        (cd "$run" && LD_LIBRARY_PATH=$run/lib META_DIR=ROOT:${TEST_WORK#/}/meta \
            ICON_A=ROOT:${TEST_WORK#/}/icons/a ICON_B=ROOT:${TEST_WORK#/}/icons/b PICTURES_DIR=ROOT:${PICTURES#/} \
            DOPUS_DIR=ROOT:${run#/}/DOpus5 \
            "${probe_prefix[@]}" timeout 180 "$work/probes/$name") > "$logs/probe-$name.log" 2>&1 < /dev/null
        [[ $name == requester ]] && release_pl_layout
        grep -q "^result: PASS" "$logs/probe-$name.log"
        status=$?
        record "probe $name" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe $name"
    done
    # The start watchdog of AxRT (104). A Package-Startup that waits keeps the
    # program process in its preparations past AXRT_START_WATCHDOG: the report
    # names that phase, the exec state and the threads with their stacks, on
    # stderr and in $XDG_STATE_HOME/axrt, and the program still runs. Once the
    # program runs its own code, a longer run gives no report.
    if [[ -x $work/probes/startwatchdog ]]; then
        wd_dir=$work/watchdog wd_state=$TEST_WORK/watchdog-state
        rm -rf -- "$wd_dir" "$wd_state"
        mkdir -p "$wd_dir/S"
        cp "$work/probes/startwatchdog" "$wd_dir/"
        printf 'Wait 5\n' > "$wd_dir/S/Package-Startup"
        log=$logs/probe-startwatchdog.log
        (cd "$run" && LD_LIBRARY_PATH=$run/lib AXRT_START_WATCHDOG=2500 XDG_STATE_HOME=$wd_state \
            timeout 180 "$wd_dir/startwatchdog") > "$log" 2>&1 < /dev/null
        status=$?
        report=$wd_state/axrt/start-startwatchdog.txt
        r=1
        if ((status == 0)) && grep -q '^result: PASS' "$log" &&
            grep -Eq '^<<WARNING>>: AxRT start watchdog: startwatchdog \(pid [0-9]+\) has not started after 2[5-9][0-9]{2} ms$' "$log" &&
            grep -q '^  phase: the program process prepares the program' "$log" &&
            grep -q '^  exec: Forbid(): ' "$log" &&
            grep -Eq '^  exec: waiting tasks: [1-9]' "$log" &&
            grep -Eq '^    thread [0-9]+ "AxRT watchdog" R, .*\(this report\)$' "$log" &&
            grep -Eq '^      stack \(frame chain\): .*\.library\+0x' "$log" &&
            grep -qxF "<<WARNING>>: AxRT start watchdog: end of report, also in $report" "$log" &&
            [[ $(grep -c 'AxRT start watchdog: .* has not started' "$log") == 1 ]] &&
            head -n 1 "$report" | grep -q 'AxRT start watchdog: startwatchdog (pid' &&
            tail -n 1 "$report" | grep -qF 'end of report, also in'; then
            r=0
        fi
        record "probe startwatchdog: AxRT reports a start that takes longer than AXRT_START_WATCHDOG" $r
        echo "$([[ $r == 0 ]] && echo PASS || echo FAIL) probe startwatchdog (report)"
        log=$logs/probe-startwatchdog-quiet.log
        (cd "$run" && LD_LIBRARY_PATH=$run/lib AXRT_START_WATCHDOG=2500 XDG_STATE_HOME=$wd_state/quiet \
            STARTWATCHDOG_RUN=4 timeout 180 "$work/probes/startwatchdog") > "$log" 2>&1 < /dev/null
        status=$?
        r=1
        ((status == 0)) && grep -q '^result: PASS' "$log" && ! grep -q 'AxRT start watchdog' "$log" &&
            [[ ! -e $wd_state/quiet ]] && r=0
        record "probe startwatchdog: no report once the program runs its own code" $r
        echo "$([[ $r == 0 ]] && echo PASS || echo FAIL) probe startwatchdog (quiet)"
        rm -rf -- "$wd_dir"
    fi
    # windowbox_probe <log name>: probes/windowbox.c keeps its window open
    # until xdotool has measured it; prints the X window as "<w>x<h> at <x>,<y>"
    # (or none), followed by ", probe FAIL" when the probe itself failed
    windowbox_probe() {
        local log=$logs/probe-windowbox-$1.log pid window box=none
        rm -f "$work/windowbox-done"
        (cd "$run" && LD_LIBRARY_PATH=$run/lib WINDOWBOX_DONE=ROOT:${work#/}/windowbox-done \
            timeout 120 "$work/probes/windowbox") > "$log" 2>&1 < /dev/null &
        pid=$!
        for _ in $(seq 600); do
            grep -q '^ready' "$log" && break
            kill -0 "$pid" 2>/dev/null || break
            sleep 0.1
        done
        window=$(xdotool search --name '^windowbox probe$' 2>/dev/null | head -n 1)
        [[ -n $window ]] &&
            box=$(eval "$(window_shell "$window")" && echo "${WIDTH}x$HEIGHT at $X,$Y")
        touch "$work/windowbox-done"
        wait "$pid"
        rm -f "$work/windowbox-done"
        grep -q "^result: PASS" "$log" || box="$box, probe FAIL"
        echo "$box"
    }
    if [[ -x $work/probes/windowbox ]]; then
        # ChangeWindowBox() moves and resizes the X window too (AxRT 069)
        box=$(windowbox_probe plain)
        status=1; [[ $box == "240x160 at 60,50" ]] && status=0
        record "probe windowbox: ChangeWindowBox() moves and resizes the X window (X window $box)" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe windowbox (X window $box)"
        # The same with the atoms of a window manager on the display and none
        # running, as after it quit (AxRT 070). xlogo holds the display, else
        # the X server resets when xprop leaves and forgets the atom
        xlogo -geometry 20x20+1200+700 > /dev/null 2>&1 &
        holder=$!
        for _ in $(seq 50); do
            xdotool search --class '^XLogo$' > /dev/null 2>&1 && break
            sleep 0.1
        done
        xprop -root -f _DOPUS_TESTS 32a -set _DOPUS_TESTS _NET_MOVERESIZE_WINDOW
        box=$(windowbox_probe atoms)
        grep -q "WSL workaround" "$logs/probe-windowbox-atoms.log" && box="$box, no atoms"
        kill "$holder"; wait "$holder" 2>/dev/null
        status=1; [[ $box == "240x160 at 60,50" ]] && status=0
        record "probe windowbox: the same with the atoms of a window manager that quit (X window $box)" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe windowbox, atoms without a window manager (X window $box)"
    fi
    # The keyboard of the X layout: probes/keyboard.c gets a, AltGr+a and
    # Shift+AltGr+a of the pl layout in a string gadget, and X gets the title
    # of its window as UTF-8, a byte outside UTF-8 as U+FFFD. A server that
    # does not take the layout gets no keys: then only the title counts
    if [[ -x $work/probes/keyboard ]]; then
        log=$logs/probe-keyboard.log
        rm -f "$work/keyboard-done"
        hold_pl_layout
        (cd "$run" && LD_LIBRARY_PATH=$run/lib KEYBOARD_DONE=ROOT:${work#/}/keyboard-done \
            KEYBOARD_NO_KEYS=$no_keys timeout 120 "$work/probes/keyboard") > "$log" 2>&1 < /dev/null &
        pid=$!
        for _ in $(seq 600); do
            grep -q '^ready' "$log" && break
            kill -0 "$pid" 2>/dev/null || break
            sleep 0.1
        done
        window=$(xdotool search --name '^keyboard probe' 2>/dev/null | head -n 1)
        titles=
        if [[ -n $window ]]; then
            # a click into the string gadget gives the window the keys
            eval "$(window_shell "$window")"
            xdotool mousemove $((X + 60)) $((Y + 36)) click 1; sleep 0.5
            [[ -z $no_keys ]] && xdotool key --delay 100 a ISO_Level3_Shift+a ISO_Level3_Shift+shift+a
            sleep 0.5
            titles=$(xprop -id "$window" WM_NAME _NET_WM_NAME)
        fi
        touch "$work/keyboard-done"
        wait "$pid"
        rm -f "$work/keyboard-done"
        release_pl_layout
        echo "$titles" >> "$log"
        status=1
        grep -q "^result: PASS" "$log" &&
            [[ $titles == *"WM_NAME(UTF8_STRING) = \"keyboard probe "$'\xef\xbf\xbd'\"* &&
                $titles == *"_NET_WM_NAME(UTF8_STRING) = \"keyboard probe "$'\xef\xbf\xbd'\"* ]] && status=0
        if [[ -z $no_keys ]]; then
            record "probe keyboard: the pl layout of X types aąĄ, the title with a byte outside UTF-8 has U+FFFD" $status
        else
            echo "SKIP probe keyboard, the keys: the X server did not take the pl layout"
            record "probe keyboard: the title with a byte outside UTF-8 has U+FFFD" $status
        fi
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe keyboard"
    fi
    if [[ -x $work/probes/frames ]]; then
        # A window opened active has its frame drawn without a window manager
        # too (AxRT 072): ActivateWindow() only asks the window manager, and
        # the frame waited for a focus that never came. The top rows of the X
        # window right after the open are the same as after
        # RefreshWindowFrame()
        status=1
        if frames_start plain; then
            sleep 1
            read -r _ top <<< "$(grep '^ready' "$logs/probe-frames-plain.log")"
            before=$(frame_sum "$frames_window" "$top")
            frames_step 1
            frames_wait "$logs/probe-frames-plain.log" '^refreshed' && sleep 0.5 &&
                [[ $(frame_sum "$frames_window" "$top") == "$before" ]] && status=0
        fi
        frames_end
        record "probe frames: a window opened active has its frame drawn without a window manager" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe frames, frame of an active window without a window manager"
    fi
    # The mounts as DOpus reads them (Include/dopus/linux_mounts.h: the
    # device list, Disk Info, Format): probes/mounts.c gives type, source and
    # mount point for AxRT names, findmnt the same for their Linux paths
    if [[ -x $work/probes/mounts ]]; then
        (cd "$run" && LD_LIBRARY_PATH=$run/lib MOUNTS_NAMES='ROOT:|RAM:|HOME:|ROOT:proc' \
            timeout 120 "$work/probes/mounts") > "$logs/probe-mounts.log" 2>&1 < /dev/null
        status=0
        grep -q "^result: PASS" "$logs/probe-mounts.log" || status=1
        while IFS='|' read -r name host type src point; do
            [[ -n $host && $host != none ]] || continue
            # Raw columns escape spaces and backslashes. Drop findmnt's
            # subvolume/bind-root suffix, which /proc/self/mounts omits.
            read -r want_type want_src want_point < <(
                findmnt --raw --noheadings --nofsroot -o FSTYPE,SOURCE,TARGET --target "$host" 2>/dev/null | tail -n 1)
            printf -v want '%b|%b|%b' "$want_type" "$want_src" "$want_point"
            if [[ "$type|$src|$point" != "$want" ]]; then
                status=1
                echo "mismatch $name: $type|$src|$point, findmnt $want" >> "$logs/probe-mounts.log"
            fi
        done < <(grep -v '^result:' "$logs/probe-mounts.log" | grep '|')
        record "probe mounts: type, device and mount point as findmnt shows them" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe mounts"
    fi
    # ExNext while the scan deletes, on a file system that counts directory
    # positions as CIFS does (AxRT 096): probes/exnext-delete.c on a ramfs,
    # in a user and mount namespace of its own. Root in it mounts the ramfs;
    # the probe runs as the user again in a nested namespace, since AxRT
    # does not start as root of a namespace
    if [[ -x $work/probes/exnext-delete ]]; then
        ramfs=$TEST_WORK/exnext-ramfs
        mkdir -p "$ramfs"
        as_user=(unshare --user --map-user="$(id -u)" --map-group="$(id -g)")
        if unshare -r -m sh -c 'mount -t ramfs none "$1" && shift && exec "$@" true' sh "$ramfs" "${as_user[@]}" 2> /dev/null; then
            (cd "$run" && LD_LIBRARY_PATH=$run/lib META_DIR=ROOT:${TEST_WORK#/}/meta EXNEXT_DIR=ROOT:${ramfs#/} \
                timeout 120 unshare -r -m sh -c 'mount -t ramfs none "$1" && shift && exec "$@"' sh "$ramfs" \
                "${as_user[@]}" "$work/probes/exnext-delete") > "$logs/probe-exnext-delete-ramfs.log" 2>&1 < /dev/null
            status=0
            grep -q "^result: PASS" "$logs/probe-exnext-delete-ramfs.log" || status=1
            record "probe exnext-delete: a deleting scan empties a directory on a ramfs" $status
            echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe exnext-delete on a ramfs"
        else
            echo "SKIP probe exnext-delete on a ramfs: no mount in a user namespace"
        fi
    fi
    # Dialogs of the Linux desktop for simple requesters (Library/linux_dialog.c,
    # its helper DOpus5/dopus-dialog, AxRT 075 _AXRT_WINDOW): probes/dialogs.c
    # opens dopus5.library with the window frames of the Linux desktop on and
    # asks for requesters; the steps answer them with keys
    dialogs_log=$logs/probe-dialogs.log
    dialogs_mark() { dialogs_seen=$(($(wc -l < "$dialogs_log") + 1)); }
    dialogs_new() { tail -n +"$dialogs_seen" "$dialogs_log"; }
    dialogs_wait() { # dialogs_wait <pattern> [limit s]: a line of the probe after the mark
        local i
        for ((i = 0; i < ${2:-20} * 10; i++)); do
            dialogs_new | grep -q "$1" && return 0
            kill -0 "$dialogs_pid" 2>/dev/null || return 1
            sleep 0.1
        done
        return 1
    }
    # dialogs_ask <step> <name> <key> <result>: the step, its window of that
    # name, the key, and the result the probe prints; sets dialog_window
    dialog_window=
    dialogs_window() { # dialogs_window <class option> <pattern> <name>: first match, 10 s
        local i
        for i in $(seq 100); do
            dialog_window=$(comm -12 <(xdotool search --onlyvisible "$1" "$2" 2>/dev/null | sort) \
                <(xdotool search --onlyvisible --name "^$3\$" 2>/dev/null | sort) | head -n 1)
            [[ -n $dialog_window ]] && return 0
            sleep 0.1
        done
        return 1
    }
    dialogs_key() { xdotool windowfocus "$dialog_window" 2>/dev/null; sleep 0.3; xdotool key "$1"; }
    dialogs_ask() {
        dialogs_mark
        touch "$work/dialogs-step$1"
        dialogs_window "${dialogs_class[@]}" "$2" || return 1
        sleep 0.5
        dialogs_key "$3"
        dialogs_wait "^result $4\$" 10
    }
    if [[ -x $work/probes/dialogs ]]; then
        rm -f "$work"/dialogs-step*
        (cd "$run" && LD_LIBRARY_PATH=$run/lib DIALOGS_STEP=ROOT:${work#/}/dialogs-step \
            DIALOGS_DOPUS=ROOT:${run#/}/DOpus5 timeout 300 "$work/probes/dialogs") > "$dialogs_log" 2>&1 < /dev/null &
        dialogs_pid=$!
        dialogs_seen=1
        probe_window=
        dialogs_wait '^ready' 60 && probe_window=$(xdotool search --name '^dialogs probe$' 2>/dev/null | head -n 1)
        dialogs_class=(--classname '^dopus-dialog$')
        transient= state=
        # a dialog over its parent, with the result of each key
        status=1
        if [[ -n $probe_window ]]; then
            dialogs_mark
            touch "$work/dialogs-step1"
            if dialogs_window "${dialogs_class[@]}" 'dialogs title'; then
                transient=$(xprop -id "$dialog_window" WM_TRANSIENT_FOR 2>/dev/null | sed -n 's/.*# //p')
                state=$(xprop -id "$dialog_window" _NET_WM_STATE 2>/dev/null)
                sleep 0.5
                dialogs_key t
                dialogs_wait '^result 2$' 10 && [[ $((transient)) == $((probe_window)) && $state != *_NET_WM_STATE_MODAL* ]] &&
                    status=0
            fi
        fi
        record "probe dialogs: a requester shows as a dialog of the desktop over its window, its key answers (transient $transient)" $status
        status=1
        dialogs_ask 1 'dialogs title' Escape 0 && dialogs_ask 1 'dialogs title' y 1 && status=0
        record "probe dialogs: Escape answers 0, y answers 1" $status
        # the caller blocked the window (as SetWindowBusy() does): the window
        # manager hears that the dialog is modal
        status=1
        dialogs_mark
        touch "$work/dialogs-step2"
        if dialogs_window "${dialogs_class[@]}" 'dialogs title'; then
            state=$(xprop -id "$dialog_window" _NET_WM_STATE 2>/dev/null)
            sleep 0.5
            dialogs_key h
            dialogs_wait '^result 0$' 10 && [[ $state == *_NET_WM_STATE_MODAL* ]] && status=0
        fi
        record "probe dialogs: over a blocked window the dialog is modal, the last button answers 0" $status
        # DOpus ends the dialog (the signal of SRF_SIGNAL): the dialog goes
        status=1
        dialogs_mark
        touch "$work/dialogs-step5"
        if dialogs_window "${dialogs_class[@]}" 'dialogs signal'; then
            gone=$dialog_window
            touch "$work/dialogs-step6"
            if dialogs_wait '^result -5$' 10; then
                for _ in $(seq 50); do
                    xdotool search --onlyvisible "${dialogs_class[@]}" 2>/dev/null | grep -qx "$gone" || { status=0; break; }
                    sleep 0.1
                done
            fi
        fi
        record "probe dialogs: a requester DOpus ends closes its dialog" $status
        # the empty requester of SetWindowBusy() keeps clicks from the gadgets
        # of its window
        status=1
        if [[ -n $probe_window ]]; then
            read -r px py < <(xwininfo -id "$probe_window" 2>/dev/null |
                awk '/Absolute upper-left X:/ { x = $4 } /Absolute upper-left Y:/ { y = $4 } END { print x, y }')
            dialogs_mark
            touch "$work/dialogs-step3"
            if dialogs_wait '^blocked 1$' 10; then
                xdotool mousemove $((px + 70)) $((py + 50)) click 1
                sleep 2
                if ! dialogs_new | grep -q '^event gadgetup'; then
                    dialogs_mark
                    touch "$work/dialogs-step4"
                    dialogs_wait '^unblocked' 10 && xdotool mousemove $((px + 70)) $((py + 50)) click 1 &&
                        dialogs_wait '^event gadgetup' 5 && status=0
                fi
            fi
        fi
        record "probe dialogs: a window with the empty requester of SetWindowBusy() takes no clicks on its gadgets" $status
        # numbers of SimpleRequestTags() are IPTRs: the text has 7, not the
        # upper half of 3, and then the string (the helper gets its request
        # through tee)
        status=1
        helper=$run/DOpus5/dopus-dialog format_request=$logs/probe-dialogs-format.txt
        if mv "$helper" "$helper.real" 2>/dev/null; then
            printf '#!/bin/bash\nexec "%s.real" "$@" < <(exec tee "%s")\n' "$helper" "$format_request" > "$helper"
            chmod +x "$helper"
            dialogs_ask 7 'dialogs format' Escape 0 && grep -qx 'text dialogs 3 of 7: end' "$format_request" && status=0
            mv "$helper.real" "$helper"
        fi
        record "probe dialogs: SimpleRequestTags() formats its numbers and string ($(grep '^text ' "$format_request" 2>/dev/null))" $status
        # without the helper: the requester of Intuition
        status=1
        if mv "$run/DOpus5/dopus-dialog" "$run/DOpus5/dopus-dialog.off" 2>/dev/null; then
            dialogs_class=(--class '^AxRT_Window$')
            dialogs_ask 1 'dialogs title' Escape 0 && status=0
            dialogs_class=(--classname '^dopus-dialog$')
            mv "$run/DOpus5/dopus-dialog.off" "$run/DOpus5/dopus-dialog"
        fi
        record "probe dialogs: without the helper the requester of Intuition shows" $status
        touch "$work/dialogs-step9"
        wait "$dialogs_pid"
        grep -q "^result: PASS" "$dialogs_log"
        record "probe dialogs: ends" $?
        rm -f "$work"/dialogs-step*
    fi
    # RAM: across programs (roles of probes/ramdisk.c, separate processes):
    # a file of one AxRT program reaches a later one and Linux; two programs
    # take turns on the clipboard, and write and read it at the same time;
    # the runtime makes a missing directory with mode 0700 and refuses
    # another user's directory, other permissions, a link, a path with ~ and
    # a directory in one that others may change
    ram_probe() { # ram_probe <log name> <variable=value...>
        local name=$1
        shift
        (cd "$run" && env LD_LIBRARY_PATH="$run/lib" "$@" timeout 300 "$work/probes/ramdisk") \
            > "$logs/probe-ramdisk-$name.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-ramdisk-$name.log"
    }
    if [[ -x $work/probes/ramdisk ]]; then
        token=ram-$$-$RANDOM
        status=1
        ram_probe write RAM_ROLE=write RAM_TOKEN=$token && ram_probe read RAM_ROLE=read RAM_TOKEN=$token &&
            [[ $(ls "$AXRT_RAM_DIR") == *shared.txt* && $(cat "$AXRT_RAM_DIR/shared.txt") == "$token" ]] &&
            grep -q "^<<INFO>>: RAM DISK    : $AXRT_RAM_DIR\$" "$logs/probe-ramdisk-read.log" && status=0
        record "probe ramdisk: a file of one program reaches the next one and Linux" $status
        ram_probe clip-a RAM_ROLE=clip-a &
        pid=$!
        ram_probe clip-b RAM_ROLE=clip-b
        status=$?
        wait "$pid" || status=1
        record "probe ramdisk: two programs take turns on the clipboard" $status
        ram_probe stress-1 RAM_ROLE=clip-stress RAM_ROUNDS=300 &
        pid=$!
        ram_probe stress-2 RAM_ROLE=clip-stress RAM_ROUNDS=300
        status=$?
        wait "$pid" || status=1
        rm -f "$AXRT_RAM_DIR"/stress-*
        # write directories of unit 1 left in CLIPS: (RAM:Clipboards)
        left=$(find "$AXRT_RAM_DIR" -mindepth 1 -maxdepth 1 -iname clipboards -exec find {} -mindepth 1 -maxdepth 1 -name '.1-*' \; | wc -l)
        [[ $left == 0 ]] || status=1
        record "probe ramdisk: two programs write the clipboard at once, whole clips ($left files of writes left)" $status
        status=1
        # a umask that takes the owner's write bit (mkdir alone gives 0500)
        (umask 0277 && ram_probe new RAM_ROLE=write RAM_TOKEN=new AXRT_RAM_DIR="$work/ram-new") &&
            [[ $(stat -c '%a %u' "$work/ram-new") == "700 $(id -u)" && $(cat "$work/ram-new/shared.txt") == new ]] &&
            status=0
        record "probe ramdisk: a missing directory is made with mode 0700" $status
        # a directory of another user: /tmp, or one given to nobody when the
        # tests run as root (the container)
        other=/tmp
        if [[ $(id -u) == 0 ]]; then
            other=$work/ram-other
            mkdir -m 700 "$other"
            chown 65534 "$other"
        elif [[ -O $other ]]; then
            # A private /tmp in a mount namespace belongs to the test user.
            other=/var/tmp
        fi
        mkdir -m 755 "$work/ram-755"
        ln -s "$AXRT_RAM_DIR" "$work/ram-link"
        mkdir -m 700 "$work/ram~home"
        mkdir -m 777 "$work/open"
        mkdir -m 700 "$work/open/ram"
        for refused in "$other|owned by another user" "$work/ram-755|permissions other than 0700" \
            "$work/ram-link|not a directory" "$work/ram~home|a path with ~" \
            "$work/open/ram|in a directory others may change"; do
            dir=${refused%%|*}
            status=1
            name=refused-${dir#"$work"/}
            name=${name//\//-}
            ram_probe "$name" RAM_ROLE=private AXRT_RAM_DIR="$dir" &&
                grep -qF "<<WARNING>>: RAM: not on $dir (${refused#*|})" "$logs/probe-ramdisk-$name.log" &&
                status=0
            record "probe ramdisk: $dir refused (${refused#*|}), RAM: private" $status
        done
    fi
    left=$(comm -13 <(echo "$scripts_before") <(tmp_scripts) | grep -c .)
    record "probes leave no temporary script of Execute in T: (/tmp) ($left left)" "$([[ $left == 0 ]] && echo 0 || echo 1)"
    # starting Linux programs: a host program on the host part of DOpus
    if gcc -O2 -g -Wall -I"$repo/source/Program" -I"$repo/source/Library" -idirafter "$sdk/include" "$tests/launch-host.c" \
        "$repo/source/Program/linux_launch_host.c" "$repo/source/Library/linux_host_env.c" -lpthread \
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

    # sounds through the Linux audio server: the arguments of the players,
    # with the volume of the sound, host code
    if gcc -O2 -g -Wall -I"$repo/source/Modules/play" "$tests/play-host.c" "$repo/source/Modules/play/play_host.c" \
        "$repo/source/Library/linux_host_env.c" -o "$work/probes/play-host" > "$logs/probe-play-host-build.log" 2>&1; then
        "$work/probes/play-host" "$work" > "$logs/probe-play-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-play-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-play-host.log"
    else
        status=1
    fi
    record "probe play-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe play-host"

    # colours of files by path (Set Colour): the table and its file in the
    # profile, host code
    if gcc -O2 -g -Wall -I"$repo/source/Program" "$tests/file-colours-host.c" \
        "$repo/source/Program/linux_file_colours_host.c" -o "$work/probes/file-colours-host" \
        > "$logs/probe-file-colours-host-build.log" 2>&1; then
        "$work/probes/file-colours-host" "$work" > "$logs/probe-file-colours-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-file-colours-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-file-colours-host.log"
    else
        status=1
    fi
    record "probe file-colours-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe file-colours-host"

    # paths of listers in the notation of Linux (the path field), host code
    if gcc -O2 -g -Wall -I"$repo/source/Program" -idirafter "$sdk/include" "$tests/path-text-host.c" \
        "$repo/source/Program/linux_path_text_host.c" -o "$work/probes/path-text-host" \
        > "$logs/probe-path-text-host-build.log" 2>&1; then
        "$work/probes/path-text-host" > "$logs/probe-path-text-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-path-text-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-path-text-host.log"
    else
        status=1
    fi
    record "probe path-text-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe path-text-host"

    # host_probe <name> <sources and options>: builds tests/<name>.c, a host
    # program, with them and records its "result: PASS"
    host_probe() {
        local name=$1
        shift
        if gcc -O2 -g -Wall -I"$repo/source/Program" -I"$repo/source/Library" "$tests/$name.c" "$@" \
            -o "$work/probes/$name" > "$logs/probe-$name-build.log" 2>&1; then
            "${respect_modes[@]}" "$work/probes/$name" > "$logs/probe-$name.log" 2>&1 < /dev/null
            grep -q "^result: PASS" "$logs/probe-$name.log"
            status=$?
            grep '^FAIL' "$logs/probe-$name.log"
        else
            status=1
        fi
        record "probe $name" $status
        echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe $name"
    }

    # dates in listers: Yesterday, Today and Tomorrow by the local calendar
    host_probe date-host "$repo/source/Program/linux_date_host.c" "$repo/source/Library/linux_host_env.c" -lpthread

    # the order of names in listers: the collation of the session's locale
    host_probe collate-host "$repo/source/Program/linux_collate_host.c" "$repo/source/Library/linux_host_env.c" -lpthread

    # Select by size and kind of file, the kind by the MIME database
    host_probe select-host "$repo/source/Program/linux_select_host.c" "$repo/source/Program/linux_mime_host.c" \
        "$repo/source/Program/linux_icon_temp.c" "$repo/source/Library/linux_host_env.c" -lpthread

    # the places of the desktop: GTK bookmarks, GVfs locations, Recent
    host_probe places-desktop-host "$repo/source/Program/linux_places_desktop_host.c"

    # the places DOpus does not look at by itself: on network shares and
    # automount points, by the mount table
    host_probe places-host

    # the text of SimpleRequest(): a buffer that holds what the format and its
    # arguments give
    host_probe simplerequest-host

    # the Trash of the desktop and the free share it keeps
    host_probe trash-host "$repo/source/Program/linux_trash_host.c" -lpthread

    # the icons of network shares on the desktop: a thread copies their
    # Disk.info into the cache, so no task of DOpus waits for a share
    host_probe share-host "$repo/source/Program/linux_share_host.c" "$repo/source/Program/linux_icon_temp.c" -lpthread

    # folders and commands from other programs (dopus-dialog --send) and
    # Linux Opus as the program for folders
    host_probe remote-host "$repo/source/Library/linux_remote_host.c" "$repo/source/Library/linux_autostart_host.c"

    # the sums of the Checksums window (dopus-dialog --checksum)
    # shellcheck disable=SC2046 # the flags of pkg-config are separate words
    host_probe checksum-host "$repo/source/Library/linux_checksum_host.c" $(pkg-config --cflags --libs glib-2.0)

    # the speed and the time left in the progress window of Copy, and the
    # size Copy counts before it starts
    # shellcheck disable=SC2046 # the flags of pkg-config are separate words
    host_probe progress-host "$repo/source/Library/linux_dialog_rate.c" "$repo/source/Program/linux_size_host.c" \
        $(pkg-config --cflags --libs glib-2.0)

    # the heights of rows in a lister of GTK widgets
    # shellcheck disable=SC2046 # the flags of pkg-config are separate words
    host_probe namecell-host "$repo/source/Library/linux_dialog_namecell.c" $(pkg-config --cflags --libs gtk+-3.0)

    # the names that DOpus hands to the GTK helper and takes back: a ':' of
    # a Linux name (U+F03A in AmigaDOS) in titles, text fields, the progress
    # window and the answers of forms
    host_probe dialog-host "$repo/source/Library/linux_dialog_host.c" "$repo/source/Library/linux_host_env.c" \
        -idirafter "$sdk/include" -lpthread

    # what Copy finds at a name on the host (the case of a name counts, a
    # link is itself) and the soft links it copies as links
    host_probe copy-host "$repo/source/Program/linux_copy_host.c"

    # the Linux permissions of the Access column and of the Protect windows:
    # letters, the keys of the editor, the form, the set-ID and sticky bits
    host_probe mode-host "$repo/source/Program/linux_mode_host.c"

    # the check for a new version without the network, host code
    if gcc -O2 -g -Wall -Wextra -I"$repo/source/Library" "$tests/update-host.c" \
        "$repo/source/Library/linux_update_host.c" -o "$work/probes/update-host" \
        > "$logs/probe-update-host-build.log" 2>&1; then
        "$work/probes/update-host" > "$logs/probe-update-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-update-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-update-host.log"
    else
        status=1
    fi
    record "probe update-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe update-host"

    # applications for Open With and the XDG desktop directory, host code
    if gcc -O2 -g -Wall -I"$repo/source/Program" -I"$repo/source/Library" -idirafter "$sdk/include" "$tests/apps-host.c" "$repo/source/Program/linux_apps_host.c" \
        "$repo/source/Program/linux_mime_host.c" "$repo/source/Program/linux_icon_temp.c" "$repo/source/Program/linux_launch_host.c" "$repo/source/Library/linux_host_env.c" \
        "$repo/source/Program/linux_places_host.c" -lpthread -o "$work/probes/apps-host" \
        > "$logs/probe-apps-host-build.log" 2>&1; then
        "$work/probes/apps-host" "$TEST_WORK" > "$logs/probe-apps-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-apps-host.log"
        status=$?
    else
        status=1
    fi
    record "probe apps-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe apps-host"

    if gcc -O2 -Wall -I"$repo/source/Program" "$tests/icon-settings.c" "$repo/source/Program/linux_mime_host.c" \
        "$repo/source/Program/linux_icon_temp.c" "$repo/source/Library/linux_host_env.c" -pthread \
        -o "$work/probes/icon-settings" > "$logs/probe-icon-settings-build.log" 2>&1 &&
        mkdir "$work/probes/icon-settings-profile" &&
        timeout 15 "$work/probes/icon-settings" "$work/probes/icon-settings-profile" > "$logs/probe-icon-settings.log" 2>&1; then
        status=0
    else
        status=1
    fi
    record "probe icon settings" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe icon settings"

    # One stuck thumbnailer times out and releases the next desktop preview.
    if gcc -O2 -Wall -I"$repo/source/Program" "$tests/thumbnail-queue.c" \
        "$repo/source/Program/linux_thumbnail_host.c" "$repo/source/Program/linux_icon_temp.c" "$repo/source/Library/linux_host_env.c" \
        -pthread -Wl,--wrap=clock_gettime -o "$work/probes/thumbnail-queue" > "$logs/probe-thumbnail-queue-build.log" 2>&1 &&
        timeout 10 "$work/probes/thumbnail-queue" "$work" > "$logs/probe-thumbnail-queue.log" 2>&1; then
        status=0
    else
        status=1
    fi
    record "probe thumbnail-queue" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe thumbnail-queue"

    # Preview the same files through the native host and the packaged decoder.
    read -r -a preview_flags <<< "$(pkg-config --cflags --libs gio-2.0)"
    if gcc -O2 -Wall -I"$repo/source/Program" "$tests/preview-host.c" \
        "$repo/source/Program/linux_preview_host.c" "$repo/source/Library/linux_host_env.c" \
        -pthread -o "$work/probes/preview-host" > "$logs/probe-preview-host-build.log" 2>&1 &&
        gcc -O2 -Wall -shared -fPIC "$tests/preview-remote.c" "${preview_flags[@]}" \
            -o "$work/probes/preview-remote.so" >> "$logs/probe-preview-host-build.log" 2>&1 &&
        timeout 30 "$work/probes/preview-host" "$run/DOpus5/dopus-preview" "$work/probes/preview-files" \
            > "$logs/probe-preview-host.log" 2>&1 &&
        timeout 30 "$work/probes/preview-host" "$run/DOpus5/dopus-preview" "$work/probes/preview-share" \
            "$work/probes/preview-remote.so" >> "$logs/probe-preview-host.log" 2>&1; then
        status=0
    else
        status=1
    fi
    record "probe preview-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe preview-host"

    if gcc -O2 -Wall "$tests/thumbnail-content.c" $(pkg-config --cflags --libs gdk-pixbuf-2.0) \
        -o "$work/probes/thumbnail-content" > "$logs/probe-thumbnail-content-build.log" 2>&1 &&
        mkdir "$work/probes/thumbnail-files" &&
        timeout 30 "$work/probes/thumbnail-content" "$run/DOpus5/dopus-thumbnail" "$work/probes/thumbnail-files" \
            > "$logs/probe-thumbnail-content.log" 2>&1; then
        status=0
    else
        status=1
    fi
    record "probe thumbnail-content" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe thumbnail-content"

    # the scroll bars of a GTK theme in a skin of the windows (run-dopus)
    if gcc -O2 -Wall "$tests/scrollbar-theme.c" $(pkg-config --cflags --libs gdk-pixbuf-2.0) \
        -o "$work/probes/scrollbar-theme" > "$logs/probe-scrollbar-theme-build.log" 2>&1 &&
        mkdir "$work/probes/scrollbar-theme-files" &&
        timeout 60 "$work/probes/scrollbar-theme" "$run/DOpus5/dopus-dialog" "$work/probes/scrollbar-theme-files" \
            > "$logs/probe-scrollbar-theme.log" 2>&1 &&
        grep -q "^result: PASS" "$logs/probe-scrollbar-theme.log"; then
        status=0
    else
        status=1
    fi
    record "probe scrollbar-theme" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe scrollbar-theme"

    # start at login (XDG autostart), host code
    if gcc -O2 -g -Wall -I"$repo/source/Library" "$tests/autostart-host.c" "$repo/source/Library/linux_autostart_host.c" \
        -o "$work/probes/autostart-host" > "$logs/probe-autostart-host-build.log" 2>&1; then
        "$work/probes/autostart-host" "$work" > "$logs/probe-autostart-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-autostart-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-autostart-host.log"
    else
        status=1
    fi
    record "probe autostart-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe autostart-host"

    # what the Information window shows of a Linux object, host code
    if gcc -O2 -g -Wall -I"$repo/source/Modules/icon" -I"$repo/source/Program" -I"$repo/source/Library" \
        "$tests/icon-info-host.c" "$repo/source/Modules/icon/icon_info_host.c" "$repo/source/Modules/icon/icon_metadata_host.c" \
        "$repo/source/Program/linux_mime_host.c" "$repo/source/Program/linux_icon_temp.c" \
        "$repo/source/Program/linux_date_host.c" "$repo/source/Library/linux_host_env.c" -lpthread \
        -o "$work/probes/icon-info-host" > "$logs/probe-icon-info-host-build.log" 2>&1; then
        "$work/probes/icon-info-host" "$work" > "$logs/probe-icon-info-host.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-icon-info-host.log"
        status=$?
        grep '^FAIL' "$logs/probe-icon-info-host.log"
    else
        status=1
    fi
    record "probe icon-info-host" $status
    echo "$([[ $status == 0 ]] && echo PASS || echo FAIL) probe icon-info-host"
fi

# Both runs use the clipboard and drop peers in gui-drag.sh and count
# pixels with xwdlines in gui-images.sh, including --only memcheck.
if want gui || want memcheck; then
    export XDND_PEER=$work/xdnd-peer
    gcc -O2 -Wall -o "$XDND_PEER" "$tests/xdnd-peer.c" -lX11 > "$logs/xdnd-peer-build.log" 2>&1 ||
        record "xdnd-peer build" 1
    build_xwdlines || record "gui: xwdlines build" 1
    export CLIPBOARD_PEER=$work/clipboard-peer
    gcc -O2 -Wall -o "$CLIPBOARD_PEER" "$tests/clipboard-peer.c" -lX11 > "$logs/clipboard-peer-build.log" 2>&1 ||
        record "gui: clipboard peer build" 1
fi

if want gui; then
    echo "== GUI tests${sanitize:+ ($sanitize sanitizer)}"
    log=$logs/dopus-gui.log
    # the tray of a desktop (gui-tray.sh)
    export TRAY_WATCHER=$work/tray-watcher
    read -r -a gio_flags <<< "$(pkg-config --cflags --libs gio-2.0 gio-unix-2.0)"
    gcc -O2 -Wall -o "$TRAY_WATCHER" "$tests/tray-watcher.c" "${gio_flags[@]}" \
        > "$logs/tray-watcher-build.log" 2>&1 || record "gui: tray-watcher build" 1
    # UDisks2 on the system bus of the run (gui-label.sh, gui-dialog-input.sh)
    export UDISKS_FAKE=$work/udisks-fake
    gcc -O2 -Wall -o "$UDISKS_FAKE" "$tests/udisks-fake.c" "${gio_flags[@]}" \
        > "$logs/udisks-fake-build.log" 2>&1 || record "gui: udisks-fake build" 1
    # GitHub's list of releases and the bubbles of the desktop (gui-update.sh)
    export UPDATE_FAKE=$work/update-fake
    gcc -O2 -Wall -o "$UPDATE_FAKE" "$tests/update-fake.c" "${gio_flags[@]}" \
        > "$logs/update-fake-build.log" 2>&1 || record "gui: update-fake build" 1
    # the FTP server of gui-ftp-transfer.sh
    export FTP_SERVER=$work/ftp-server
    gcc -O2 -Wall -o "$FTP_SERVER" "$tests/ftp-server.c" \
        > "$logs/ftp-server-build.log" 2>&1 || record "gui: ftp-server build" 1
    # drawing into a part of a window, also with the same pixels (gui-gone.sh)
    export DAMAGE_WATCH=$work/damage-watch
    gcc -O2 -Wall -o "$DAMAGE_WATCH" "$tests/damage-watch.c" -lXdamage -lX11 > "$logs/damage-watch-build.log" 2>&1 ||
        record "gui: damage-watch build" 1
    # the time from a click to its answer on the screen (gui-gtk.sh)
    export CLICK_LATENCY=$work/click-latency
    gcc -O2 -Wall -Wextra -o "$CLICK_LATENCY" "$tests/click-latency.c" -lXtst -lXdamage -lX11 \
        > "$logs/click-latency-build.log" 2>&1 || record "gui: click-latency build" 1
    if [[ $sanitize == thread ]]; then
        # Keep libtsan first in the test launcher's preload list.
        read -r -a glib_flags <<< "$(pkg-config --cflags --libs glib-2.0)"
        if ! gcc -O2 -Wall -Wextra -shared -fPIC "$tests/tsan-pango.c" -o "$run/lib/tsan-pango.so" \
            -Wl,--no-as-needed "${glib_flags[@]}" -ldl -pthread > "$logs/tsan-pango-build.log" 2>&1 ||
            ! sed -i '2s/$/:tsan-pango.so/' "$run/sanitizer"; then
            record "gui: Pango lock annotations" 1
        fi
    fi
    if [[ -n $sanitize ]]; then
        # the sanitizers make DOpus several times slower; run-dopus preloads
        # the runtime, one report file per process; tsan.supp: the font
        # thread of Pango, whose glib locks ThreadSanitizer does not see
        mkdir -p "$logs/sanitizer"
        export TSAN_OPTIONS="log_path=$logs/sanitizer/r halt_on_error=0 suppressions=$tests/tsan.supp ${TSAN_OPTIONS:-}"
        export ASAN_OPTIONS="log_path=$logs/sanitizer/r halt_on_error=0 ${ASAN_OPTIONS:-}"
        export GUI_WAIT=3 START_LIMIT=600 START_SETTLE=30
        start_cmd=(./run-dopus)
    else
        start_cmd=(./DOpus5/DirectoryOpus)
    fi
    if [[ -z $gui_tests || ,$gui_tests, == *,startup,* ]]; then
        bash "$tests/gui-startup.sh" "$run" > "$logs/startup.log" 2>&1
        status=$?
        cat "$logs/startup.log"
        record "gui: first desktop paint" "$status"
    fi
    # This case copies the factory Environment before the editor tests save it.
    if [[ -z $gui_tests || ,$gui_tests, == *,lister-session,* ]]; then
        bash "$tests/gui-lister-session.sh" "$run" > "$logs/lister-session.log" 2>&1
        record "gui: listers restored across restarts" $?
    fi
    # run-dopus and the scroll bars of a GTK theme; starts DOpus itself
    if [[ -z $gui_tests || ,$gui_tests, == *,scrollbars,* ]]; then
        bash "$tests/gui-scrollbars.sh" "$run" > "$logs/scrollbars.log" 2>&1
        status=$?
        grep '^FAIL' "$logs/scrollbars.log"
        record "gui: the scroll bars of a GTK theme fill the lister borders (run-dopus)" $status
    fi
    # the look GTK drawn by DOpus; starts DOpus itself
    if [[ -z $gui_tests || ,$gui_tests, == *,lister-look,* ]]; then
        bash "$tests/gui-lister-look.sh" "$run" > "$logs/lister-look.log" 2>&1
        status=$?
        grep '^FAIL' "$logs/lister-look.log"
        record "gui: the look GTK drawn by DOpus: spaces, colours and changes of the theme (run-dopus)" $status
    fi
    # the check for a new version against update-fake; starts DOpus itself
    if [[ -z $gui_tests || ,$gui_tests, == *,update,* ]]; then
        # The dual lister saved by gui-scrollbars covers the desktop menu click.
        rm -f -- "$run/DOpus5/Environment/.sessions/default"
        bash "$tests/gui-update.sh" "$run" > "$logs/update.log" 2>&1
        status=$?
        grep '^FAIL' "$logs/update.log"
        record "gui: the check for a new version: its bubble, the ETag and the option of Environment" $status
    fi
    # the scope and CPU weight of DOpus as run-dopus starts it; starts DOpus itself
    if [[ -z $gui_tests || ,$gui_tests, == *,priority,* ]]; then
        bash "$tests/gui-priority.sh" "$run" > "$logs/priority.log" 2>&1
        status=$?
        grep '^FAIL\|^SKIP' "$logs/priority.log"
        record "gui: DOpus and its helpers in a scope with the highest CPU weight, programs of the user in their own (run-dopus)" $status
    fi
    # the frame of the window manager: needs the window manager
    [[ -n $wm ]] && frames_host
    # colours of files from before the start (Set Colour), which
    # gui-colours.sh and gui-gtk.sh find in the list; the files are there, as
    # a lister that reads a directory above them (gui-themeicons.sh) forgets
    # the colours of what is missing
    mkdir -p "$TEST_WORK/colours/drawer" "$TEST_WORK/gtk-colours"
    for f in "$TEST_WORK/colours/drawer/zfile" "$TEST_WORK/gtk-colours/zfile"; do
        echo x > "$f"
        printf '0000AA %s\n' "$f"
    done > "$run/DOpus5/System/file-colours"
    # The Trash icon of the desktop has a snapshot in the top right corner
    # (a DPOS chunk of the position list, Program/position.c: x 1200, y 7,
    # label and name "Trash"). The tests find the disks in a strip of two
    # icons at the left, with the next medium third and clear of the left
    # lister; without a snapshot the Trash would take that place
    { printf 'FORM\0\0\0\x3cOPUSDPOS\0\0\0\x2f\x04\xb0\0\x07\0\0\0\0Trash'
        head -c 27 /dev/zero; printf 'Trash'; head -c 3 /dev/zero
    } > "$run/DOpus5/System/position-info"
    if start_dopus "$log" "${mount_ns[@]}" "${respect_modes[@]}" "${start_cmd[@]}"; then
        # A fresh Xvfb has no window manager to create the property atoms.
        # XChangeProperty with None logs BadAtom and leaves the window bare.
        read -r first_lister _ <<< "$(lister_window left)"
        props=
        [[ -n $first_lister ]] && props=$(xprop -id "$first_lister" _NET_WM_WINDOW_TYPE _MOTIF_WM_HINTS 2>/dev/null)
        [[ $props == *"_NET_WM_WINDOW_TYPE_NORMAL"* && $props == *"_MOTIF_WM_HINTS("* ]] &&
            ! grep -q 'BadAtom' "$log"
        record "gui: X11 lister type and Motif hints" $?
        gui_test "$log" gui-scenario.sh
        gui_test "$log" gui-replace.sh
        gui_test "$log" gui-dialog.sh
        gui_test "$log" gui-rename.sh
        gui_test "$log" gui-stress.sh
        gui_test "$log" gui-mimeicons.sh
        gui_test "$log" gui-iconkeys.sh
        gui_test "$log" gui-autosnapshot.sh
        gui_test "$log" gui-copy-stress.sh "$copy_rounds"
        gui_test "$log" gui-devlist.sh
        gui_test "$log" gui-open.sh
        gui_test "$log" gui-ramdisk.sh
        gui_test "$log" gui-desktop.sh
        gui_test "$log" gui-themeicons.sh
        [[ ${#mount_ns[@]} -gt 0 ]] && gui_test "$log" gui-media.sh
        [[ ${#mount_ns[@]} -gt 0 ]] && gui_test "$log" gui-label.sh
        gui_test "$log" gui-images.sh
        gui_test "$log" gui-preview.sh
        gui_test "$log" gui-gone.sh
        gui_test "$log" gui-execute.sh
        gui_test "$log" gui-eliza.sh
        gui_test "$log" gui-menus.sh
        gui_test "$log" gui-resize.sh
        gui_test "$log" gui-wrap.sh
        gui_test "$log" gui-hidden.sh
        gui_test "$log" gui-select.sh
        gui_test "$log" gui-checksum.sh
        gui_test "$log" gui-trash.sh
        gui_test "$log" gui-remote.sh
        gui_test "$log" gui-sort.sh
        gui_test "$log" gui-colours.sh
        gui_test "$log" gui-info.sh
        gui_test "$log" gui-access.sh
        gui_test "$log" gui-longnames.sh
        gui_test "$log" gui-copy-tree.sh
        gui_test "$log" gui-copy-safe.sh
        gui_test "$log" gui-shell.sh
        gui_test "$log" gui-shell-batches.sh
        gui_test "$log" gui-filereq.sh
        gui_test "$log" gui-drag.sh
        gui_test "$log" gui-hotkey.sh
        gui_test "$log" gui-focus.sh
        gui_test "$log" gui-dialog-input.sh "$run/DOpus5/dopus-dialog"
        # windows next to a Linux program: needs the window manager
        [[ -n $wm ]] && gui_test "$log" gui-windows.sh
        # the window frames of the Linux desktop: needs the window manager
        [[ -n $wm ]] && gui_test "$log" gui-frames.sh
        # the look GTK of the listers, then Mixed and Amiga again
        gui_test "$log" gui-gtk.sh
        # the places of the device list: back on the system afterwards
        gui_test "$log" gui-places.sh
        # saves the environment
        gui_test "$log" gui-environment.sh
        gui_test "$log" gui-banks.sh
        gui_test "$log" gui-ftp.sh
        gui_test "$log" gui-ftp-transfer.sh
        gui_test "$log" gui-scripts.sh
        # closes the listers of the other tests: last
        gui_test "$log" gui-clipboard.sh
        gui_test "$log" gui-dual.sh
        # the icon in the tray; closes all listers too
        gui_test "$log" gui-tray.sh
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

# SIGTERM with file choosers open (gui-quit.sh), then at a random moment of
# the start, as at a logout right after the login: DOpus must quit every time
# (a process in an ASL requester did not read its quit message; a lister used
# to drop a message that came after its quit, and a function then waited for
# the answer forever; the ARexx process waited for the answer to a command
# without a RexxMast to take it)
if want quit; then
    echo "== quit with requesters open"
    build_xwdlines || record "quit: xwdlines build" 1
    log=$logs/dopus-quit-requesters.log
    if start_dopus "$log" "${mount_ns[@]}" ./DOpus5/DirectoryOpus; then
        gui_test "$log" gui-quit.sh
        stop_dopus "quit with requesters open" 30
        for _ in $(seq 20); do pgrep -f "$run/DOpus5/dopus-dialog" > /dev/null || break; sleep 0.5; done
        ! pgrep -f "$run/DOpus5/dopus-dialog" > /dev/null
        record "quit with requesters open: no chooser helper left" $?
    else
        record "quit with requesters open: DOpus start" 1
        kill -KILL "$dopus_pid" 2>/dev/null
    fi
    # the same with a dialog of the desktop open (Library/linux_dialog.c):
    # the helper goes with DOpus
    if [[ -z $gui_tests || ,$gui_tests, == *,quit-dialog,* ]]; then
        log=$logs/dopus-quit-dialog.log
        if start_dopus "$log" "${mount_ns[@]}" ./DOpus5/DirectoryOpus; then
            gui_test "$log" gui-quit-dialog.sh
            stop_dopus "quit with a dialog open" 30
            for _ in $(seq 20); do pgrep -f "$run/DOpus5/dopus-dialog" > /dev/null || break; sleep 0.5; done
            ! pgrep -f "$run/DOpus5/dopus-dialog" > /dev/null
            record "quit with a dialog open: no dialog helper left" $?
        else
            record "quit with a dialog open: DOpus start" 1
            kill -KILL "$dopus_pid" 2>/dev/null
        fi
    fi
    echo "== quit during the start"
    quit_starts=${QUIT_STARTS:-50}
    hung=0
    for ((n = 1; n <= quit_starts; n++)); do
        (cd "$run" && LD_LIBRARY_PATH=$run/lib exec ./DOpus5/DirectoryOpus) > "$logs/dopus-quit.log" 2>&1 < /dev/null &
        dopus_pid=$!
        sleep "$(awk -v r="$RANDOM" 'BEGIN { printf "%.2f", 2.5 * r / 32767 }')"
        kill -TERM "$dopus_pid" 2>/dev/null
        for ((i = 0; i < 120; i++)); do
            running "$dopus_pid" || break
            sleep 0.5
        done
        if running "$dopus_pid"; then
            hung=$((hung + 1))
            cp "$logs/dopus-quit.log" "$logs/dopus-quit-hung-$n.log"
            bash "$tests/hang-dump.sh" "$dopus_pid" "$logs/dopus-quit-hung-$n-hang.txt"
            kill -KILL "$dopus_pid" 2>/dev/null
        fi
        wait "$dopus_pid" 2>/dev/null
    done
    record "quit: DOpus quits on SIGTERM at any moment of its start ($quit_starts starts, $hung still running after 60 s)" "$hung"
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
        # Show closes its own screen: the pointer the screen had must outlive it
        GUI_WAIT=6 GUI_PREFIX="memcheck: " gui_test "$log" gui-images.sh
        # Restore in a bank editor after an environment load: no freed bank read
        GUI_WAIT=6 GUI_PREFIX="memcheck: " gui_test "$log" gui-banks.sh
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

# The fonts of the Linux desktop (linuxfonts.py, which run-dopus runs before
# the runtime): its checks, then DOpus started through run-dopus with
# gsettings, fc-match and xrdb answering Open Sans 10 (from the runtime's
# AXRTSYS:Fonts, it has the Polish letters) and Bitstream Vera Sans Mono 10
# (USERSYS:Fonts) at 96 DPI, so the fonts of the host do not matter, and
# the fonts probe on what a program of the runtime gets; then the same with
# dopus/LinuxFonts 0, which brings back the fonts of AxRT. Last, as it
# changes the font preferences of the run directory.
if want fonts; then
    echo "== fonts of the Linux desktop"
    python3 -B "$tests/linuxfonts-test.py" "$run" > "$logs/linuxfonts-test.log" 2>&1
    status=$?
    grep '^FAIL' "$logs/linuxfonts-test.log"
    record "fonts: checks of linuxfonts.py" $status
    tt=$run/USERSYS/Fonts/TrueType
    # The fonts of AxRT the dialog helper writes (Library/linux_font_writer.c)
    rm -rf "$work/font-writer"
    if mkdir -p "$work/font-writer/out" &&
        gcc -O2 -Wall -I"$repo/source/Library" "$tests/font-writer.c" "$repo/source/Library/linux_font_writer.c" -lm \
            -o "$work/font-writer/font-writer" > "$logs/font-writer-build.log" 2>&1 &&
        "$work/font-writer/font-writer" "$tt/VeraSans.ttf" "$tt/VeraMono.ttf" "$work/font-writer/out" \
            > "$logs/font-writer.log" 2>&1; then
        status=0
    else
        status=1
    fi
    grep '^FAIL' "$logs/font-writer.log" 2>/dev/null
    record "fonts: checks of the font writer" $status
    stubs=$work/font-stubs
    mkdir -p "$stubs"
    cat > "$stubs/gsettings" << 'EOF'
#!/bin/sh
case "$3" in
font-name) echo "'Open Sans 10'" ;;
monospace-font-name) echo "'Bitstream Vera Sans Mono 10'" ;;
*) exit 1 ;;
esac
EOF
    cat > "$stubs/fc-match" << EOF
#!/bin/sh
for p; do :; done
case "\$p" in
"Bitstream Vera Sans Mono"*) printf '%s\\n0\\n100\\n' "$tt/VeraMono.ttf" ;;
"Open Sans"*) printf '%s\\n0\\n\\n' "$run/AXRTSYS/Fonts/TrueType/OpenSans-Regular.ttf" ;;
*) exit 1 ;;
esac
EOF
    cat > "$stubs/xrdb" << 'EOF'
#!/bin/sh
printf 'Xft.dpi:\t96\n'
EOF
    chmod +x "$stubs/gsettings" "$stubs/fc-match" "$stubs/xrdb"
    build_probe fonts || record "fonts: probe fonts (build)" 1
    build_xwdlines || record "fonts: xwdlines build" 1
    switch=$fonts_switch
    env_file=$run/DOpus5/Environment/default
    # six rows in the lister (RAM Disk:): topaz puts all of them into a band
    # of 62 pixels under the column titles, a font of the desktop at most
    # four. The band starts after the column of the icons, which are as high
    # as the rows and touch each other in topaz
    for n in 1 2 3 4 5; do echo "$n" > "$AXRT_RAM_DIR/fonts-row-$n.txt"; done
    declare -A bank_height=([linux]=0 [axrt]=0)
    for mode in linux axrt; do
        if [[ $mode == linux ]]; then
            # a new environment: DOpus turns the fonts of the desktop on once
            rm -f "$switch"
            python3 -B "$tests/envflags.py" "$env_file" -LINUX_FONTS_SET -LINUX_FONTS
        else
            echo 0 > "$switch"
            python3 -B "$tests/envflags.py" "$env_file" +LINUX_FONTS_SET -LINUX_FONTS
        fi
        log=$logs/dopus-fonts-$mode.log
        # a run directory unpacked elsewhere: its entry for start at login
        # names the directory it was made in, and run-dopus writes it again
        if [[ $mode == linux && -z $deb ]]; then
            cp "$autostart_entry" "$work/autostart-entry.made"
            printf '[Desktop Entry]\nType=Application\nName=Linux Opus\nExec=/usr/bin/env "/elsewhere/run-dopus"\nTerminal=false\n' \
                > "$autostart_entry"
        fi
        # run-dopus replaces a DOPUS_AUTOSTART_ENTRY of its caller
        if start_dopus "$log" env PATH="$stubs:$PATH" DOPUS_AUTOSTART_ENTRY=/none.desktop ./run-dopus; then
            if [[ $mode == linux ]]; then
                named=$(tr '\0' '\n' < "/proc/$dopus_pid/environ" 2>/dev/null | sed -n 's/^DOPUS_AUTOSTART_ENTRY=//p')
                status=1; [[ $named == "$autostart_entry" ]] && status=0
                record "fonts ($mode): run-dopus names the entry for start at login ($named)" $status
                if [[ -z $deb ]]; then
                    status=1; cmp -s "$autostart_entry" "$work/autostart-entry.made" && status=0
                    record "fonts ($mode): run-dopus writes the entry of a moved run directory again" $status
                    cp "$work/autostart-entry.made" "$autostart_entry"
                fi
            fi
            want_var=$([[ $mode == linux ]] && echo 1 || echo 0)
            var=$(cat "$switch" 2>/dev/null)
            status=1; [[ $var == "$want_var" ]] && status=0
            record "fonts ($mode): DOpus tells the next start through dopus/LinuxFonts ($var)" $status
            read -r _ _ _ _ bank_h <<< "$(named_window '^Vertical$')"
            bank_height[$mode]=${bank_h:-0}
            read -r -a g <<< "$(lister_window left)"
            rows=0
            if [[ ${#g[@]} == 5 ]] && xwd -root -silent > "$work/fonts-$mode.xwd"; then
                rows=$("$XWDLINES" "$work/fonts-$mode.xwd" $((g[1] + 40)) $((g[2] + 95)) 156 62 2>/dev/null)
            fi
            if [[ $mode == linux ]]; then
                status=1; ((${rows:-0} >= 1 && ${rows:-0} <= 4)) && status=0
            else
                status=1; ((${rows:-0} >= 6)) && status=0
            fi
            record "fonts ($mode): rows of the lister in its band of 62 pixels ($rows)" $status
            stop_dopus "fonts ($mode): DOpus started through run-dopus" 30
        else
            record "fonts ($mode): DOpus start through run-dopus" 1
            kill -KILL "$dopus_pid" 2>/dev/null
        fi
        (cd "$run" && LD_LIBRARY_PATH=$run/lib FONTS_EXPECT=$mode FONTS_EM=13 timeout 120 "$work/probes/fonts") \
            > "$logs/probe-fonts-$mode.log" 2>&1 < /dev/null
        grep -q "^result: PASS" "$logs/probe-fonts-$mode.log"
        status=$?
        grep '^FAIL' "$logs/probe-fonts-$mode.log"
        record "fonts ($mode): the fonts a program of the runtime gets" $status
        if [[ $mode == linux ]]; then
            # UTF-8 text in Linux Desktop (Open Sans, 13 pixels), whose own
            # code page holds the Polish letters (AxRT 088): the same glyphs
            # with and without UTF-8 around them
            if build_probe utf8text; then
                (cd "$run" && LD_LIBRARY_PATH=$run/lib UTF8_DESKTOP_SIZE=13 timeout 120 "$work/probes/utf8text") \
                    > "$logs/probe-utf8text-desktop.log" 2>&1 < /dev/null
                grep -q "^result: PASS" "$logs/probe-utf8text-desktop.log"
                status=$?
            else
                status=1
            fi
            record "fonts (linux): UTF-8 text in the font of the desktop keeps its glyphs" $status
        fi
    done
    # the buttons of a bank in the font of the desktop (Open Sans 10, about
    # twice the rows of topaz 8)
    status=1; ((bank_height[linux] * 10 >= bank_height[axrt] * 13 && bank_height[axrt] > 0)) && status=0
    record "fonts: the button bank is higher in the font of the desktop (${bank_height[linux]}, topaz ${bank_height[axrt]})" $status
    echo 0 > "$switch"
    rm -f "$AXRT_RAM_DIR"/fonts-row-*.txt
    python3 -B "$tests/envflags.py" "$env_file" +LINUX_FONTS_SET -LINUX_FONTS
fi

echo
echo "== summary"
printf '%s\n' "${results[@]}"
echo "logs: $logs"
[[ $failed == 0 ]] && echo "run-tests: PASS" || echo "run-tests: FAIL ($failed failed)"
[[ $failed == 0 ]]
