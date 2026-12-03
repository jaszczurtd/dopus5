#!/usr/bin/env bash
# Under a window manager (run-tests.sh --wm marco), after the other tests:
# a lister next to a window of a Linux program (xlogo). The lister's X
# window carries its title and the program name, follows a change of the
# title, takes the focus and comes to the front on a click, is drawn again
# after the other window covered it, comes back from the minimised state,
# and Alt+Tab switches between it and the other window, after which text
# typed into the lister comes without Alt. The borderless
# button bank is an ordinary window (below an active xlogo) that stays off
# the panel and the pager, like a tool palette, and its drag bar moves it
# with the window manager, while an Intuition menu stays a dock.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/windows

# prop <window> <property>: the value of an X property as xprop prints it
prop() { xprop -id "$1" "$2" 2>/dev/null; }
title_has() { prop "$lw" _NET_WM_NAME | grep -q "$1" && prop "$lw" WM_NAME | grep -q "$1"; }
active_is() { [[ $(xd getactivewindow 2>/dev/null) == "$1" ]]; }
# above <a> <b>: window a lies above window b in the stacking order of the
# window manager (_NET_CLIENT_LIST_STACKING, client windows, bottom first)
stack_pos() {
    local i=0 w
    for w in $(xprop -root _NET_CLIENT_LIST_STACKING | sed 's/.*# //; s/,//g'); do
        [[ $((w)) == $(($1)) ]] && { echo $i; return; }
        i=$((i + 1))
    done
    echo -1
}
above() { [[ $(stack_pos "$1") -gt $(stack_pos "$2") ]]; }
iconic() { prop "$lw" WM_STATE | grep -q "window state: Iconic"; }
# docks: visible AxRT windows of type dock (menus, pop-ups)
docks() {
    local w n=0
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        prop "$w" _NET_WM_WINDOW_TYPE | grep -q _NET_WM_WINDOW_TYPE_DOCK && n=$((n + 1))
    done
    echo $n
}
normal() { prop "$lw" WM_STATE | grep -q "window state: Normal"; }
lister_sum() { xwd_sum -id "$lw"; }

rm -rf "$M"; mkdir -p "$M/win_one" "$M/win_two"
touch "$M/win_one/a.txt" "$M/win_two/b.txt"

read -r lw lx ly lww _ <<< "$(lister_window left)" || true
step "left lister found" "$([[ -n ${lw:-} ]] && echo 0 || echo 1)"
[[ -n ${lw:-} ]] || { finish gui-windows; exit; }

# the X window shows the title of the lister and the name of the program
setpath left "$(aros_path "$M/win_one")/"
wait_until "$(scaled 10)" title_has win_one
step "X title follows the lister title" $? "($(prop "$lw" _NET_WM_NAME))"
setpath left "$(aros_path "$M/win_two")/"
wait_until "$(scaled 10)" title_has win_two
step "X title changes with the directory" $? "($(prop "$lw" _NET_WM_NAME))"
prop "$lw" WM_CLASS | grep -q '= "DirectoryOpus", "AxRT_Window"'
step "WM_CLASS names the program" $? "($(prop "$lw" WM_CLASS))"

python3 - "$lw" "$RUN_DIR/window-icon.argb" <<'PY'
import re
import struct
import subprocess
import sys
from pathlib import Path

window, icon = sys.argv[1:]
prop = subprocess.check_output(
    ["xprop", "-id", window, "-f", "_NET_WM_ICON", "32c", " = $0+\n", "_NET_WM_ICON"],
    text=True,
)
expected = list(word[0] for word in struct.iter_unpack("<I", Path(icon).read_bytes()))
actual = [int(value) for value in re.findall(r"\d+", prop.partition("=")[2])]
sys.exit(0 if actual == expected else 1)
PY
step "the lister publishes the Opus icon for the taskbar" $?

# a Linux program away from the lister; it takes the focus when it maps
xlogo -geometry 300x260+900+460 > /dev/null 2>&1 & xpid=$!
xl=""
for _ in $(seq 1 40); do
    xl=$(xd search --onlyvisible --class '^XLogo$' 2>/dev/null | head -1)
    [[ -n $xl ]] && break
    sleep 0.25
done
step "xlogo window" "$([[ -n $xl ]] && echo 0 || echo 1)"

# a click on the lister's title bar gives it the focus and brings it up
xd mousemove $((lx + lww / 2)) $((ly + 8)) click 1
wait_until "$(scaled 5)" active_is "$lw"
step "click focuses the lister" $?
above "$lw" "$xl"
step "lister above xlogo after the click" $?

# DOpus draws the lister again after xlogo covered it: same pixels, with
# the lister inactive both times
xd windowactivate "$xl" 2>/dev/null
wait_until "$(scaled 5)" active_is "$xl"; pause 1
wait_screen 30 2
before=$(lister_sum)
xd windowmove "$xl" $((lx + 60)) $((ly + 120)); pause 1
xd windowmove "$xl" 900 460; pause 1
wait_screen 30 2
[[ $(lister_sum) == "$before" ]]
step "lister drawn again after xlogo covered it" $?

# minimise and restore (the panel does the same through _NET_ACTIVE_WINDOW)
xd windowactivate "$lw" 2>/dev/null
wait_until "$(scaled 5)" active_is "$lw"; pause 1
wait_screen 30 2
before=$(lister_sum)
xd windowminimize "$lw" 2>/dev/null
wait_until "$(scaled 5)" iconic
step "lister minimised" $?
xd windowactivate "$lw" 2>/dev/null
wait_until "$(scaled 5)" normal
step "lister restored" $?
pause 1
wait_screen 30 2
[[ $(lister_sum) == "$before" ]]
step "lister drawn after the restore" $?

# Alt+Tab: away from the lister and back
active_is "$lw" || { xd windowactivate "$lw" 2>/dev/null; wait_until "$(scaled 5)" active_is "$lw"; }
xd key alt+Tab
wait_until "$(scaled 5)" eval '! active_is "$lw"'
step "Alt+Tab leaves the lister" $?
pause 0.5
xd key alt+Tab
wait_until "$(scaled 5)" active_is "$lw"
step "Alt+Tab returns to the lister" $?

# the window manager grabs the keyboard after the press of Alt went to the
# lister and gets its release: text typed into the lister afterwards comes
# without Alt (AxRT kept Alt down, and the path came out as Alt characters)
setpath left "$(aros_path "$M/win_one")/"
wait_until "$(scaled 10)" title_has win_one
step "text typed after Alt+Tab reaches the lister without Alt" $? "($(prop "$lw" _NET_WM_NAME))"

# the borderless button bank: an ordinary window of the session, a tool
# palette (the window manager keeps the skip states it asked for)
read -r bw _ <<< "$(bank_window "$BUTTON_ALL")" || true
step "button bank found" "$([[ -n ${bw:-} ]] && echo 0 || echo 1)"
if [[ -n ${bw:-} ]]; then
    prop "$bw" _NET_WM_WINDOW_TYPE | grep -q _NET_WM_WINDOW_TYPE_NORMAL
    step "button bank is an ordinary window" $? "($(prop "$bw" _NET_WM_WINDOW_TYPE))"
    prop "$bw" _NET_WM_STATE | grep -q _NET_WM_STATE_SKIP_TASKBAR && prop "$bw" _NET_WM_STATE | grep -q _NET_WM_STATE_SKIP_PAGER
    step "button bank not on the panel or in the pager" $? "($(prop "$bw" _NET_WM_STATE))"
    xd windowactivate "$xl" 2>/dev/null
    wait_until "$(scaled 5)" active_is "$xl"
    above "$xl" "$bw"
    step "active xlogo above the button bank" $?

    # its drag bar (the top 6 pixels): the window manager moves the bank
    # with its contents during the drag (AxRT, _NET_WM_MOVERESIZE); then
    # back to where the buttons of the other tests are
    # bank_drag <dx> <dy>: sets mid (X of the bank midway) and X, Y after
    bank_drag() {
        local x0 y0
        eval "$(window_shell "$bw")"; x0=$X; y0=$Y
        xd mousemove $((x0 + 30)) $((y0 + 3)) mousedown 1; sleep 0.4
        xd mousemove $((x0 + 30 + $1 / 3)) $((y0 + 3 + $2 / 3)); sleep 0.4
        xd mousemove $((x0 + 30 + $1 * 2 / 3)) $((y0 + 3 + $2 * 2 / 3)); sleep 0.6
        mid=$(window_shell "$bw" | sed -n 's/^X=//p')
        xd mousemove $((x0 + 30 + $1)) $((y0 + 3 + $2)); sleep 0.4; xd mouseup 1
        pause 1.5
        eval "$(window_shell "$bw")"
    }
    eval "$(window_shell "$bw")"; bank_x=$X; bank_y=$Y
    bank_drag 60 60
    r=1; [[ ${mid:-$bank_x} -gt $bank_x && $X == $((bank_x + 60)) && $Y == $((bank_y + 60)) ]] && r=0
    step "the drag bar of the button bank moves it with the window manager, during the drag" $r \
        "(from $bank_x $bank_y, x ${mid:-?} midway, to $X $Y)"
    bank_drag -60 -60
    r=1; [[ $X == "$bank_x" && $Y == "$bank_y" ]] && r=0
    step "the button bank dragged back to its place" $r "($X $Y)"
fi

# an Intuition menu (right button held over the desktop) stays a dock
before=$(docks)
xd mousemove 150 700 click 1; pause 0.4
xd mousedown 3; pause 1
during=$(docks)
xd mouseup 3; pause 1
[[ $during -gt $before ]]
step "Intuition menu is a dock" $? "(docks $before, with the menu $during)"

kill "$xpid" 2>/dev/null; wait "$xpid" 2>/dev/null
pause 1
alive; step "DOpus alive" $?
finish gui-windows
