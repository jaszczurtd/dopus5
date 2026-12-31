#!/usr/bin/env bash
# gui-focus.sh: the lister that gets the X focus is the active one and takes
# the keys. Intuition refuses to activate a window while a gadget is active,
# so the focus comes here while the mouse holds the title of a lister, and
# while a path field is open: from another program and from the other lister.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
F=$TEST_WORK/focus
shot=$TEST_WORK/focus.xwd
mkdir -p "$F/left" "$F/right"

xlogo -geometry 200x150+540+620 > /dev/null 2>&1 &
logo=$!
trap 'kill "$logo" 2>/dev/null' EXIT
other_program() { xd search --onlyvisible --class '^xlogo$' | head -n 1; }

# focus <window>: the X focus, until it is there
has_focus() { [[ $(xd getwindowfocus 2>/dev/null) == $(($1)) ]]; }
set_focus() { xd windowfocus "$1"; sleep 0.3; has_focus "$1"; }
focus() { wait_until 5 set_focus "$1"; pause 0.5; }
# title_colour <window>: the most common colour of its title bar
title_colour() {
    xwd -silent -id "$1" > "$shot" && "$XWDLINES" "$shot" 150 8 100 4 hist | awk 'NR == 1 { print $1 }'
}
only_active() { [[ $(title_colour "$1") == "$on" && $(title_colour "$2") == "$off" ]]; }
# path_ends <text>: the open path field has the path of the left drawer with
# that text at its end ("text" is what it has)
path_ends() {
    xd key ctrl+a ctrl+c; sleep 0.5
    text=$(timeout 3 "$CLIPBOARD_PEER" read)
    [[ $text == "$F/left"*"$1" ]]
}
open_path() { xd mousemove "$px" "$py" click 1; pause 0.5; xd key End; }

r=1 on='' off=''
if goto_dir left "$F/left" && right_lister && goto_dir right "$F/right" &&
    wait_until "$(scaled 10)" other_program; then
    read -r L x y _ h <<< "$(lister_window left)"
    read -r R _ <<< "$(lister_window right)"
    px=$((x + 196)) py=$((y + h - 35))
    focus "$R"; activate_lister right
    off=$(title_colour "$L")
    focus "$L"; activate_lister left
    on=$(title_colour "$L")
    [[ -n $on && $on != "$off" ]] && wait_until 5 only_active "$L" "$R" && r=0
fi
step "the title tells the active lister" $r "(active $on, not active $off)"

r=1
xd mousemove $((x + 150)) $((y + 12)) mousedown 1; pause 0.5
focus "$R"; focus "$L"
xd mouseup 1; pause 0.5
wait_until 5 only_active "$L" "$R" && r=0
step "a lister whose title the mouse holds is active again when the focus comes back" $r

# A window manager may have taken the drag over; the runtime then learns from
# the next movement that the button is up
r=1
xd mousemove $((x + 150)) $((y + 12)) mousedown 1; pause 0.5
focus "$R"
xd mouseup 1; pause 0.5
xd mousemove $((x + 150)) $((y + 100))
wait_until 5 only_active "$R" "$L" && r=0
step "the lister with the focus is active once the mouse lets the title of the other go" $r

focus "$L"; activate_lister left
r=1 text=''
open_path; xd type --delay 40 one
focus "$(other_program)"; focus "$L"
only_active "$L" "$R" && r=0
xd type --delay 40 two
wait_until 10 path_ends onetwo || r=1
step "a path field is edited on after the focus was in another program" $r "($text)"

r=1
open_path; xd type --delay 40 three
focus "$R"
only_active "$R" "$L" && r=0
xd type --delay 40 four
focus "$L"; activate_lister left
open_path; xd type --delay 40 five
wait_until 10 path_ends five && [[ $text != *four* ]] || r=1
xd key Escape
step "keys go to the lister with the focus and not to the path field left open in the other" $r "($text)"

goto_dir left "$TEST_WORK"
finish gui-focus
