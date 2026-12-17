#!/usr/bin/env bash
# gui-devlist.sh: the device list shows what a Linux file manager shows:
# ROOT:, HOME:, the existing XDG user directories and the media mounted under
# /media, /run/media or /mnt, and RAM Disk:, which the runtime puts on a
# directory of the host (run-tests.sh: AXRT_RAM_DIR). Devices and assigns of
# the runtime (EMU:, RAM:, C:, LIBS: ...) add rows.
# Counts the rows of the list in the left lister (XWDLINES: the xwdlines tool).
# A volume has the drive icon of the icon theme before its name, an assign
# the theme folder with the theme's link emblem over its bottom right corner.
# A volume shows how full it is, the free space, the space in use and its
# capacity.
# In icon mode the volumes show the images of the icon theme of the desktop.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

devlist_before=$(lister_ids)
dopus_cmd "+DeviceList"
read -r -a g <<< "$(lister_window left)" || true
shot=$TEST_WORK/devlist.xwd
want=$(places_count)
# Count text below the toolbar, beyond the icon gutter. Two solid drive
# icons on consecutive rows would otherwise be counted as one line. A band
# of one or two pixel rows is the line above the list (pen 0, which a lister
# background of pen 0 hid), not a row.
devlist_rows() { # <window> <height>
    xwd -id "$1" -silent > "$shot" || return 1
    bands=$("$XWDLINES" "$shot" $((ROW_STEP + 13)) 75 100 $(($2 - 140)) pos | awk '$2 - $1 > 1') || return 1
    rows=$(awk 'NF { n++ } END { print n+0 }' <<< "$bands")
    [[ $rows == "$want" ]]
}

# On the test display ROOT and RAM Disk are the two volumes, followed by
# HOME and the other assigns. The solid fixture icons locate the left edge;
# each assign shows the folder colour and the emblem colour, which together
# fill its icon, the emblem below and right of the folder's rest.
# In Topaz 8 a single space within a name is shorter than the three spaces
# between fields. The first letter of each field may have a small bearing.
devlist_columns() { # <width> <plain|full>
    local width=$1 mode=$2 top bottom index=0 icon_x edge start name type fields drive_name drive_type
    local counts folder_x folder_y emblem_x emblem_y assigns=$((want - 2)) name_end
    volume_ends=()
    counts=$(python3 "$THEME_PY" count "$shot")
    read -r drive_pixels icon_x < <(awk '$1 == "drive-harddisk" {print $2,$3}' <<< "$counts")
    read -r folder_pixels folder_x folder_y < <(awk '$1 == "folder" {print $2,$3,$4}' <<< "$counts")
    read -r emblem_pixels emblem_x emblem_y < <(awk '$1 == "emblem-symbolic-link" {print $2,$3,$4}' <<< "$counts")
    (( drive_pixels == 2 * ROW_STEP * ROW_STEP )) || return 1
    (( assigns > 0 && folder_pixels > 0 && emblem_pixels > 0 )) || return 1
    (( folder_pixels + emblem_pixels == assigns * ROW_STEP * ROW_STEP && emblem_pixels % assigns == 0 )) || return 1
    (( folder_x >= icon_x - 2 && folder_x <= icon_x && emblem_x > folder_x && emblem_y > folder_y )) || return 1
    edge=$((icon_x - (ROW_STEP - 1) / 2 - 1))
    start=$((edge + 1 + ROW_STEP))
    while read -r top bottom; do
        read -r name type fields name_end < <("$XWDLINES" "$shot" "$start" "$top" "$((width - start - 24))" \
            "$((bottom - top + 1))" all cols | awk '
                NR == 1 { name=$1; fields=1 }
                NR > 1 && $1-last > 16 { if (++fields == 2) type=$1 }
                fields == 1 { name_end=$2 }
                { last=$2 }
                END { if (fields >= 2) print name,type,fields,name_end }') || return 1
        ((name >= start)) || return 1
        ((index < 2)) || [[ $mode == plain && $fields == 2 || $mode == full && $fields -ge 3 ]] || return 1
        if ((index == 0)); then drive_name=$name drive_type=$type; fi
        ((index < 2)) && volume_ends+=("$name_end")
        ((name >= drive_name - 3 && name <= drive_name + 3)) || return 1
        ((type >= drive_type - 3 && type <= drive_type + 3)) || return 1
        ((++index))
    done <<< "$bands"
    ((index == want && index > 2))
}
# DOpus may show the list only after the lister finished a reread; extra
# rows of the runtime stay, so the count never matches then
rows='?'
[[ ${#g[@]} == 5 ]] && wait_until "$(scaled 30)" devlist_rows "${g[0]}" "${g[4]}"
step "device list: only the Linux file system and places ($rows rows, expected $want)" \
    "$([[ ${#g[@]} == 5 && $rows == "$want" ]] && echo 0 || echo 1)"

r=1
[[ $rows == "$want" ]] && devlist_columns "${g[3]}" plain && r=0
step "drives and assigns have theme icons, their names line up after them and the type column aligns" $r \
    "(${drive_pixels:-0} drive, ${folder_pixels:-0} folder, ${emblem_pixels:-0} emblem pixels)"
# The volume of / reads ROOT (/): in Topaz 8 as long as RAM Disk, the other
# volume (ROOT alone ends four letters earlier)
r=1
[[ ${#volume_ends[@]} == 2 ]] && ((volume_ends[1] - volume_ends[0] <= 4 && volume_ends[0] - volume_ends[1] <= 4)) && r=0
step "the volume of / is ROOT (/) in the device list, as long as RAM Disk" $r "(names end at ${volume_ends[*]:-none})"

# The volumes show their capacity after the space in use, as PrintDir prints
# the rows of the list: "ROOT (/) 40% full, 12G free, 8G in use, 20G total [ext4]".
# PrintDir takes the device list while its lister is active, so it goes
# through remote_cmd: the screen menu of dopus_cmd leaves no lister active
: > "$TEST_WORK/lp.out"
devlist_listed() { [[ -s $TEST_WORK/lp.out ]]; }
activate_lister left && remote_cmd PrintDir && wait_until "$(scaled 10)" devlist_listed
root_row=$(grep -m 1 '^ROOT' "$TEST_WORK/lp.out" | tr -s ' ')
r=1; [[ $root_row =~ \ in\ use,\ [0-9][^\ ]*\ total\ \[ ]] && r=0
step "a volume in the device list shows its capacity after the space in use" $r \
    "(${root_row:-no ROOT row in: $(head -c 400 "$TEST_WORK/lp.out" | tr -s ' \n' ' |')})"

# DeviceList FULL: each place shows its directory of the Linux file system,
# the type of the file system and the device on its own row
# (Program/function_devicelist.c): as many rows as the plain list
before_full=$(windows_now)
dopus_cmd "+DeviceList FULL NEW"
full_window_ready() {
    local id WINDOW X Y WIDTH HEIGHT
    id=$(new_windows "$before_full" | head -n 1)
    [[ -n $id ]] || return 1
    eval "$(window_shell "$id")"
    ((WIDTH > 200 && HEIGHT > 140)) || return 1
    full_width=$WIDTH
    devlist_rows "$id" "$HEIGHT"
}
rows='?'
wait_until "$(scaled 30)" full_window_ready
r=1; alive && [[ $rows == "$want" ]] && r=0
step "device list FULL: one row per place ($rows rows, expected $want)" $r
r=1
[[ $rows == "$want" ]] && devlist_columns "$full_width" full && r=0
step "FULL keeps the icons and shows the paths of the assigns after the aligned type column" $r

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
