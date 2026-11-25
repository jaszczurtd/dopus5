#!/usr/bin/env bash
# gui-media.sh: a medium mounted under /mnt appears on the desktop, as on the
# desktop of a Linux session (Program/linux_places.c). The hidden list of the
# Desktop page of the Environment editor lists it: selected there, the medium
# goes from the desktop, and comes back when taken off the list; a right-click
# with Shift on its selected icon hides it as well. DOpus keeps no directory
# of the medium open: it unmounts while DOpus runs. DOpus runs in a mount
# namespace of its own (run-tests.sh), where tests/mountns.py mounts a tmpfs
# as the medium. Compares the strip of the screen with the disk icons, top
# left.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
MOUNTNS=$(dirname "${BASH_SOURCE[0]}")/mountns.py
MEDIUM=/mnt/DOpusTestMedia

strip() { screen_part 0 0 205 75 | md5sum; }
is() { [[ $(strip) == "$1" ]]; }
isnt() { [[ $(strip) != "$1" ]]; }

wait_screen "$(scaled 20)" 1
screen_part 0 0 205 75 > "$TEST_WORK/media-empty.pnm"
empty=$(md5sum < "$TEST_WORK/media-empty.pnm")
r=1; python3 "$MOUNTNS" "$DOPUS_PID" mount /mnt "$MEDIUM" && wait_until "$(scaled 30)" isnt "$empty" && r=0
step "a medium mounted under /mnt appears on the desktop" $r
pause 2
screen_part 0 0 205 75 > "$TEST_WORK/media-shown.pnm"
shown=$(md5sum < "$TEST_WORK/media-shown.pnm")

# hidden_row: Settings/Environment..., the Desktop page (fourth in the page
# list), a click on the first row of the hidden list (the list is sorted:
# DOpusTestMedia: comes before EMU: and RAM:), then Save
editor() { xd search --onlyvisible --name '^Environment$' 2>/dev/null | head -n 1; }
no_editor() { [[ -z $(editor) ]]; }
hidden_row() {
    xd mousemove 150 700 click 1; pause 0.4
    xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 158 16; sleep 0.3
    xd mousemove 186 128; sleep 0.3; xd mouseup 3
    wait_until "$(scaled 20)" editor || return 1
    pause 2
    eval "$(xd getwindowgeometry --shell "$(editor)" 2>/dev/null)"
    xd mousemove $((X + 33)) $((Y + 42 + 16 * 3)) click 1; pause 1.5
    xd mousemove $((X + 250)) $((Y + 87)) click 1; pause 0.5
    xd mousemove $((X + 49)) $((Y + 305)) click 1
    wait_until "$(scaled 20)" no_editor
}

# ROOT and RAM Disk stay: the strip is again the one before the mount
r=1; hidden_row && wait_until "$(scaled 20)" is "$empty" && r=0
step "the medium selected in the hidden list of the Desktop page goes from the desktop" $r
pause 1
r=1; hidden_row && wait_until "$(scaled 20)" is "$shown" && r=0
step "taken off the hidden list, the medium comes back" $r
pause 1

# Its icon selected, a right-click with Shift adds it to the hidden list
# (Program/backdrop_popup.c); the editor takes it off again
read -r mx my <<< "$(changed_centre "$TEST_WORK/media-empty.pnm" "$TEST_WORK/media-shown.pnm")"
r=1
if [[ -n $mx ]]; then
    xd mousemove "$mx" "$my" click 1; pause 1
    xd keydown shift; sleep 0.3; xd click 3; sleep 0.3; xd keyup shift
    wait_until "$(scaled 20)" is "$empty" && r=0
fi
step "a right-click with Shift on the selected icon of the medium hides it" $r "(icon at ${mx:-?},${my:-?})"
pause 1
r=1; hidden_row && wait_until "$(scaled 20)" is "$shown" && r=0
step "taken off the hidden list in the editor, it comes back" $r
pause 1

r=1; python3 "$MOUNTNS" "$DOPUS_PID" umount "$MEDIUM" /mnt && wait_until "$(scaled 30)" is "$empty" && r=0
step "unmounted, the medium goes from the desktop" $r

# no medium left for the next tests after a failure
for d in "$MEDIUM" /mnt; do
    grep -q "^dopus-test $d " "/proc/$DOPUS_PID/mounts" 2>/dev/null && python3 "$MOUNTNS" "$DOPUS_PID" umount "$d"
done

finish gui-media
