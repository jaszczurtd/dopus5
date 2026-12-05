#!/usr/bin/env bash
# gui-ramdisk.sh: RAM Disk: is a directory of the host that Linux programs
# share (run-tests.sh: AXRT_RAM_DIR). A file copied from a lister to RAM
# Disk: lands in that directory, a file a Linux program writes there shows in
# a lister of RAM Disk:, and a double-click opens each of them with xdg-open
# on its host path, in its drawer (run-tests.sh records xdg-open in
# $TEST_WORK/xdg-open.log as "<working directory>|<arguments>"). At the
# end the listers leave the drawer of the test in RAM Disk: and it goes.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
: "${AXRT_RAM_DIR:?AXRT_RAM_DIR is not set}"
M=$TEST_WORK/ramdisk
R=$AXRT_RAM_DIR/s12
OPENED=$TEST_WORK/xdg-open.log

rm -rf "$M" "$R"
mkdir -p "$M" "$R"
echo "a note for the RAM Disk" > "$M/r-note.txt"


setpath right "RAM Disk:s12/" && setpath left "$(aros_path "$M")/"
wait_until "$(scaled 30)" showing left ramdisk
wait_screen "$(scaled 20)" 1
click "$BUTTON_ALL"
pause 1
click "$BUTTON_COPY"
copied() { cmp -s "$M/r-note.txt" "$R/r-note.txt"; }
r=1; wait_until "$(scaled 30)" copied && r=0
step "a file copied to RAM Disk: is in the host directory" $r "$(ls "$R" 2>/dev/null | tr '\n' ' ')"

# rows: l-linux.txt (written by Linux), r-note.txt (the copy)
echo "written by a Linux program" > "$R/l-linux.txt"
setpath left "RAM Disk:s12/"
wait_until "$(scaled 30)" showing left s12
wait_screen "$(scaled 20)" 1
for y in "$ROW1" "$ROW2"; do
    xd mousemove "$LIST_X" "$y" click --repeat 2 --delay 120 1
    pause 1.5
done
opened() { grep -qxF "$R|$R/$1" "$OPENED"; }
r=1; wait_until "$(scaled 10)" opened l-linux.txt && r=0
step "a file a Linux program wrote to RAM Disk: shows and opens" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"
r=1; wait_until "$(scaled 10)" opened r-note.txt && r=0
step "the copy opens with xdg-open on its host path" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"

# away from s12 before it goes: RAM Disk: keeps only what the later parts
# expect (the fonts part counts the rows of its own files there)
setpath right "RAM Disk:" && setpath left "RAM Disk:"
wait_screen "$(scaled 10)" 1
rm -rf "$R" "$M"

finish gui-ramdisk
