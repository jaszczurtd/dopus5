#!/usr/bin/env bash
# gui-trash.sh: Delete moves files and drawers into the Trash of the desktop
# (Program/linux_trash.c, freedesktop.org Trash specification 1.0). A name
# with Polish letters and spaces gets a .trashinfo with its Path
# percent-encoded and the DeletionDate of today, and gio puts the file back
# where it was. Delete QUIET moves a drawer without a question. RAM Disk:
# has no trash: its files go for good. With the option of the Delete page
# of the Environment editor off (Move deleted files to the Trash, Files
# group), Delete deletes for good; on again, into the Trash. The place Trash
# of the device list shows the files in the Trash. The Trash of the desktop
# is an icon with the full or empty image of the icon theme that opens the
# trash that holds items (from a list when more than one does), takes
# dropped files and empties each trash; items older than the
# age of the Environment go. While the file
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

# The Trash of the desktop (Program/backdrop_devices.c): an icon next to the
# disks with the image of the icon theme (tests/theme.py): user-trash-full
# while a trash of the user holds files (looked at every 2 s), user-trash
# when empty. A double-click opens the trash in a lister. Items as old as
# the age of the Delete page of the Environment (Remove files from the Trash
# after, 30 days at first) or older go, also those of other programs, when
# the age changes and every five minutes. Files dropped on the icon from a
# lister go into the Trash, as with Delete; Empty Trash of its menu asks
# and empties each trash of the user.
# plant <name> <days>: an item of another program, deleted that long ago
plant() {
    mkdir -p "$TRASH/files" "$TRASH/info"
    echo "$1" > "$TRASH/files/$1"
    printf '[Trash Info]\nPath=/planted/%s\nDeletionDate=%s\n' "$1" \
        "$(date -d "-$2 days" +%Y-%m-%dT%H:%M:%S)" > "$TRASH/info/$1.trashinfo"
}
planted() { [[ -e $TRASH/files/$1 && -e $TRASH/info/$1.trashinfo ]]; }
gone() { [[ ! -e $TRASH/files/$1 && ! -e $TRASH/info/$1.trashinfo ]]; }
trash_image() { (($(theme_pixels "$1") >= 48 * 48 / 2)); }
# trash_age <keys...>: keys on the Delete page (alt+r the option, alt+y the
# days), then Use
trash_age() { gtk_env_page_keys 5 1 "$@" alt+u; }
digits() { local k; for ((k = 0; k < ${#1}; k++)); do printf '%s\n' "${1:k:1}"; done; }
# other_trash: a trash of the user at the top of a mounted block device,
# $topdir/.Trash-<uid> (a directory of the user, not a link); "" for none
other_trash() {
    local dev top rest
    while read -r dev top rest; do
        [[ $dev == /dev/* ]] || continue
        top=$(printf '%b' "$top"); [[ $top == / ]] && top=
        if [[ -d $top/.Trash-$UID && -O $top/.Trash-$UID && ! -L $top/.Trash-$UID ]]; then
            echo "$top/.Trash-$UID"
            return
        fi
    done < /proc/self/mounts
}
empty_trash() { [[ -z $(ls -A "$TRASH/files" 2>/dev/null) && -z $(ls -A "$TRASH/info" 2>/dev/null) ]]; }

if trash_keeps; then
    plant young 1
    r=1; wait_until "$(scaled 10)" trash_image user-trash-full && r=0
    step "the Trash of the desktop shows the full image of the icon theme" $r \
        "($(theme_pixels user-trash-full) pixels of user-trash-full, $(theme_pixels user-trash) of user-trash)"

    read -r tx ty <<< "$(theme_centre user-trash-full)"
    listers_before=$(lister_ids)
    trash_lister() {
        local id
        for id in $(comm -13 <(echo "$listers_before") <(lister_ids)); do
            [[ $(xd getwindowname "$id" 2>/dev/null) == *files ]] && return 0
        done
        return 1
    }
    r=1
    if [[ -n $tx ]]; then
        xd mousemove "$tx" "$ty" click --repeat 2 --delay 120 1
        wait_until "$(scaled 20)" trash_lister && r=0
    fi
    step "a double-click on it opens the trash in a lister" $r "(icon at ${tx:-?},${ty:-?})"
    close_new_listers "$listers_before"
    wait_screen "$(scaled 10)" 1

    # With items in more than one trash a double-click asks which one to
    # open: a list of the dialog helper (the home directory first, the first
    # row chosen), and the lister of the one picked opens. That needs a trash
    # of the user at the top of another mount (made for the test by the
    # administrator, as /.Trash-<uid>); without one, skipped.
    other=$(other_trash)
    if [[ -n $other ]]; then
        mkdir -p "$other/files" "$other/info"; echo x > "$other/files/dopus-trash-list"
        trash_list() { named_dialog '^Open the Trash of which disk'; }
        listers_before=$(lister_ids)
        xd mousemove "$tx" "$ty" click --repeat 2 --delay 120 1
        r=1; wait_until "$(scaled 20)" trash_list && r=0
        step "items in two trashes: a double-click lists the trashes" $r
        # the new lister made the source: PrintDir lists its entries, the
        # item of that trash
        r=1
        if [[ -n $(trash_list) ]]; then
            xd windowfocus "$(trash_list)"; pause 0.5; xd key Down Return
            if wait_until "$(scaled 20)" trash_lister; then
                pause 2
                make_source "$(comm -13 <(echo "$listers_before") <(lister_ids) | head -n 1)"
                : > "$TEST_WORK/lp.out"
                remote_cmd PrintDir
                wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out" && grep -q 'dopus-trash-list' "$TEST_WORK/lp.out" && r=0
            fi
        fi
        step "the trash picked from the list opens in a lister" $r "($other)"
        rm -f "$other/files/dopus-trash-list"
        close_new_listers "$listers_before"
        wait_screen "$(scaled 10)" 1
    else
        echo "SKIP the list of trashes: no trash of the user at the top of another mount"
    fi

    plant old 40
    plant week 10
    mapfile -t keys < <(digits 7)
    r=1
    trash_age alt+y ctrl+a "${keys[@]}" && wait_until "$(scaled 20)" gone old && gone week && planted young && r=0
    step "Remove files from the Trash after 7 days: the older items go, also of other programs" $r

    plant old 40
    r=1; trash_age alt+r && pause 3 && planted old && planted young && r=0
    step "the option off: they stay" $r

    mapfile -t keys < <(digits 30)
    r=1
    trash_age alt+r alt+y ctrl+a "${keys[@]}" && wait_until "$(scaled 20)" gone old && planted young && r=0
    step "on again with 30 days: the item of 40 days goes" $r

    # rows: drop.txt, the Polish name
    echo drop > "$T/drop.txt"
    goto_dir left "$T"
    wait_screen "$(scaled 10)" 1
    r=1
    if [[ -n $tx ]]; then
        drag "$LIST_X" "$ROW1" "$tx" "$ty"
        wait_until "$(scaled 20)" trashed "$T/drop.txt" && no_dialog && r=0
    fi
    step "a file dropped on it from a lister goes into the Trash, no question" $r

    # The menu of the icon: Open, Information (off), Snapshot, Unsnapshot,
    # Empty Trash, then the items of the file types of disks (Get sizes,
    # Find file...); Empty Trash is the fifth line of text, separators are
    # lines of a pixel or two. Its question, then the empty image. The drop
    # left the lister active: a click on the icon makes the desktop the
    # window of the right button
    lines=0
    r=1
    if [[ -n $tx ]]; then
        xd mousemove "$tx" "$ty" click 1; pause 1
        before_popup=$(windows_now)
        trash_popup() { new_windows "$before_popup" | head -n 1 | grep .; }
        xd mousedown 3
        if wait_until "$(scaled 5)" trash_popup && pause 1 &&
            xwd -id "$(trash_popup)" -silent > "$TEST_WORK/trash-menu.xwd"; then
            eval "$(window_shell "$(trash_popup)")"
            texts=()
            while read -r top bottom; do
                ((bottom - top >= 4)) && texts+=("$top $bottom")
            done < <("$XWDLINES" "$TEST_WORK/trash-menu.xwd" 8 4 $((WIDTH / 2 - 8)) $((HEIGHT - 10)) pos)
            lines=${#texts[@]}
            if ((lines >= 5)); then
                read -r top bottom <<< "${texts[4]}"
                xd mousemove --window "$(trash_popup)" 40 $(((top + bottom) / 2)); pause 0.5
            fi
        fi
        xd mouseup 3
        # a click on the free desktop below the listers takes the selection
        # off the icon, which a selected icon draws in lighter colours
        answer_dialog e && wait_until "$(scaled 30)" empty_trash &&
            xd mousemove 640 760 click 1 && pause 1 &&
            wait_until "$(scaled 10)" trash_image user-trash && r=0
    fi
    step "Empty Trash of its menu asks, empties the Trash and the icon shows the empty image" $r \
        "($lines lines of text in the menu, $(ls -A "$TRASH/files" 2>/dev/null | wc -l) items left)"
else
    echo "SKIP the Trash of the desktop: less than 21% free on $HOME"
fi
goto_dir left "$T"

finish gui-trash
