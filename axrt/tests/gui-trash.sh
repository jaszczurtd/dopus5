#!/usr/bin/env bash
# gui-trash.sh: Delete moves files and drawers into the Trash of the desktop
# (Program/linux_trash.c, freedesktop.org Trash specification 1.0). A name
# with Polish letters and spaces gets a .trashinfo with its Path
# percent-encoded and the DeletionDate of today, and gio puts the file back
# where it was. Delete QUIET moves a drawer without a question. RAM Disk:
# has no trash: its files go for good. With the option of the Delete page
# of the Environment editor off (Move deleted files to the Trash, Files
# group), Delete deletes for good; on again, into the Trash. The place Trash
# of the device list shows the files in the Trash. While the file
# system has less than 20% free, the thread of the Trash may empty it at
# once: the checks of the Trash then only see the files go. After
# gui-checksum.sh.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
T=$TEST_WORK/trash
NAME='zażółć gęślą.txt'
rm -rf "$T"; mkdir -p "$T/drawer/inner"
echo first > "$T/$NAME"
echo inner > "$T/drawer/inner/file.txt"
echo plain > "$T/plain.txt"
echo second > "$T/second.txt"
trash_keeps || echo "SKIP the contents of the Trash: less than 21% free on $HOME"

r=1; goto_dir left "$T" && r=0
step "the lister shows the drawer" $r
wait_screen "$(scaled 20)" 2

# rows: drawer, plain.txt, second.txt, the Polish name
click "$BUTTON_NONE"; pause 0.5
click_row $((ROW1 + 3 * ROW_STEP))
click "$BUTTON_DELETE"
r=1; answer_dialog p && wait_until "$(scaled 20)" trashed "$T/$NAME" && r=0
step "Delete and Proceed move a file into the Trash" $r

encoded=$(python3 -c 'import os, sys, urllib.parse; print(urllib.parse.quote(sys.argv[1]))' "$(realpath "$T")/$NAME")
info=$(grep -lxF "Path=$encoded" "$TRASH"/info/*.trashinfo 2>/dev/null | head -n 1)
r=1
if ! trash_keeps; then
    r=0
elif [[ -n $info && $(sed -n 1p "$info") == "[Trash Info]" && $(wc -l < "$info") == 3 ]] &&
    grep -qx "DeletionDate=$(date +%Y-%m-%d)T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]" "$info"; then
    r=0
fi
step "its .trashinfo: the Path percent-encoded, the DeletionDate of today" $r "(${info:-no .trashinfo})"

# gio of GLib (GVfs through the bus of the test) lists the item with its
# place and puts it back there
if trash_keeps && gio trash --help 2>&1 | grep -q -- '--restore'; then
    uri=$(timeout 20 gio trash --list 2>/dev/null | awk -F'\t' -v p="$(realpath "$T")/$NAME" '$2 == p { print $1; exit }')
    r=1
    [[ -n $uri ]] && timeout 20 gio trash --restore "$uri" 2>/dev/null &&
        [[ $(cat "$T/$NAME" 2>/dev/null) == first ]] && ! in_trash "$T/$NAME" && r=0
    step "gio lists the item at its place and restores it" $r "(${uri:-not listed})"
else
    echo "SKIP gio trash --restore: no gio with --restore, or a full disk"
fi

# Delete QUIET: the drawer whole, no question
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
dopus_cmd "+Delete QUIET"
r=1; wait_until "$(scaled 20)" trashed "$T/drawer" && no_dialog && r=0
step "Delete QUIET moves a drawer into the Trash without a question" $r

# RAM Disk: has no host path, so no trash: its files go for good
echo ram > "$AXRT_RAM_DIR/trash-ram.txt"
dopus_cmd "+Delete RAM:trash-ram.txt QUIET"
r=1
wait_until "$(scaled 20)" test ! -e "$AXRT_RAM_DIR/trash-ram.txt" && ! in_trash "$AXRT_RAM_DIR/trash-ram.txt" && r=0
step "a file of RAM Disk: goes for good" $r

# The option on the Delete page (the second tab of the sixth group, Files)
trash_option() {
    gtk_env_open || return 1
    for _ in 1 2 3 4 5; do xd key Down; pause 0.3; done
    pause 1
    gtk_env_tab 1
    xd key alt+t; pause 0.5
    xd key alt+u
    wait_until "$(scaled 20)" no_env_editor
}
# delete_row <row>: Delete of that row, Proceed and, for a delete for good,
# the question for the file
delete_row() {
    click "$BUTTON_NONE"; pause 0.5
    click_row "$1"
    click "$BUTTON_DELETE"
    answer_dialog p || return 1
    if wait_until "$(scaled 5)" new_dialog; then
        answer_dialog d
    fi
    return 0
}
r=1
trash_option && delete_row "$ROW1" && wait_until "$(scaled 20)" test ! -e "$T/plain.txt" &&
    ! in_trash "$T/plain.txt" && r=0
step "Move deleted files to the Trash off and Use: Delete deletes for good" $r

r=1
trash_option && delete_row "$ROW1" && wait_until "$(scaled 20)" trashed "$T/second.txt" && r=0
step "and on again: into the Trash" $r

# The device list has the place Trash: the files in the Trash
r=0
if trash_keeps; then
    r=1
    activate_lister left
    dopus_cmd "+DeviceList"
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "files"; then
        : > "$TEST_WORK/lp.out"
        activate_lister left
        dopus_cmd "+PrintDir"
        wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out" && grep -q 'second\.txt' "$TEST_WORK/lp.out" && r=0
    fi
fi
step "the place Trash of the device list shows the files in the Trash" $r
goto_dir left "$T"

finish gui-trash
