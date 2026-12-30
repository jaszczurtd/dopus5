#!/usr/bin/env bash
# gui-desktop.sh: the desktop of DOpus shows the XDG desktop directory of the
# session ($HOME/Desktop in the test environment; run-tests.sh creates it), as
# the desktop of a Linux session does: a file copied there by another
# program appears as an icon, and goes when the file is deleted. Compares the
# strip of the screen above the listers, where new desktop icons go. Delete
# on a selected icon asks in a dialog of the desktop. GetSizes on a drawer
# selected there runs without a source lister. A double-click on the drawer
# opens a lister of its own as a list of names, or as Open folders and disks
# as on the Desktop page of the Environment says; a view chosen in that lister
# stays for the drawer once Settings/Save Layout saved it.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
D=$HOME/Desktop
F=$D/dopus-desktop-test.txt

# checksum of the strip above the listers, left of the button bank
strip() { screen_part 60 0 640 48 | md5sum; }
# grab <file>: that strip as a picture
grab() { screen_part 60 0 640 48 > "$1"; }

rm -f "$F"
wait_screen "$(scaled 20)" 1
empty=$(strip)
grab "$TEST_WORK/desktop-empty.pnm"
echo "a file on the desktop" > "$F"
changed() { [[ $(strip) != "$empty" ]]; }
same() { [[ $(strip) == "$empty" ]]; }
r=1; wait_until "$(scaled 30)" changed && r=0
step "a file copied into the desktop directory appears on the desktop" $r
pause 2

# A double-click on the icon of a file without an icon of its own opens it as
# a double-click in a lister does: the desktop program for plain text through
# xdg-open, not the tool of the stand-in icon (which AxRT does not have). The
# icon is where the strip changed
grab "$TEST_WORK/desktop-icon.pnm"
read -r ix iy <<< "$(changed_centre "$TEST_WORK/desktop-icon.pnm" "$TEST_WORK/desktop-empty.pnm")"
[[ -n $ix ]] && ix=$((ix + 60))
rm -f "$TEST_WORK/xdg-open.log"
r=1
if [[ -n $ix ]]; then
    xd mousemove "$ix" "$iy" click --repeat 2 --delay 120 1
    opened() { grep -qF "|$F" "$TEST_WORK/xdg-open.log" 2>/dev/null; }
    wait_until "$(scaled 15)" opened && r=0
fi
req=$(dialog_window)
step "a double-click on the desktop icon of a plain text file opens it with xdg-open" $r "(icon at ${ix:-?},${iy:-?}${req:+, dialog open})"
if [[ -n $req ]]; then
    xd windowfocus "$req"; pause 0.5; xd key Escape; pause 1
fi

# A click beside the icon takes its selection away; typing the start of the
# name selects it again, and Return opens it as the double-click does
rm -f "$TEST_WORK/xdg-open.log"
r=1
if [[ -n $ix ]]; then
    xd mousemove $((ix + 100)) "$iy" click 1; pause 1
    xd type --delay 60 "dopus-d"; pause 0.3; xd key Return
    wait_until "$(scaled 15)" opened && r=0
fi
step "typing the start of a name on the desktop selects its icon, and Return opens it" $r

# Delete (button 5 of the Vertical bank) on the selected icon: no source
# lister, so the requester has the screen as its parent and opens at the
# pointer, as a dialog of the desktop (before, such requesters stayed
# requesters of Intuition); Escape keeps the file
r=1
read -r -a g <<< "$(named_window '^Vertical$')"
if [[ -n $ix && ${#g[@]} == 5 ]]; then
    xd mousemove "$ix" "$iy" click 1; pause 1
    xd mousemove $((g[1] + g[3] / 2)) $((g[2] + 13 + 12 * 5)) click 1
    if wait_until "$(scaled 15)" new_dialog; then
        answer_dialog Escape
        wait_until "$(scaled 10)" no_dialog && [[ -f $F ]] && r=0
    fi
fi
step "Delete on a desktop icon asks in a dialog of the desktop; Escape keeps the file" $r

rm -f "$F"
r=1; wait_until "$(scaled 30)" same && r=0
step "the icon goes when the file is deleted" $r

# GetSizes (button 19 of the Vertical bank) on a drawer selected on the
# desktop: the source is then the desktop directory, without a lister, and
# GetSizes took the block size from the directory of a lister that is not
# there (DOpus went down on the bad pointer)
G=$D/dopus-desktop-sizes
mkdir -p "$G/sub"
head -c 300000 /dev/zero > "$G/data.bin"
r=1 ix=
if wait_until "$(scaled 30)" changed; then
    pause 2
    grab "$TEST_WORK/desktop-drawer.pnm"
    read -r ix iy <<< "$(changed_centre "$TEST_WORK/desktop-drawer.pnm" "$TEST_WORK/desktop-empty.pnm")"
fi
if [[ -n $ix ]]; then
    ix=$((ix + 60))
    xd mousemove "$ix" "$iy" click 1; pause 1
    read -r -a g <<< "$(named_window '^Vertical$')"
    if [[ ${#g[@]} == 5 ]]; then
        xd mousemove $((g[1] + g[3] / 2)) $((g[2] + 13 + 12 * 19)) click 1
        # DOpus went down some seconds after the click
        gone() { ! alive; }
        wait_until "$(scaled 10)" gone || r=0
    fi
fi
step "GetSizes on a drawer selected on the desktop, without a source lister, leaves DOpus running" $r \
    "(icon at ${ix:-?},${iy:-?})"

# open_drawer: a double-click on the icon of the drawer; desk_lister is the
# lister that opens (over the icon: close_drawer before the next one).
# drawer_view: icon or name, by the pixels of folder of the theme in that
# lister: a row of the list has a small folder for sub, an icon 48 pixels
desk_lister=
open_drawer() {
    local before
    [[ -n $ix ]] || return 1
    before=$(windows_now)
    xd mousemove "$ix" "$iy" click --repeat 2 --delay 120 1
    drawer_open() { desk_lister=$(new_windows "$before" | head -n 1); [[ -n $desk_lister ]]; }
    wait_until "$(scaled 20)" drawer_open || return 1
    wait_screen "$(scaled 20)" 2
    [[ $(xd getwindowname "$desk_lister") == *dopus-desktop-sizes* ]]
}
drawer_view() {
    local count
    xwd -silent -id "$desk_lister" > "$TEST_WORK/desktop-view.xwd" 2>/dev/null || return 1
    count=$(python3 "$(dirname "${BASH_SOURCE[0]}")/theme.py" count "$TEST_WORK/desktop-view.xwd" |
        awk '$1 == "folder" { print $2 }')
    [[ -n $count ]] || return 1
    if ((count >= 600)); then echo icon; else echo name; fi
}
close_drawer() {
    # WINDOW comes from window_shell, SCREEN stays unused
    # shellcheck disable=SC2034
    local X Y WIDTH HEIGHT SCREEN WINDOW
    windows_now | grep -qx "$desk_lister" || return 0
    eval "$(window_shell "$desk_lister")"
    xd mousemove $((X + 16)) $((Y + 16)) click 1
    drawer_closed() { ! windows_now | grep -qx "$desk_lister"; }
    wait_until "$(scaled 10)" drawer_closed && wait_screen "$(scaled 10)" 1
}
# desktop_view <key...>: Open folders and disks as (Alt+O) on the Desktop
# page of the Environment, the first of the group Desktop, and Use
desktop_view() { gtk_env_page_keys 3 0 alt+o "$@" alt+u && wait_screen "$(scaled 20)" 1; }

r=1 view=
if open_drawer; then
    view=$(drawer_view)
    close_drawer && [[ $view == name ]] && r=0
fi
step "a double-click on a drawer of the desktop opens it as a list of names" $r "(view: ${view:-none})"
r=1 view=
if desktop_view Home Down && open_drawer; then
    view=$(drawer_view)
    close_drawer && [[ $view == icon ]] && r=0
fi
step "Open folders and disks as Icon of the Environment: the drawer opens with icons" $r "(view: ${view:-none})"
# the lister closed with icons: only a saved view stays with the drawer
r=1 view=
if desktop_view Home && open_drawer; then
    view=$(drawer_view)
    close_drawer && [[ $view == name ]] && r=0
fi
step "and as Name again: a list of names" $r "(view: ${view:-none})"

# Icons chosen in that lister (View As of the menu of its title) and
# Settings/Save Layout (the item below Save Environment): the positions of
# DOpus get the drawer, and its next lister opens with icons. The two
# listers of the tests show a drawer of their own meanwhile, which gets
# their places (set before the lister of the drawer opens at the left too).
# The files Save Layout wrote go back as they were
ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
POSITIONS=$(realpath -m "$TEST_WORK/../run/DOpus5/System/position-info")
L=$TEST_WORK/desktop-layout
mkdir -p "$L"
r=1 view='' noted=1
drawer_icons() { [[ $(drawer_view) == icon ]]; }
layout_saved() { [[ $(stat -c %Y "$ENV_FILE" 2>/dev/null) != "$env_time" ]] && grep -qa dopus-desktop-sizes "$POSITIONS"; }
if goto_dir left "$L" && goto_dir right "$L" && open_drawer; then
    eval "$(window_shell "$desk_lister")"
    lister_view_as "$desk_lister $X $Y $WIDTH $HEIGHT" 60
    if wait_until "$(scaled 20)" drawer_icons; then
        rm -f "$TEST_WORK/desktop-environment"
        [[ -f $ENV_FILE ]] && cp -p "$ENV_FILE" "$TEST_WORK/desktop-environment"
        cp -p "$POSITIONS" "$TEST_WORK/desktop-positions"
        env_time=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
        sleep 1.1
        screen_menu 158 196 281
        wait_until "$(scaled 20)" layout_saved && noted=0
        wait_screen "$(scaled 20)" 2
        if close_drawer && open_drawer; then
            view=$(drawer_view)
            [[ $view == icon ]] && r=0
        fi
        if [[ -f $TEST_WORK/desktop-environment ]]; then
            cp -p "$TEST_WORK/desktop-environment" "$ENV_FILE"
        else
            rm -f "$ENV_FILE"
        fi
        cp -p "$TEST_WORK/desktop-positions" "$POSITIONS"
    fi
fi
[[ -n $desk_lister ]] && close_drawer
step "Settings/Save Layout saves the view of each lister for its directory" $noted
step "the drawer then opens with the icons its lister had" $r "(view: ${view:-none})"
r=1; [[ ! -e $G.info ]] && r=0
step "and has no .info beside it" $r
rm -rf "$G"
r=1; wait_until "$(scaled 30)" same && r=0
step "the drawer icon goes when the drawer is deleted" $r

finish gui-desktop
