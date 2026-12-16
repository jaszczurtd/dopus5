#!/usr/bin/env bash
# gui-tray.sh: the icon of DOpus in the tray of the desktop
# (Program/linux_tray.c, Library/linux_dialog_tray.c), after gui-dual.sh.
# tray-watcher (tray-watcher.c) plays the panel on the bus of the run
# (run-tests.sh). It comes up after DOpus, which puts its icon in it then,
# and again after it went, as a panel that starts again. The menu of the
# icon: New Lister, Environment..., About..., a line, Quit...; each entry
# does what the item of the same name in the menus of the screen does
# (Quit... asks first, Cancel keeps DOpus running). A click on the icon
# itself brings the listers to the front (over another program's window
# under --wm marco), or opens a lister when there is none (Lister/Close All
# first).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
: "${TRAY_WATCHER:?TRAY_WATCHER is not set}"
T=$TEST_WORK/tray
rm -rf "$T"; mkdir -p "$T"

watcher=
other=
start_watcher() { "$TRAY_WATCHER" watch "$T/$1" > "$T/$1.log" 2>&1 & watcher=$!; }
stop_watcher() {
    [[ -n $watcher ]] && kill "$watcher" 2>/dev/null && wait "$watcher" 2>/dev/null
    watcher=
}
trap 'stop_watcher; [[ -n $other ]] && kill "$other" 2>/dev/null' EXIT
# registered <file>: the bus name and path of the last item in it; fails
# while it has none
registered() {
    local line
    line=$(grep '^item ' "$T/$1" 2>/dev/null | tail -n 1)
    [[ -n $line ]] && echo "${line#item }"
}
tray() { "$TRAY_WATCHER" "$1" "${item[@]}" "${@:2}"; }

start_watcher first
r=1
wait_until "$(scaled 20)" registered first && read -r -a item <<< "$(registered first)" && r=0
step "DOpus puts its icon in a tray that comes up after it" $r "($(tr '\n' '|' < "$T/first"))"

menu=$(tray menu 2>&1)
icons=$(sed -n 's/^icons //p' <<< "$menu")
entries=$(sed -n '/^entry \|^line$/p' <<< "$menu" | paste -sd '|')
r=1
grep -qx 'title Linux Opus' <<< "$menu" && grep -qx 'menu-only 0' <<< "$menu" &&
    [[ " $icons " == *" 16x16 "* && $icons != *bad* &&
        $entries == "entry New Lister|entry Environment...|entry About...|line|entry Quit..." ]] && r=0
step "the icon: the picture of DOpus, the menu New Lister, Environment..., About..., a line, Quit..." $r \
    "($(tr '\n' '|' <<< "$menu"))"

before=$(lister_ids)
more_listers() { [[ $(lister_ids | wc -l) -gt $(wc -l <<< "$before") ]]; }
r=1
tray click "New Lister" && wait_until "$(scaled 20)" more_listers && r=0
step "New Lister of the icon opens a lister" $r
pause 2
close_new_listers "$before"

about_dialog() { named_dialog '^About Linux Opus$'; }
no_about_dialog() { [[ -z $(about_dialog) ]]; }
r=1
if tray click "About..." && wait_until "$(scaled 20)" about_dialog; then
    pause 1
    wait_until "$(scaled 5)" focus_gtk_window "$(about_dialog)" && xd key Escape &&
        wait_until "$(scaled 10)" no_about_dialog && r=0
fi
step "About... of the icon shows About" $r

r=1
if tray click "Environment..." && wait_until "$(scaled 20)" gtk_env_editor; then
    pause 2
    wait_until "$(scaled 5)" focus_gtk_window "$(gtk_env_editor)" && xd key Escape &&
        wait_until "$(scaled 20)" no_env_editor && r=0
fi
step "Environment... of the icon opens the Environment editor" $r

r=1
tray click "Quit..." && answer_dialog Escape && wait_until "$(scaled 10)" no_dialog && pause 2 && alive && r=0
step "Quit... of the icon asks first; Cancel keeps DOpus running" $r

# A click on the icon with listers open opens none. Under a window manager
# (--wm) the listers come in front of another program's window; without one
# nothing restacks the windows of the display (AxRT leaves that to the
# window manager), so that part is skipped.
stacking() { xprop -root _NET_CLIENT_LIST_STACKING 2>/dev/null | sed -n 's/.*# //p' | tr -d ','; }
# above <a> <b>: X window a lies above b among the clients of the window
# manager (bottom first)
above() {
    local w
    for w in $(stacking); do
        ((w == $1)) && return 1
        ((w == $2)) && return 0
    done
    return 1
}
logo() {
    local w
    w=$(xd search --onlyvisible --class '^XLogo$' 2>/dev/null | head -n 1)
    [[ -n $w ]] && echo "$w"
}
read -r left lx ly lw _ <<< "$(lister_window left)"
before=$(lister_ids)
if [[ -n $(stacking) ]]; then
    xlogo -geometry "300x300+$((lx + 20))+$((ly + 40))" > /dev/null 2>&1 &
    other=$!
    r=1 detail="(the other window is not over the lister)"
    if [[ -n $left ]] && wait_until "$(scaled 10)" logo && logo_window=$(logo) &&
        wait_until "$(scaled 10)" above "$logo_window" "$left"; then
        detail="(not in front)"
        tray activate && wait_until "$(scaled 10)" above "$left" "$logo_window" && pause 1 &&
            [[ $(lister_ids) == "$before" ]] && r=0
    fi
    step "a click on the icon brings the listers to the front" $r "$detail"
    kill "$other" 2>/dev/null; wait "$other" 2>/dev/null; other=
else
    echo "SKIP a click on the icon brings the listers to the front: no window manager"
    r=1
    [[ -n $left ]] && tray activate && pause 2 && [[ $(lister_ids) == "$before" ]] && r=0
    step "a click on the icon with listers open opens no other" $r
fi

# Lister/Close All from the desktop right of the lister, then the icon
[[ -n $left ]] && SCREEN_SPOT="$((lx + lw + 100)) 700"
screen_menu 70 80 116
gone_all() { [[ -z $(lister_ids) ]]; }
listers_back() { [[ -n $(lister_ids) ]]; }
r=1
wait_until "$(scaled 20)" gone_all && pause 2 && tray activate && wait_until "$(scaled 20)" listers_back && r=0
step "a click on the icon without a lister opens one" $r
pause 2

stop_watcher
start_watcher again
r=1
wait_until "$(scaled 20)" registered again && r=0
step "the icon comes back when the tray starts again" $r

finish gui-tray
