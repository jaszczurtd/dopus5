#!/usr/bin/env bash
# gui-desktop.sh: the desktop of DOpus shows the XDG desktop directory of the
# session ($HOME/Desktop in the test environment; run-tests.sh creates it), as
# the desktop of a Linux session does: a file copied there by another
# program appears as an icon, and goes when the file is deleted. Compares the
# strip of the screen above the listers, where new desktop icons go. Delete
# on a selected icon asks in a dialog of the desktop. GetSizes on a drawer
# selected there runs without a source lister.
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
mkdir -p "$G"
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
rm -rf "$G"
r=1; wait_until "$(scaled 30)" same && r=0
step "the drawer icon goes when the drawer is deleted" $r

finish gui-desktop
