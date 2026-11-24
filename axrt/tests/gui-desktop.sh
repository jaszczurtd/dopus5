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
strip() { xwd -root -silent 2>/dev/null | xwdtopnm 2>/dev/null | pnmcut -left 60 -top 0 -width 640 -height 48 2>/dev/null | md5sum; }

rm -f "$F"
wait_screen "$(scaled 20)" 1
empty=$(strip)
echo "a file on the desktop" > "$F"
changed() { [[ $(strip) != "$empty" ]]; }
r=1; wait_until "$(scaled 30)" changed && r=0
step "a file copied into the desktop directory appears on the desktop" $r
pause 2

rm -f "$F"
same() { [[ $(strip) == "$empty" ]]; }
r=1; wait_until "$(scaled 30)" same && r=0
step "the icon goes when the file is deleted" $r

finish gui-desktop
