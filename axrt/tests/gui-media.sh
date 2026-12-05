#!/usr/bin/env bash
# gui-media.sh: a medium mounted under /mnt appears on the desktop, as on the
# desktop of a Linux session (Program/linux_places.c). The hidden list of the
# Desktop page of the Environment editor lists it: selected there, the medium
# goes from the desktop, and comes back when taken off the list; a right-click
# with Shift on its selected icon hides it as well; Eject hands it to gio
# mount -e. DOpus keeps no directory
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
# its icon: drive-removable-media of the icon theme (tests/theme.py; the
# test medium is a tmpfs, no block device, so a removable one)
n=$(theme_pixels drive-removable-media)
r=1; [[ ${n:-0} -ge $((48 * 48 / 2)) ]] && r=0
step "the medium shows drive-removable-media of the icon theme" $r "(${n:-0} pixels)"
screen_part 0 0 205 75 > "$TEST_WORK/media-shown.pnm"
shown=$(md5sum < "$TEST_WORK/media-shown.pnm")

# hidden_row: Settings/Environment..., the Desktop page (fourth in the page
# list), a click on the first row of the hidden list (the list is sorted:
# DOpusTestMedia: comes before EMU: and RAM:), then Save
hidden_row() {
    open_env_editor || return 1
    env_click 33 $((42 + 16 * 3)); pause 1.5
    env_click 250 87; pause 0.5
    env_click 49 "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor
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

# Information on a Linux mount must use the mount, even though its assign
# resolves to a directory of ROOT: in AxRT.
r=1; volume_icon=1
medium_root="/proc/$DOPUS_PID/root$MEDIUM"
if [[ -n $mx ]]; then
    mkdir -p "$medium_root/Disk" && printf 'keep\n' > "$medium_root/Disk/keep"
    xd mousemove "$mx" "$my" click 1; pause 1
    screen_menu_on_selection 118 140 84
    medium_info() { named_dialog "^Information: ${MEDIUM##*/}:?$"; }
    if wait_until "$(scaled 10)" medium_info && focus_gtk_window "$(medium_info)"; then
        fields=()
        for _ in {1..5}; do
            xd key ctrl+a ctrl+c; pause 0.3
            fields+=("$(timeout 3 "$CLIPBOARD_PEER" read)")
            xd key Tab; pause 0.3
        done
        [[ " ${fields[*]} " == *" $MEDIUM "* && " ${fields[*]} " == *" tmpfs "* ]] && r=0
        xd key alt+e
        disk_editor() { named_window "DOpusTestMedia: [(]Volume[)]"; }
        if wait_until "$(scaled 12)" disk_editor; then
            read -r -a editor <<< "$(disk_editor)"
            xd mousemove --window "${editor[0]}" 40 "$((editor[4] - 12))" click 1
            if wait_until "$(scaled 8)" test -s "$medium_root/Disk.info" &&
                [[ $(cat "$medium_root/Disk/keep") == keep ]]; then
                volume_icon=0
            fi
            if disk_editor > /dev/null; then
                xd mousemove --window "${editor[0]}" 16 16 click 1
            fi
        fi
        pause 1
    fi
fi
step "Icons/Information shows the selected medium's Linux path and file system" $r
step "Edit icon saves the volume to Disk.info alongside a drawer named Disk" $volume_icon

# Icons/Eject on its selected icon: the desktop's eject, gio mount -e on its
# directory (Program/linux_launch.c; the gio of run-tests.sh only records)
: > "$TEST_WORK/gio.log"
ejected() { grep -qF "|mount -e $MEDIUM" "$TEST_WORK/gio.log" 2>/dev/null; }
r=1
if [[ -n $mx ]]; then
    xd mousemove "$mx" "$my" click 1; pause 1
    screen_menu_on_selection 118 140 360
    wait_until "$(scaled 10)" ejected && r=0
fi
step "Eject on the selected icon of the medium hands it to gio mount -e" $r "($(tail -n 1 "$TEST_WORK/gio.log" 2>/dev/null))"
pause 1

r=1; python3 "$MOUNTNS" "$DOPUS_PID" umount "$MEDIUM" /mnt && wait_until "$(scaled 30)" is "$empty" && r=0
step "unmounted, the medium goes from the desktop" $r

# no medium left for the next tests after a failure
for d in "$MEDIUM" /mnt; do
    grep -q "^dopus-test $d " "/proc/$DOPUS_PID/mounts" 2>/dev/null && python3 "$MOUNTNS" "$DOPUS_PID" umount "$d"
done

finish gui-media
