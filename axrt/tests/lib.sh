# The tests use the variables set here
# shellcheck shell=bash disable=SC2034
# Shared helpers of the GUI tests; the tests source this file.
#
# The tests drive DOpus with xdotool on a 1280x800 screen with the default
# environment of a fresh run directory (prepare-run.sh): the lister on the
# left, the button bank in the middle. The second lister opens on the right;
# its height depends on the space a desktop panel leaves, so the path fields
# come from the window geometry. run-tests.sh sets:
#   DISPLAY      X display DOpus runs on
#   TEST_WORK    work directory for test files (host path)
#   DOPUS_PID    process id of DirectoryOpus (or of Valgrind running it)
#   DOPUS_LOG    output of that process
#   GUI_WAIT     factor for the waits after actions (default 1; larger for
#                sanitizer and Valgrind runs)

export LC_ALL=C.UTF-8
: "${TEST_WORK:?TEST_WORK is not set}" "${DOPUS_PID:?DOPUS_PID is not set}"
DOPUS_LOG=${DOPUS_LOG:-/dev/null}
GUI_WAIT=${GUI_WAIT:-1}
XDOTOOL=${XDOTOOL:-xdotool}
fails=0

# Rows of the left lister's file list, buttons of the button bank
LIST_X=240
ROW1=149 ROW2=157 ROW3=165 ROW4=173
BUTTON_COPY="754 92"
BUTTON_DELETE="754 128"
BUTTON_MAKEDIR="754 224"

xd() { "$XDOTOOL" "$@"; }

# pause <seconds>: wait, longer in slow runs
pause() { sleep "$(awk -v s="$1" -v f="$GUI_WAIT" 'BEGIN { printf "%.2f", s * f }')"; }

# AmigaDOS name of a host path (AxRT shows the Linux root as ROOT:)
aros_path() { printf 'ROOT:%s' "${1#/}"; }

# Refuse to type when a window of another program has the focus (AxRT
# windows have no name; without a window manager there is no active window)
guard() {
    local n
    n=$(xd getactivewindow getwindowname 2>/dev/null) || return 0
    [[ -z $n ]] && return 0
    echo "guard: focus on [$n], not typing" >&2
    return 1
}

# lister_window <left|right>: X window of a lister (AxRT windows have no
# name; a lister is 400 to 500 pixels wide), as "<id> <x> <y> <w> <h>"
lister_window() {
    local w X Y WIDTH HEIGHT
    for w in $(xd search --onlyvisible --name "" 2>/dev/null); do
        [[ -z $(xd getwindowname "$w" 2>/dev/null) ]] || continue
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        [[ ${WIDTH:-0} -ge 400 && ${WIDTH:-0} -le 500 && ${HEIGHT:-0} -gt 300 ]] || continue
        if [[ $1 == left && $X -lt 640 || $1 == right && $X -ge 640 ]]; then
            echo "$w $X $Y $WIDTH $HEIGHT"
            return 0
        fi
    done
    return 1
}

# requester_window: an open DOpus requester (the only windows with a name:
# "Directory Opus Request"), as "<id> <x> <y> <w> <h>"; no_requester: none
requester_window() {
    local w X Y WIDTH HEIGHT
    for w in $(xd search --onlyvisible --name '^Directory Opus Request$' 2>/dev/null); do
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        echo "$w $X $Y $WIDTH $HEIGHT"
        return 0
    done
    return 1
}
no_requester() { ! requester_window > /dev/null; }

# setpath <left|right> <AmigaDOS path>: set the path field of a lister (35
# pixels above the bottom edge of its window)
setpath() {
    local g
    read -r -a g <<< "$(lister_window "$1")" || true
    if [[ ${#g[@]} != 5 ]]; then
        echo "setpath: no $1 lister window" >&2
        return 1
    fi
    xd mousemove $((g[1] + 196)) $((g[2] + g[4] - 35)) click 1; pause 0.4
    guard || return 1
    xd key ctrl+x; xd type --delay 40 "$2"; xd key Return; pause 0.8
}

# dopus_cmd <text>: run a DOpus command through Settings/Execute Command
dopus_cmd() {
    xd mousemove 150 700 click 1; pause 0.4
    xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 95 68; sleep 0.3; xd mouseup 3
    wait_until "$(scaled 20)" requester_window; pause 1
    xd mousemove 639 421 click 1; pause 0.3
    guard || return 1
    xd key ctrl+x; xd type --delay 40 "$1"; xd mousemove 558 444 click 1
    wait_until "$(scaled 20)" no_requester; pause 2.5
}

# click_row <y> [more y ...]: select entries of the left lister
click_row() { local y; for y in "$@"; do xd mousemove "$LIST_X" "$y" click 1; pause 0.3; done; }

# click "<x> <y>"
click() { local xy; read -r -a xy <<< "$1"; xd mousemove "${xy[0]}" "${xy[1]}" click 1; }

# running <pid>: the process exists and is not a zombie (DOpus is a child of
# run-tests.sh, which reaps it only at the end)
running() {
    local st
    st=$(sed 's/.*) //' "/proc/$1/stat" 2>/dev/null) || return 1
    [[ -n $st && ${st:0:1} != Z ]]
}

alive() { running "$DOPUS_PID"; }

# step <name> <status> [detail]: one result line
step() {
    if [[ $2 == 0 ]]; then
        echo "PASS $1"
    else
        echo "FAIL $1${3:+ $3}"
        fails=$((fails + 1))
    fi
}

# wait_stable <limit s> <stable s> <command...>: wait until the output of the
# command stays the same for <stable s> (polled every 0.5 s), at most <limit s>
wait_stable() {
    local limit=$1 stable=$2 last="" now same=0 t
    shift 2
    for ((t = 0; t < limit * 2; t++)); do
        now=$("$@" 2>/dev/null)
        if [[ $now == "$last" ]]; then same=$((same + 1)); else same=0; last=$now; fi
        [[ $same -ge $((stable * 2)) ]] && return 0
        sleep 0.5
    done
    return 1
}

# wait_until <limit s> <command...>: until the command succeeds (polled every
# 0.5 s), at most <limit s>. A command DOpus runs only after a lister finished
# reading its directory shows its requester or result later than a fixed pause.
# The tests keep their earlier pauses after these waits: a lister rereads its
# directory after a change, and a click during that hits shifted rows
wait_until() {
    local limit=$1 t
    shift
    for ((t = 0; t < limit * 2; t++)); do
        "$@" > /dev/null 2>&1 && return 0
        sleep 0.5
    done
    return 1
}

# scaled <s>: a time limit in whole seconds, scaled like pause (GUI_WAIT)
scaled() { awk -v s="$1" -v f="$GUI_WAIT" 'BEGIN { printf "%d", s * f + 0.999 }'; }

# wait_screen <limit s> <stable s>: until the screen stops changing (DOpus
# done reading a directory or drawing a selection; slow under sanitizers)
screen_sum() { xwd -root -silent 2>/dev/null | md5sum; }
wait_screen() { wait_stable "$1" "$2" screen_sum; }

# Checks shared by all tests at their end
finish() {
    alive; step "DOpus still running" $?
    local n
    n=$(grep -c "waits > 5 s" "$DOPUS_LOG" 2>/dev/null)
    step "no Forbid() wait over 5 s" "$([[ ${n:-0} == 0 ]] && echo 0 || echo 1)" "($n)"
    echo "$1: $([[ $fails == 0 ]] && echo PASS || echo FAIL) ($fails failed)"
    [[ $fails == 0 ]]
}
