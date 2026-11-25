#!/usr/bin/env bash
# gui-desktop.sh: the desktop of DOpus shows the XDG desktop directory of the
# session ($HOME/Desktop in the test environment; run-tests.sh creates it), as
# the desktop of a Linux session does: a file copied there by another
# program appears as an icon, and goes when the file is deleted. Compares the
# strip of the screen above the listers, where new desktop icons go.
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
req=$(requester_window)
step "a double-click on the desktop icon of a plain text file opens it with xdg-open" $r "(icon at ${ix:-?},${iy:-?}${req:+, requester open})"
if [[ -n $req ]]; then
    read -r _ rx ry rw rh <<< "$req"
    xd mousemove $((rx + rw / 2)) $((ry + rh - 14)) click 1; pause 1
fi

rm -f "$F"
r=1; wait_until "$(scaled 30)" same && r=0
step "the icon goes when the file is deleted" $r

finish gui-desktop
