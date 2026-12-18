#!/usr/bin/env bash
# gui-media.sh: a medium mounted under /mnt appears on the desktop, as on the
# desktop of a Linux session (Program/linux_places.c). Hidden disks and media
# of the Environment editor lists it: selected there, the medium goes from
# the desktop, and comes back when taken off the list; a right-click with
# Shift on its selected icon hides it as well. Information shows its Linux
# path; its Edit icon... edits the icon in GTK with the image the desktop
# shows and saves Disk.info. Eject hands it to gio mount -e. DOpus keeps no
# directory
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

# hidden_row: Settings/Environment..., Hidden disks and media (the second
# tab of Devices and Places), a click on its first row (the list is sorted:
# DOpusTestMedia: comes before EMU: and RAM:), then Save
hidden_row() {
    gtk_env_page 4 1 || return 1
    gtk_env_first_row
    xd key alt+s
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
r=1; volume_icon=1; image=1; no_label=1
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
        # Edit icon...: the icon in GTK, with the image of the desktop (the
        # pixels of drive-removable-media in the window of the editor); Icon
        # label off (Alt+L) and Save write Disk.info, with no label
        # (ICONF_NO_LABEL, bit 27 of do_Gadget.UserData at offset 44)
        xd key alt+e
        icon_editor() { named_dialog "^Icon: ${MEDIUM##*/}:?$"; }
        no_icon_editor() { [[ -z $(icon_editor) ]]; }
        if wait_until "$(scaled 12)" icon_editor && pause 1 && focus_gtk_window "$(icon_editor)"; then
            editor_pixels=$(xwd -silent -id "$(icon_editor)" > "$TEST_WORK/icon-editor.xwd" &&
                python3 "$THEME_PY" count "$TEST_WORK/icon-editor.xwd" |
                awk '$1 == "drive-removable-media" { print $2 }')
            ((${editor_pixels:-0} >= 48 * 48 / 2)) && image=0
            xd key alt+l; pause 0.3
            xd key alt+s
            if wait_until "$(scaled 8)" test -s "$medium_root/Disk.info" &&
                [[ $(cat "$medium_root/Disk/keep") == keep ]]; then
                volume_icon=0
                user_data=$(od -An -tu4 --endian=big -j44 -N4 "$medium_root/Disk.info" | tr -d ' ')
                ((${user_data:-0} >> 27 & 1)) && no_label=0
            fi
            wait_until "$(scaled 8)" no_icon_editor || volume_icon=1
        fi
        pause 1
    fi
fi
step "Icons/Information shows the selected medium's Linux path and file system" $r
step "Edit icon shows the icon in GTK with the image of the desktop" $image \
    "(${editor_pixels:-no} pixels of drive-removable-media in the editor)"
step "Edit icon saves the volume to Disk.info alongside a drawer named Disk" $volume_icon
step "Icon label off in the icon editor goes into Disk.info" $no_label "(UserData ${user_data:-?})"
# Hidden and shown again, the desktop reads that Disk.info: the same image
r=1; n2=
if ((volume_icon == 0)) && hidden_row && wait_until "$(scaled 20)" is "$empty" && pause 1 &&
    hidden_row && wait_until "$(scaled 20)" isnt "$empty"; then
    pause 2
    n2=$(theme_pixels drive-removable-media)
    [[ ${n2:-0} -ge $((48 * 48 / 2)) ]] && r=0
fi
step "shown again with its Disk.info, the medium keeps the image of the desktop" $r "(${n2:-0} pixels)"
pause 1

# The menu of the medium's icon (Program/backdrop_popup.c) has Information...
# (with the pie of the disk) and no Disk Information...: right under Format
# Disk... comes Eject Disk, where the old menu had Disk Information...
# Released on that row, the menu hands the medium to gio mount -e
: > "$TEST_WORK/gio.log"
ejected() { grep -qF "|mount -e $MEDIUM" "$TEST_WORK/gio.log" 2>/dev/null; }
r=1
if [[ -n $mx ]]; then
    before_popup=$(windows_now)
    xd mousemove "$mx" "$my"; pause 0.3; xd mousedown 3
    disk_popup() { new_windows "$before_popup" | head -n 1 | grep .; }
    if wait_until "$(scaled 5)" disk_popup && pause 1; then
        eval "$(window_shell "$(disk_popup)")"
        xd mousemove $((X + WIDTH / 2)) $((Y + 134)); pause 0.5
    fi
    xd mouseup 3
    wait_until "$(scaled 10)" ejected && r=0
fi
step "the menu of the medium's icon has Eject right under Format (no Disk Information)" $r \
    "($(tail -n 1 "$TEST_WORK/gio.log" 2>/dev/null))"
pause 1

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
