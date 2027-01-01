#!/usr/bin/env bash
# gui-menus.sh: items of the menus of DOpus on Linux. After gui-scenario.sh
# (two listers). Settings/Clock shows the clock in its own window (the screen
# of AxRT has no title bar) and hides it again, also from the close button
# of that window; Lister/Dual Lister of the menu of the screen toggles the
# active lister; Print and PrintDir hand a file and a listing to lp, Format
# and Diskcopy start gnome-disks (the lp and gnome-disks of run-tests.sh
# only record "<working directory>|<arguments>" in $TEST_WORK/<name>.log);
# Project/Help opens the HTML help with xdg-open. Project/About shows that
# the port is based on AxRuntime, whose author opens the list of the people
# thanked. The menu of an empty part of a lister opens its directory in the
# terminal and in VSCode, after a separator below Paste (from clipboard).
# Menu items and separators are about 16 pixels high, from y 52.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/menus
LP_LOG=$TEST_WORK/lp.log
DISKS_LOG=$TEST_WORK/gnome-disks.log

rm -rf "$M"; mkdir -p "$M"; echo "print me" > "$M/a.txt"
rm -f "$LP_LOG" "$DISKS_LOG"

# opened <list>: a window opened since that list of windows_now; closed <id>
opened() { [[ -n $(new_windows "$1") ]]; }
gone() { ! windows_now | grep -qx "$1"; }

# The GTK clock is absent from windows_now, even while visible.
clock_window() { gtk_window_named Clock; }
clock_hidden() { ! clock_window; }
screen_menu 158 186 52
r=1
if wait_until "$(scaled 10)" clock_window; then
    pause 1
    screen_menu 158 186 52
    wait_until "$(scaled 10)" clock_hidden && r=0
fi
step "Settings/Clock shows the clock in a window of its own and hides it" $r

# Its Close button turns it off.
screen_menu 158 186 52
r=1
if wait_until "$(scaled 10)" clock_window; then
    clock=$(clock_window)
    if wait_until "$(scaled 5)" focus_gtk_window "$clock"; then
        xd key alt+c
        wait_until "$(scaled 10)" clock_hidden && r=0
    fi
fi
step "the close button of the clock window turns the clock off" $r
pause 1

# Lister/Dual Lister of the menu of the screen: the active lister, else the
# source lister (here the left one; the menu comes from a click on the
# desktop), shows two panels, then one again
goto_dir left "$M"
read -r left _ <<< "$(lister_window left)" || true
click_row "$ROW1"   # the left lister becomes the source
# its pixels as after the click of screen_menu on the desktop: inactive
# (an active lister has a lighter frame)
xd mousemove 150 700 click 1
pause 1
single=$(xwd_sum -id "$left")
screen_menu 70 80 196
r=1
# after the menu has gone (it covers part of the lister) and the screen is
# still again: a lister changed only by drawing would pass at once
dual() { wait_screen "$(scaled 5)" 1; [[ $(xwd_sum -id "$left") != "$single" ]]; }
if wait_until "$(scaled 10)" dual; then
    pause 1
    screen_menu 70 80 196
    back() { read -r left _ <<< "$(lister_window left)"; wait_screen "$(scaled 5)" 1; [[ $(xwd_sum -id "$left") == "$single" ]]; }
    wait_until "$(scaled 10)" back && r=0
fi
step "Lister/Dual Lister of the menu of the screen toggles the active lister" $r
pause 1

# A click on the desktop closes the menu of a lister and leaves no lister
# active: Dual Lister then toggles the source lister (the left one, locked),
# not the lister whose menu was open
desktop_closes_menu() {
    local before popup WINDOW X Y WIDTH HEIGHT
    eval "$(window_shell "$1")"
    before=$(windows_now)
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 3
    wait_until "$(scaled 8)" opened "$before" || return 1
    popup=$(new_windows "$before" | head -n 1)
    pause 0.5
    xd mousemove 150 700 click 1
    wait_until "$(scaled 8)" gone "$popup" && wait_screen "$(scaled 10)" 1
}
r=1 changed=
right_lister && read -r right _ <<< "$(lister_window right)"
if [[ -n ${right:-} ]] && activate_lister left && remote_cmd "Set lock on" && activate_lister right &&
    desktop_closes_menu "$right"; then
    single=$(xwd_sum -id "$left") right_sum=$(xwd_sum -id "$right")
    screen_menu 70 80 196
    toggled() {
        wait_screen "$(scaled 5)" 1
        changed=
        [[ $(xwd_sum -id "$left") == "$single" ]] || changed=left
        [[ $(xwd_sum -id "$right") == "$right_sum" ]] || changed+=right
        [[ -n $changed ]]
    }
    if wait_until "$(scaled 10)" toggled; then
        [[ $changed == left ]] && r=0
        screen_menu 70 80 196
        wait_until "$(scaled 10)" back
    fi
fi
step "after a click on the desktop closed the menu of a lister, Dual Lister takes the source lister" $r \
    "(toggled: ${changed:-none})"
activate_lister left && remote_cmd "Set lock off"

# A normal directory has no Amiga .info. Its folder image must appear in
# the same lister when a View As item is picked, then vanish in Name mode.
V=$TEST_WORK/menus-view
mkdir -p "$V/child"
printf 'plain text\n' > "$V/file.txt"
view_pixels() {
    local count
    xwd -silent -id "$left" > "$TEST_WORK/menus-view.xwd" 2>/dev/null || return 1
    count=$(python3 "$(dirname "${BASH_SOURCE[0]}")/theme.py" count "$TEST_WORK/menus-view.xwd" |
        awk '$1 == "folder" {print $2}')
    [[ -n $count ]] || return 1
    # Name can show a row-sized folder icon; the Icon view has a 48px image.
    if [[ $1 == icon ]]; then ((count >= 600)); else ((count < 600)); fi
}
screen_view_as() (
    local row=$1 before menu sub WINDOW X Y WIDTH HEIGHT
    before=$(windows_now)
    screen_menu 70
    trap 'xd mouseup 3' EXIT
    # The menu strip and the Lister menu have separate X windows. View As
    # is the last submenu, immediately above the separator and Filter.
    for menu in $(new_windows "$before"); do
        eval "$(window_shell "$menu")"
        ((HEIGHT > 200)) && break
    done
    [[ -n $menu ]] && ((HEIGHT > 200)) || return 1
    before=$(windows_now)
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 48))
    wait_until "$(scaled 8)" opened "$before" || return 1
    sub=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$sub")"
    xd mousemove $((X + WIDTH / 2)) $((Y + 10 + row * 18)); pause 0.4
    xd mouseup 3
    trap - EXIT
    wait_until "$(scaled 8)" gone "$sub" && wait_until "$(scaled 8)" gone "$menu"
)
popup_view_as() (
    local location=$1 row=$2 before parent child WINDOW X Y WIDTH HEIGHT
    eval "$(window_shell "$left")"
    before=$(windows_now)
    if [[ $location == hold ]]; then
        xd mousemove "$LIST_X" "$ROW1"; pause 0.3; xd mousedown 3 mousemove $((LIST_X + 3)) "$ROW1"
        trap 'xd mouseup 3' EXIT
    elif [[ $location == row ]]; then
        click_row "$ROW2"
        xd mousedown 3 mousemove $((LIST_X + 3)) "$ROW2" mouseup 3
    else
        xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 3
    fi
    wait_until "$(scaled 8)" opened "$before" || return 1
    parent=$(new_windows "$before" | head -n 1)
    # Let the window finish mapping and drawing before moving off the entry.
    pause 0.5
    eval "$(window_shell "$parent")"
    [[ ${WINDOW:-} == "$parent" ]] || return 1
    if [[ $location != background ]]; then
        # Last items of the file menu: View As, separator, Copy Path.
        xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 32))
    else
        # Iconify, Snapshot, separator, View As.
        xd mousemove $((X + WIDTH / 2)) $((Y + 46))
    fi
    before=$(printf '%s\n%s\n' "$before" "$parent" | sort)
    if ! wait_until "$(scaled 8)" opened "$before"; then
        xwd -silent -id "$parent" > "$TEST_WORK/menus-view-$location.xwd" 2>/dev/null
        xd key Escape
        return 1
    fi
    child=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$child")"
    xd mousemove $((X + WIDTH / 2)) $((Y + 8 + row * 16)); pause 0.3
    xd mousemove $((X + WIDTH / 2 + 2)) $((Y + 8 + row * 16)); pause 0.3
    if [[ $location != hold ]]; then xd click 1; fi
)
goto_dir left "$V"
read -r left _ <<< "$(lister_window left)"
r=1; screen_view_as 1 && wait_until "$(scaled 18)" view_pixels icon && r=0
step "screen Lister/View As/Icon shows the directory in the same lister" $r
r=1; screen_view_as 0 && wait_until "$(scaled 15)" view_pixels name && r=0
step "screen Lister/View As/Name restores the last active icon lister" $r
r=1; popup_view_as background 1 && wait_until "$(scaled 18)" view_pixels icon && r=0
step "right-clicking an empty part of the name list offers View As/Icon" $r
r=1; popup_view_as background 0 && wait_until "$(scaled 15)" view_pixels name && r=0
step "right-clicking an empty part of the icon lister offers View As/Name" $r

# Open this folder in Terminal and Open this folder in VSCode, the last items
# of that menu, start the terminal in the directory and "code ." there (the
# programs of run-tests.sh record it). Without code its item is not there: the
# menu ends one item higher.
CODE_LOG=$TEST_WORK/code.log
TERM_LOG=$TEST_WORK/x-terminal-emulator.log
F="$TEST_WORK/menus project"
mkdir -p "$F"; rm -f "$CODE_LOG" "$TERM_LOG"
background_menu() {
    local before
    eval "$(window_shell "$left")"
    before=$(windows_now)
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 3
    wait_until "$(scaled 8)" opened "$before" || return 1
    popup=$(new_windows "$before" | head -n 1)
    pause 0.5
    eval "$(window_shell "$popup")"
}
# from_bottom <y>: clicks the item so far above the end of the open menu
from_bottom() { xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - $1)); pause 0.3; xd click 1; }
started_with() { [[ $(cat "$1" 2>/dev/null) == "$F|$2" ]]; }
# menu_end: the last four lines of the open menu, t for a line of text (at
# least 4 rows high) and s for a separator (a row or two)
menu_end() {
    local top bottom kinds=
    xwd -silent -id "$popup" > "$TEST_WORK/menus-popup.xwd" 2>/dev/null || return 1
    while read -r top bottom; do
        if ((bottom - top >= 4)); then kinds+=t; else kinds+=s; fi
    done < <("$XWDLINES" "$TEST_WORK/menus-popup.xwd" 8 4 $((WIDTH / 2 - 8)) $((HEIGHT - 10)) pos)
    echo "${kinds: -4}"
}
goto_dir left "$F"
# New File, Paste (from clipboard) when available, a separator, then the two programs
r=1; ending=
if background_menu; then
    ending=$(menu_end)
    xd key --delay 1 Escape
    wait_until "$(scaled 5)" gone "$popup" && [[ $ending == tstt ]] && r=0
fi
step "a separator precedes the programs that open the directory" $r "(end of the menu: ${ending:-none})"
r=1; background_menu && with_code=$HEIGHT && from_bottom 12 && wait_until "$(scaled 10)" started_with "$CODE_LOG" . && r=0
step "right-clicking an empty part of a lister offers to open its directory in VSCode" $r "($(cat "$CODE_LOG" 2>/dev/null))"
r=1; background_menu && from_bottom 28 && wait_until "$(scaled 10)" started_with "$TERM_LOG" "" && r=0
step "right-clicking an empty part of a lister offers to open its directory in a terminal" $r "($(cat "$TERM_LOG" 2>/dev/null))"
fake_code=$(type -P code)
mv "$fake_code" "$fake_code.off"
if ! type -P code > /dev/null; then
    rm -f "$TERM_LOG"
    r=1; background_menu && ((HEIGHT < with_code && HEIGHT > with_code - 24)) && from_bottom 12 &&
        wait_until "$(scaled 10)" started_with "$TERM_LOG" "" && r=0
    ((r)) && xd key --delay 1 Escape
    step "without VSCode the menu ends with the terminal" $r
fi
mv "$fake_code.off" "$fake_code"
goto_dir left "$V"
activate_lister left
before=$(windows_now)
xd mousemove "$LIST_X" "$ROW2" mousedown 3 mousemove $((LIST_X + 18)) "$ROW2" mouseup 3
xd sleep 0.1 mousemove "$LIST_X" "$ROW2" click 3
r=1
if wait_until "$(scaled 5)" opened "$before"; then
    popup=$(new_windows "$before" | head -n 1)
    pause 0.5
    # A short press can leave AxRT repeating Escape after the menu closes.
    xd key --delay 1 Escape
    wait_until "$(scaled 5)" gone "$popup" && r=0
fi
step "a right-click just after a cancelled drag still opens the file menu" $r
pause 1
r=1; popup_view_as row 1 && wait_until "$(scaled 18)" view_pixels icon && r=0
step "a short right-click with slight movement on a selected file offers View As/Icon after Escape" $r
screen_view_as 0 && wait_until "$(scaled 15)" view_pixels name
r=1; popup_view_as hold 1 && wait_until "$(scaled 18)" view_pixels icon && r=0
step "holding the right button on a directory can also switch to icons" $r
screen_view_as 0

# Print of the selected file, PrintDir of the drawer (None first: a click
# on a selected row would take the selection off)
goto_dir left "$M"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
dopus_cmd "+Print"
printed() { grep -qF "|-- $M/a.txt" "$LP_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" printed && r=0
step "Print hands the selected file to lp" $r "($(tail -n 1 "$LP_LOG" 2>/dev/null))"
: > "$LP_LOG"
dopus_cmd "+PrintDir"
listed() { grep -q '|-- /tmp/dopus-tmp\.' "$LP_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" listed && r=0
step "PrintDir hands a listing of the drawer to lp" $r "($(tail -n 1 "$LP_LOG" 2>/dev/null))"

# The Lister menu (the arrow button of the status row) open while Use of the
# Environment gives the listers new settings: the menu keeps its items. The
# editor, moved off the lister, waits (SIGSTOP) with the keys of Use until the
# menu is up. Print Directory is 98 pixels above the end of the menu
lister_focused() { [[ $(xd getwindowfocus -f 2>/dev/null) == "$left" ]]; }
lister_menu() {
    local before
    eval "$(window_shell "$left")"
    before=$(windows_now)
    xd windowactivate "$left" 2>/dev/null || xd windowfocus "$left"
    wait_until "$(scaled 5)" lister_focused || return 1
    pause 0.5
    xd mousemove $((X + WIDTH - 99)) $((Y + 33)) click 1
    wait_until "$(scaled 8)" opened "$before" || return 1
    popup=$(new_windows "$before" | head -n 1)
    pause 0.5
    eval "$(window_shell "$popup")"
}
striped_rows() { gtk_env_open && xd key alt+p && pause 1; }
: > "$LP_LOG"
r=1; helper=
if striped_rows; then
    helper=$(xprop -id "$(gtk_env_editor)" -notype _NET_WM_PID | sed -n 's/.*= //p')
    eval "$(window_shell "$left")"
    xd windowmove "$(gtk_env_editor)" $((X + WIDTH + 20)) 60; pause 0.5
    kill -STOP "$helper"
    xd key alt+u
    lister_menu && r=0
    kill -CONT "$helper"
    wait_until "$(scaled 20)" no_env_editor || r=1
    pause 2
fi
((r == 0)) && from_bottom 98 && wait_until "$(scaled 10)" listed || r=1
wait_until "$(scaled 5)" gone "${popup:-none}" || xd key --delay 1 Escape
step "the Lister menu keeps its items while Use of the Environment changes the listers" $r \
    "($(tail -n 1 "$LP_LOG" 2>/dev/null))"
striped_rows && xd key alt+u && wait_until "$(scaled 20)" no_env_editor
pause 1

# Format and Diskcopy without a medium: the disk program alone
dopus_cmd "+Format"
formatted() { grep -qx '.*|' "$DISKS_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" formatted && r=0
step "Format starts gnome-disks" $r "($(tail -n 1 "$DISKS_LOG" 2>/dev/null))"
: > "$DISKS_LOG"
dopus_cmd "+Diskcopy"
r=1; wait_until "$(scaled 10)" formatted && r=0
step "Diskcopy starts gnome-disks" $r "($(tail -n 1 "$DISKS_LOG" 2>/dev/null))"

# A plain directory under /media is not a format target, even on a block device.
media_dir=/media/$(id -un)
if [[ -d $media_dir ]] && ! findmnt --mountpoint "$media_dir" >/dev/null &&
    [[ $(findmnt --noheadings --nofsroot -o SOURCE --target "$media_dir") == /dev/* ]]; then
    : > "$DISKS_LOG"
    dopus_cmd "+Format ROOT:${media_dir#/}"
    r=1; wait_until "$(scaled 10)" formatted && r=0
    step "Format on an ordinary directory leaves the block device unselected" $r "($(tail -n 1 "$DISKS_LOG" 2>/dev/null))"
fi

# Project/Help: the main page of the help (HTML made from the guide by
# guide2html.py when the run directory was prepared) goes to xdg-open
OPEN_LOG=$TEST_WORK/xdg-open.log
: > "$OPEN_LOG"
screen_menu 15 60 128
helped() { grep -q '|.*/DOpus5/Help/html/DOpus5/node-main\.html$' "$OPEN_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" helped && [[ -s $RUN_DIR/DOpus5/Help/html/DOpus5/node-main.html ]] && r=0
step "Project/Help opens the main page of the help in the browser" $r "($(tail -n 1 "$OPEN_LOG" 2>/dev/null))"

install_page=$RUN_DIR/DOpus5/Help/html/DOpus5/node-installation.html
r=1; grep -q 'XDG_CONFIG_HOME' "$install_page" && grep -q 'DOPUS_PORTABLE=1' "$install_page" && r=0
step "Linux installation help gives both Environment locations" $r

# Project/About (the item over Help): a dialog of the desktop. Its texts are
# read through the clipboard, one for each Tab: the list of the people
# thanked has the keyboard when the dialog opens, the text beside the logo
# comes after the Close button
about_dialog() { named_dialog '^About Linux Opus$'; }
no_about_dialog() { [[ -z $(about_dialog) ]]; }
copied() { xd key ctrl+a ctrl+c; pause 0.3; timeout 3 "$CLIPBOARD_PEER" read; }
screen_menu 15 60 112
info=""; people=""; id=""
if wait_until "$(scaled 20)" about_dialog > /dev/null; then
    id=$(about_dialog)
    pause 1
    if wait_until "$(scaled 5)" focus_gtk_window "$id"; then
        for _ in 1 2 3 4; do
            text=$(copied)
            [[ $text == *"following people:"* ]] && people=$text
            [[ $text == *"Linux port: "* ]] && info=$text
            [[ -n $info && -n $people ]] && break
            xd key Tab; pause 0.3
        done
    fi
fi
r=1; grep -qx "Linux port: Marcin 'Jaszczur' Kielesiński" <<< "$info" && grep -qx 'Based on AxRuntime' <<< "$info" && r=0
step "Project/About says that the port is based on AxRuntime" $r "($(tr '\n' '|' <<< "$info"))"
version=$(sed -n 's/^LINUX_OPUS_VERSION=//p' "$(dirname "${BASH_SOURCE[0]}")/../version")
about_build=$(sed -n '/^Build date: /p' <<< "$info")
r=1
[[ -n $version && $about_build == "Build date: "*"  |  Package version: $version" ]] && r=0
step "Project/About shows the package release beside the build date" $r "($about_build)"
# the two names after "of the following people:" and the empty line under it
thanked=$(awk 'found && NF { print; if (++n == 2) exit } /following people:$/ { found = 1 }' <<< "$people" | paste -sd '|')
r=1
if [[ -n $id ]]; then
    xd key Escape
    wait_until "$(scaled 10)" no_about_dialog && [[ $thanked == "Krzysztof 'deadwood' Śmiechowicz|Mark Allen" ]] && r=0
fi
alive || r=1
step "the author of AxRuntime opens the list of the people thanked; Escape closes About" $r "($thanked)"

finish gui-menus
