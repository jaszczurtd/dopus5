#!/usr/bin/env bash
# gui-devlist.sh: the device list shows what a Linux file manager shows:
# ROOT:, HOME:, the existing XDG user directories and the media mounted under
# /media, /run/media or /mnt, and RAM Disk:, which the runtime puts on a
# directory of the host (run-tests.sh: AXRT_RAM_DIR). Devices and assigns of
# the runtime (EMU:, RAM:, C:, LIBS: ...) add rows.
# Counts the rows of the list in the left lister (XWDLINES: the xwdlines tool).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

# DOpus takes HOME: and the XDG directories from the user's passwd entry
home=$(getent passwd "$(id -u)" | cut -d: -f6)

expected_rows() {
    local line dir names=()
    names+=(ROOT HOME "RAM Disk")
    if [[ -r $home/.config/user-dirs.dirs ]]; then
        while IFS= read -r line; do
            [[ $line =~ ^XDG_[A-Z_]+_DIR=\"(.+)\" ]] || continue
            dir=${BASH_REMATCH[1]/#\$HOME/$home}
            dir=${dir%/}
            [[ $dir == "$home" || ! -d $dir ]] || names+=("$(basename "$dir")")
        done < "$home/.config/user-dirs.dirs"
    fi
    while read -r _ dir _; do
        [[ $dir =~ ^/(media|run/media|mnt)/ ]] && names+=("$(basename "$(printf '%b' "$dir")")")
    done < /proc/self/mounts
    printf '%s\n' "${names[@]}" | sort -fu | wc -l
}

dopus_cmd "+DeviceList"
read -r -a g <<< "$(lister_window left)" || true
shot=$TEST_WORK/devlist.xwd
want=$(expected_rows)
# the list starts below the toolbar and ends above the path field
devlist_rows() {
    xwd -root -silent > "$shot" &&
        rows=$("$XWDLINES" "$shot" $((g[1] + 6)) $((g[2] + 75)) 100 $((g[4] - 140)) 2>&1) &&
        [[ $rows == "$want" ]]
}
# DOpus may show the list only after the lister finished a reread; extra
# rows of the runtime stay, so the count never matches then
rows='?'
[[ ${#g[@]} == 5 ]] && wait_until "$(scaled 30)" devlist_rows
step "device list: only the Linux file system and places ($rows rows, expected $want)" \
    "$([[ ${#g[@]} == 5 && $rows == "$want" ]] && echo 0 || echo 1)"

# The device list in icon mode (the popup menu of the lister title: View As,
# Icon): the places (non-binding assigns, Program/linux_places.c) are
# drawers there; taken for disks, they were looked up by a name they do not
# have, and DOpus stopped. Back to names afterwards (View As, Name)
view_as() { # <offset of the item from the click, downwards>
    local px=$((g[1] + 100)) py=$((g[2] + 10))
    xd mousemove "$px" "$py" click 1; pause 1
    xd mousedown 3; sleep 0.5
    xd mousemove $((px + 40)) $((py + 44)); sleep 1
    xd mousemove $((px + 160)) $((py + 44)); sleep 0.8
    xd mousemove $((px + 160)) $((py + $1)); sleep 0.8
    xd mouseup 3
}
r=1
if [[ ${#g[@]} == 5 ]]; then
    view_as 60
    wait_screen "$(scaled 20)" 2
    pause 3
    alive && r=0
    view_as 44
    wait_screen "$(scaled 20)" 2
fi
step "the device list in icon mode" $r

finish gui-devlist
