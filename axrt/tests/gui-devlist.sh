#!/usr/bin/env bash
# gui-devlist.sh: the device list shows what a Linux file manager shows:
# ROOT:, HOME:, the existing XDG user directories and the media mounted under
# /media, /run/media or /mnt, and RAM Disk:, which the runtime puts on a
# directory of the host (run-tests.sh: AXRT_RAM_DIR). Devices and assigns of
# the runtime (EMU:, RAM:, C:, LIBS: ...) add rows.
# Counts the rows of the list in the left lister (XWDLINES: the xwdlines tool).
# In icon mode the volumes show the images of the icon theme of the desktop.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

devlist_before=$(lister_ids)
dopus_cmd "+DeviceList"
read -r -a g <<< "$(lister_window left)" || true
shot=$TEST_WORK/devlist.xwd
want=$(places_count)
# Count text below the toolbar, beyond the icon gutter. Two solid drive
# icons on consecutive rows would otherwise be counted as one line.
devlist_rows() {
    xwd -root -silent > "$shot" &&
        rows=$("$XWDLINES" "$shot" $((g[1] + ROW_STEP + 13)) $((g[2] + 75)) 100 $((g[4] - 140)) 2>&1) &&
        [[ $rows == "$want" ]]
}
# DOpus may show the list only after the lister finished a reread; extra
# rows of the runtime stay, so the count never matches then
rows='?'
[[ ${#g[@]} == 5 ]] && wait_until "$(scaled 30)" devlist_rows
step "device list: only the Linux file system and places ($rows rows, expected $want)" \
    "$([[ ${#g[@]} == 5 && $rows == "$want" ]] && echo 0 || echo 1)"

r=1
if [[ ${#g[@]} == 5 ]] && xwd -id "${g[0]}" -silent > "$shot"; then
    drive_pixels=$(python3 "$THEME_PY" count "$shot" | awk '$1 == "drive-harddisk" {print $2}')
    (( drive_pixels >= 2 * ROW_STEP * ROW_STEP )) && r=0
fi
step "the text device list shows system icons for the drives" $r "${drive_pixels:-0} themed pixels"

# DeviceList FULL: each place shows its directory of the Linux file system,
# the type of the file system and the device on its own row
# (Program/function_devicelist.c): as many rows as the plain list
dopus_cmd "+DeviceList FULL"
rows='?'
[[ ${#g[@]} == 5 ]] && wait_until "$(scaled 30)" devlist_rows
r=1; alive && [[ $rows == "$want" ]] && r=0
step "device list FULL: one row per place ($rows rows, expected $want)" $r
dopus_cmd "+DeviceList"

# The device list in icon mode (the popup menu of the lister title: View As,
# Icon): the places (non-binding assigns, Program/linux_places.c) are
# drawers there; taken for disks, they were looked up by a name they do not
# have, and DOpus stopped. Back to names afterwards (View As, Name)
view_as() { # <offset of the item from the click, downwards>
    local px=$((g[1] + 100)) py=$((g[2] + 10))
    # DeviceList FULL opened listers of its own, wherever new listers go
    # (after the Execute Command dialog of GTK over this lister's title):
    # this lister first
    xd windowraise "${g[0]}"; pause 0.5
    xd mousemove "$px" "$py" click 1; pause 1
    xd mousedown 3; sleep 0.5
    xd mousemove $((px + 40)) $((py + 44)); sleep 1
    xd mousemove $((px + 160)) $((py + 44)); sleep 0.8
    xd mousemove $((px + 160)) $((py + $1)); sleep 0.8
    xd mouseup 3
}
r=1; hd=1; user_home=1
if [[ ${#g[@]} == 5 ]]; then
    # the volumes there show drive-harddisk of the icon theme, as on the
    # desktop (tests/theme.py): ROOT and RAM Disk add at least one icon
    disks=$(theme_pixels drive-harddisk)
    home_before=$(theme_pixels user-home)
    view_as 60
    wait_screen "$(scaled 20)" 2
    pause 3
    alive && r=0
    n=$(theme_pixels drive-harddisk)
    [[ ${n:-0} -ge $((${disks:-0} + 48 * 48)) ]] && hd=0
    home_after=$(theme_pixels user-home)
    [[ ${home_after:-0} -ge $((${home_before:-0} + 48 * 24)) ]] && user_home=0
    view_as 44
    wait_screen "$(scaled 20)" 2
fi
step "the device list in icon mode" $r
step "the volumes in the device list in icon mode show drive-harddisk of the icon theme" $hd \
    "(${disks:-?} pixels before, ${n:-?} in icon mode)"
step "HOME in the device list shows the theme's user-home icon" $user_home

# The listers DeviceList opened go again: the next tests find the left lister
# by its place on the screen
close_new_listers "$devlist_before"
same_listers() { [[ $(lister_ids) == "$devlist_before" ]]; }
r=1; wait_until "$(scaled 20)" same_listers && r=0
step "the listers of the device list close" $r

finish gui-devlist
