#!/usr/bin/env bash
# gui-menus.sh: items of the menus of DOpus on Linux. After gui-scenario.sh
# (two listers). Settings/Clock shows the clock in its own window (the screen
# of AxRT has no title bar) and hides it again, also from the close button
# of that window; Lister/Dual Lister of the menu of the screen toggles the
# active lister; Print and PrintDir hand a file and a listing to lp, Format
# and Diskcopy start gnome-disks (the lp and gnome-disks of run-tests.sh
# only record "<working directory>|<arguments>" in $TEST_WORK/<name>.log);
# Project/Help opens the HTML help with xdg-open.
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

# Settings/Clock (first item): its own window, which goes again
before=$(windows_now)
screen_menu 158 186 52
r=1; clock=
if wait_until "$(scaled 10)" opened "$before"; then
    clock=$(new_windows "$before" | head -n 1)
    pause 1
    screen_menu 158 186 52
    wait_until "$(scaled 10)" gone "$clock" && r=0
fi
step "Settings/Clock shows the clock in a window of its own and hides it" $r

# its close button turns it off
before=$(windows_now)
screen_menu 158 186 52
r=1
if wait_until "$(scaled 10)" opened "$before"; then
    clock=$(new_windows "$before" | head -n 1)
    pause 1
    eval "$(window_shell "$clock")"
    xd mousemove $((X + 14)) $((Y + 12)) click 1   # the middle of the close gadget
    wait_until "$(scaled 10)" gone "$clock" && r=0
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

finish gui-menus
