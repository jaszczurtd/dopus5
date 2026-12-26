#!/usr/bin/env bash
# gui-trash.sh: Delete moves files and drawers into the Trash of the desktop
# (Program/linux_trash.c, freedesktop.org Trash specification 1.0). A name
# with Polish letters and spaces gets a .trashinfo with its Path
# percent-encoded and the DeletionDate of today. Check the original path
# with gio and restore both UTF-8 and ASCII names. Delete QUIET moves a
# drawer without a question. RAM Disk:
# has no trash: its files go for good. With the option of the Delete page
# of the Environment editor off (Move deleted files to the Trash, Files
# group), Delete deletes for good; on again, into the Trash. The place Trash
# of the device list and the Trash of the desktop open the Trash view
# (Program/linux_trash_view.c): the items of every trash of the user in one
# list with the field titles, a section for each trash that holds items
# (the home directory first), each sorted on its own, the rows of the
# sections never selected; its buttons restore the selected items and empty
# each trash, and Delete there removes the selected items for good after a
# question; a Delete that names a file takes that file.
# An open view follows the trashes: Empty Trash of the desktop
# empties it, an item deleted again after its restore comes back into it
# and the selected items stay selected.
# The Trash of the desktop is an icon with the full or empty
# image of the icon theme; it takes dropped files and empties each trash;
# items older than the age of the Environment go. A bar over the icon shows
# how far Empty Trash is. While the file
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
# place and puts it back there. The gio first on PATH only records commands
# such as mount -e for gui-media.sh.
find_trash_uri() {
    local entry path
    uri=
    while IFS=$'\t' read -r entry path; do
        # gio can print non-ASCII bytes of the original path as \xNN.
        if [[ $path == "$1" || $(printf '%b' "$path") == "$1" ]]; then
            uri=$entry
            [[ $uri == trash:///* ]]
            return
        fi
    done < <(timeout 20 /usr/bin/gio trash --list)
    return 1
}
if ! trash_keeps; then
    echo "SKIP gio trash --restore: less than 21% free on $HOME"
else
    # gio 2.80.0 --restore uses the literal \xNN escapes even for files
    # trashed by gio itself. Verify the original UTF-8 path before moving.
    r=1
    wait_until "$(scaled 10)" find_trash_uri "$(realpath "$T")/$NAME" &&
        timeout 20 /usr/bin/gio move "$uri" "$T/$NAME" &&
        [[ $(cat "$T/$NAME" 2>/dev/null) == first ]] && ! in_trash "$T/$NAME" && r=0
    step "gio lists the original UTF-8 path and moves the file back there" $r "(${uri:-not listed})"

    ascii=$TEST_WORK/restore.txt
    echo restore > "$ascii"
    uri=
    r=1
    dopus_cmd "+Delete $(aros_path "$ascii") QUIET" && wait_until "$(scaled 20)" trashed "$ascii" &&
        wait_until "$(scaled 10)" find_trash_uri "$(realpath "$TEST_WORK")/restore.txt" &&
        timeout 20 /usr/bin/gio trash --restore "$uri" &&
        [[ $(cat "$ascii" 2>/dev/null) == restore ]] && ! in_trash "$ascii" && r=0
    step "gio trash --restore puts an ASCII name back at its original path" $r "(${uri:-not listed})"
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

# trash_rows: the rows of the left lister as PrintDir lists them, one a line
# after the path (empty in the Trash view) and an empty line. PrintDir takes
# the list of the active lister, so it goes through remote_cmd: the screen
# menu of dopus_cmd leaves no lister active
trash_listed() { [[ -s $TEST_WORK/lp.out ]]; }
trash_rows() {
    : > "$TEST_WORK/lp.out"
    activate_lister left && remote_cmd PrintDir && wait_until "$(scaled 10)" trash_listed
}
# row_of <pattern> [<n>]: the line of the n-th row (1 at first) that matches
row_of() { grep -n -- "$1" "$TEST_WORK/lp.out" | sed -n "${2:-1}p" | cut -d: -f1; }
# first_row: the line of the first row of the list
first_row() { grep -n -m 1 . "$TEST_WORK/lp.out" | cut -d: -f1; }
# row_bg <n>: the background of the n-th row of the Trash view (0 the row of
# its first section) on the last view_shot, its most frequent colour
shot=$TEST_WORK/trash-view.xwd
row_bg() { "$XWDLINES" "$shot" $((LIST_X + 100)) $((VIEW_ROW1 - 4 + $1 * ROW_STEP)) 60 "$ROW_STEP" hist | awk 'NR == 1 { print $1 }'; }
view_shot() { wait_screen "$(scaled 10)" 1; xwd -root -silent > "$shot"; }

# The device list has the place Trash: the Trash view, a section for the
# trash in the home directory with the item Delete moved there
r=0
if trash_keeps; then
    r=1
    activate_lister left
    dopus_cmd "+DeviceList"
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && trash_rows; then
        home_row=$(row_of '^Home directory (items: [0-9]*)')
        item_row=$(row_of 'second\.txt')
        [[ -n $home_row && $home_row == "$(first_row)" && -n $item_row ]] && ((item_row > home_row)) && r=0
    fi
fi
step "the place Trash of the device list opens the Trash view: the section of the home directory, its item" $r \
    "($(head -c 300 "$TEST_WORK/lp.out" 2>/dev/null | tr '\n' '|'))"

# The Trash of the desktop (Program/backdrop_devices.c): an icon next to the
# disks with the image of the icon theme (tests/theme.py): user-trash-full
# while a trash of the user holds files (looked at every 2 s), user-trash
# when empty. A double-click opens the trash in a lister. Items as old as
# the age of the Delete page of the Environment (Remove files from the Trash
# after, 30 days at first) or older go, also those of other programs, when
# the age changes and every five minutes. Files dropped on the icon from a
# lister go into the Trash, as with Delete; Empty Trash of its menu asks
# and empties each trash of the user.
# plant_in <trash> <name> <days> [<directory>]: an item of another
# program in that trash, deleted that long ago from that directory
# (/planted at first), its text its name; plant <name> <days>: in the trash
# of the home directory
plant_in() {
    mkdir -p "$1/files" "$1/info"
    echo "$2" > "$1/files/$2"
    printf '[Trash Info]\nPath=%s/%s\nDeletionDate=%s\n' "${4:-/planted}" "$2" \
        "$(date -d "-$3 days" +%Y-%m-%dT%H:%M:%S)" > "$1/info/$2.trashinfo"
}
plant() { plant_in "$TRASH" "$@"; }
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
# plant_many: an item with 100,000 files, for an Empty Trash that takes a
# few seconds
plant_many() {
    local d
    mkdir -p "$TRASH/files/many"
    for ((d = 0; d < 100; d++)); do
        mkdir "$TRASH/files/many/$d" && (cd "$TRASH/files/many/$d" && seq 1000 | xargs touch)
    done
    printf '[Trash Info]\nPath=/planted/many\nDeletionDate=%s\n' "$(date +%Y-%m-%dT%H:%M:%S)" \
        > "$TRASH/info/many.trashinfo"
}
# The bar of Empty Trash, as wide as the icon of 48 pixels at tx ty: 6 pixels
# high, 2 over the image, or at the top of the screen when that is nearer.
# over_icon: what the screen shows over the image
bar_top() { echo $((ty - 24 > 8 ? ty - 24 - 8 : 0)); }
over_icon() { screen_part $((tx - 24)) "$(bar_top)" 48 $((ty - 24 - $(bar_top))) | md5sum; }
# bar_part: how many of 40 pixels in the middle of the bar are filled;
# nothing when they are all alike: without a bar, near its start and end
bar_part() {
    screen_part $((tx - 20)) $(($(bar_top) + 3)) 40 1 | pamdepth 255 2>/dev/null | tail -c 120 |
        od -An -v -tx1 -w3 | awk 'NR == 1 { first = $0 } $0 != first { print NR - 1; exit }'
}
# bar_watch: bar_part again and again into trash-bar.txt until bar_seen, the
# parts seen; bar_grew: they grew at least three times, never back
bar_watch() {
    : > "$TEST_WORK/trash-bar.txt"
    touch "$TEST_WORK/trash-bar.on"
    while [[ -e $TEST_WORK/trash-bar.on ]]; do bar_part; sleep 0.05; done >> "$TEST_WORK/trash-bar.txt" &
    bar_watcher=$!
}
bar_seen() {
    rm -f "$TEST_WORK/trash-bar.on"
    wait "$bar_watcher"
    uniq "$TEST_WORK/trash-bar.txt" | tr '\n' ' '
}
bar_grew() {
    awk '$1 < last { back = 1 } $1 > last { n++ } { last = $1 } END { exit back || n < 3 }' "$TEST_WORK/trash-bar.txt"
}
empty_trash() { [[ -z $(ls -A "$TRASH/files" 2>/dev/null) && -z $(ls -A "$TRASH/info" 2>/dev/null) ]]; }
# The buttons of the Trash view, Restore Selected Items and Empty Trash, are
# a row under the field titles as high as the screen font of the tests (16
# pixels) and 6 more: the rows of the view start that much lower than those
# of a directory. bar_button <0|1>: a click on one of them in the left lister
TRASH_BAR=22
VIEW_ROW1=$((ROW1 + TRASH_BAR))
bar_button() {
    local g
    read -r -a g <<< "$(lister_window left)" || true
    [[ ${#g[@]} == 5 ]] || return 1
    xd mousemove $((g[1] + (2 * $1 + 1) * (g[3] - 20) / 4)) $((ROW1 - 5 + TRASH_BAR / 2)) click 1; pause 1
}

if trash_keeps; then
    plant young 1
    r=1; wait_until "$(scaled 10)" trash_image user-trash-full && r=0
    step "the Trash of the desktop shows the full image of the icon theme" $r \
        "($(theme_pixels user-trash-full) pixels of user-trash-full, $(theme_pixels user-trash) of user-trash)"

    # The lister of the device list leaves the Trash view first: the
    # double-click opens a new one
    goto_dir left "$T"
    read -r tx ty <<< "$(theme_centre user-trash-full)"
    listers_before=$(lister_ids)
    # trash_listers: how many new listers show the Trash view
    trash_listers() {
        local id n=0
        for id in $(comm -13 <(echo "$listers_before") <(lister_ids)); do
            [[ $(xd getwindowname "$id" 2>/dev/null) == *Trash ]] && n=$((n + 1))
        done
        echo "$n"
    }
    one_trash_lister() { [[ $(trash_listers) == 1 ]]; }
    # text_pixels: the pixels of the image of a text of the icon theme
    # (young: a text without a name extension). An icon of icon mode has
    # 48 by 48 of them, more than the small images of a list of names
    text_pixels() { local n; n=$(theme_pixels text-x-generic); echo "${n:-0}"; }
    ICON_PIXELS=$((48 * 48))
    r=1 names=1 texts=$(text_pixels)
    if [[ -n $tx ]]; then
        xd mousemove "$tx" "$ty" click --repeat 2 --delay 120 1
        wait_until "$(scaled 20)" one_trash_lister && r=0
        wait_screen "$(scaled 10)" 1; pause 2
        (($(text_pixels) < texts + ICON_PIXELS)) && names=0
    fi
    step "a double-click on it opens the Trash view in a lister, no list of trashes" $r "(icon at ${tx:-?},${ty:-?})"
    step "the Trash view opens as a list of names" $names "(pixels of a text: $texts -> $(text_pixels))"
    close_new_listers "$listers_before"
    wait_screen "$(scaled 10)" 1

    # With the Trash view open in a lister, a double-click brings that lister
    # to the front and opens no other one (the new lister of the step before
    # opens under the pointer, over the icon: the lister of the device list
    # shows the view here)
    r=1
    if [[ -n $tx ]] && setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash"; then
        listers_before=$(lister_ids)
        xd mousemove "$tx" "$ty" click --repeat 2 --delay 120 1
        pause 3
        [[ -z $(comm -13 <(echo "$listers_before") <(lister_ids)) ]] && showing left "Trash" && r=0
    fi
    step "with the Trash view open, a double-click opens no second lister" $r "($(trash_listers) new Trash listers)"

    # View As, Icon in the Trash view (the popup menu of the lister title):
    # the icons of its items where they lie in the trashes. A Trash view then
    # opens with icons (with shift the Trash of the desktop opens a new
    # lister), until View As, Name in a Trash view; Save Environment keeps
    # the choice
    # new_trash_window: a lister named Trash opened since windows_before
    trash_windows() { xd search --onlyvisible --name '^Trash$' 2>/dev/null | sort; }
    new_trash_window() { comm -13 <(echo "$windows_before") <(trash_windows) | head -n 1 | grep .; }
    # desktop_trash_mode: the pixels of a text a new lister of the Trash of
    # the desktop adds; then the lister closes (its close gadget). A click
    # on free desktop first: shift and a click on the icon still selected
    # from the double-click before would deselect it, with no double-click
    desktop_trash_mode() {
        local before X Y WIDTH HEIGHT WINDOW SCREEN
        xd mousemove 640 760 click 1; pause 0.5
        before=$(text_pixels)
        windows_before=$(trash_windows)
        xd keydown shift; xd mousemove "$tx" "$ty" click --repeat 2 --delay 120 1; xd keyup shift
        wait_until "$(scaled 20)" new_trash_window || return 1
        wait_screen "$(scaled 10)" 1; pause 3
        echo $(($(text_pixels) - before))
        eval "$(window_shell "$(new_trash_window)")"
        xd mousemove $((X + 16)) $((Y + 16)) click 1; pause 1
    }
    # env_lister_flags: that byte of the environment file of the test
    # (offset 2160 of its ENVR chunk, CFG_ENVR in Program/dopus_config.h);
    # Settings/Save Environment writes it, the file comes back afterwards
    ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
    env_lister_flags() {
        local at
        at=$(grep -abo ENVR "$ENV_FILE" 2>/dev/null | head -n 1 | cut -d: -f1)
        [[ -n $at ]] && od -An -tu1 -j $((at + 8 + 2160)) -N 1 "$ENV_FILE" | tr -d ' '
    }
    env_flags_changed() { [[ $(env_lister_flags) != "$flags_before" ]]; }
    read -r -a g <<< "$(lister_window left)" || true
    r=1 opened=1 kept=1 named=1 icons= again= flags= back=
    if [[ ${#g[@]} == 5 && -n $tx ]]; then
        texts=$(text_pixels)
        lister_view_as "${g[*]}" 60
        wait_screen "$(scaled 20)" 2; pause 3
        icons=$(text_pixels)
        ((icons >= texts + ICON_PIXELS)) && r=0
        again=$(desktop_trash_mode)
        ((${again:-0} >= ICON_PIXELS)) && opened=0
        lister_view_as "${g[*]}" 44
        wait_screen "$(scaled 20)" 2; pause 2
        back=$(desktop_trash_mode)
        [[ -n $back ]] && ((back < ICON_PIXELS)) && named=0

        # Icons once more, saved with the Environment, then names again
        lister_view_as "${g[*]}" 60
        wait_screen "$(scaled 20)" 2; pause 2
        rm -f "$TEST_WORK/environment-before"
        [[ -f $ENV_FILE ]] && cp -p "$ENV_FILE" "$TEST_WORK/environment-before"
        flags_before=$(env_lister_flags)
        # Settings menu at x 158, Save Environment at y 265
        screen_menu 158 196 265
        wait_until "$(scaled 20)" env_flags_changed && flags=$(env_lister_flags)
        [[ -n $flags ]] && ((flags & 32)) && kept=0
        if [[ -f $TEST_WORK/environment-before ]]; then
            cp -p "$TEST_WORK/environment-before" "$ENV_FILE"
        else
            rm -f "$ENV_FILE"
        fi
        lister_view_as "${g[*]}" 44
        wait_screen "$(scaled 20)" 2; pause 2
    fi
    step "View As Icon in the Trash view shows the icons of its items" $r "(pixels of a text: ${texts:-?} -> ${icons:-?})"
    step "the Trash of the desktop then opens the view with icons" $opened "(${again:-no} more pixels of a text)"
    step "after View As Name, as a list of names again" $named "(${back:-no} more pixels of a text)"
    step "Save Environment keeps the Trash view with icons" $kept "(lister flags ${flags_before:-none} -> ${flags:-unchanged})"
    goto_dir left "$T"

    # Items in two trashes: one of the user at the top of another mount
    # (made for the test by the administrator, as /.Trash-<uid>; without
    # one, skipped). One list: the section of the home directory, then that
    # of the disk ("/ (items: 2)"), each item under the row of its trash,
    # also two items of the same name.
    other=$(other_trash)
    if [[ -n $other ]]; then
        top=${other%/.Trash-$UID}; top=${top:-/}
        plant_in "$other" aa-other 3
        plant_in "$other" same-name 2
        plant same-name 5
        # sections_in_order <first item of the disk> <second one>: same-name
        # of the disk is the second row of that name
        disk_row() { if [[ $1 == same-name ]]; then row_of "$1" 2; else row_of "$1"; fi; }
        sections_in_order() {
            local home disk first second
            trash_rows || return 1
            home=$(row_of '^Home directory (items: [0-9]*)')
            disk=$(row_of "^$top (items: 2)")
            first=$(disk_row "$1"); second=$(disk_row "$2")
            [[ -n $home && $home == "$(first_row)" && -n $disk && -n $first && -n $second ]] && ((disk > home && first > disk && second > first)) &&
                (($(row_of same-name) < disk))
        }
        r=1
        setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && sections_in_order aa-other same-name && r=0
        step "items in two trashes: one list, a section for each, the home directory first, the same name in both" $r \
            "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 400))"

        # A click on the title of the Name field sorts the other way round:
        # within each section, the sections stay in order. The title of the
        # field is the row above the list, the Name field its first
        name_title() { xd mousemove $((LIST_X - 10)) $((ROW1 - 15)) click 1; pause 1; }
        r=1
        name_title
        sections_in_order same-name aa-other && r=0
        step "sorted the other way round: each section on its own, the sections in order" $r \
            "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 400))"
        name_title

        # Select All (the key "(" of the lister) selects the items, never the
        # row of a section; a click on that row leaves it as it is
        view_shot; plain=$(row_bg 0); item_plain=$(row_bg 1)
        activate_lister left; xd key parenleft; pause 1
        view_shot; header=$(row_bg 0); item=$(row_bg 1)
        r=1; [[ -n $plain && $header == "$plain" && $item != "$item_plain" ]] && r=0
        step "Select All selects the items, not the row of a section" $r "(row $plain -> $header, item $item_plain -> $item)"
        activate_lister left; xd key parenright; pause 1
        click_row "$VIEW_ROW1"; pause 1
        view_shot; header=$(row_bg 0)
        r=1; [[ $header == "$plain" ]] && r=0
        step "a click on the row of a section does not select it" $r "($plain -> $header)"
        rm -f "$other/files/aa-other" "$other/info/aa-other.trashinfo" "$other/files/same-name" \
            "$other/info/same-name.trashinfo" "$TRASH/files/same-name" "$TRASH/info/same-name.trashinfo"
    else
        echo "SKIP the sections of two trashes: no trash of the user at the top of another mount"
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
    # lines of a pixel or two. Its question, then the empty image. The left
    # lister shows the Trash view meanwhile, with items, and is active: a
    # click on the icon makes the desktop the window of the right button
    empty_view() { trash_rows && [[ -z $(first_row) ]]; }
    plant_many
    full_view=1
    setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && trash_rows &&
        [[ -n $(first_row) ]] && full_view=0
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
        before_bar=$(over_icon)
        bar_watch
        # a click on the free desktop below the listers takes the selection
        # off the icon, which a selected icon draws in lighter colours
        answer_dialog e && wait_until "$(scaled 60)" empty_trash &&
            xd mousemove 640 760 click 1 && pause 1 &&
            wait_until "$(scaled 10)" trash_image user-trash && r=0
        bar=$(bar_seen)
    fi
    step "Empty Trash of its menu asks, empties the Trash and the icon shows the empty image" $r \
        "($lines lines of text in the menu, $(ls -A "$TRASH/files" 2>/dev/null | wc -l) items left)"
    r=1; [[ -n $tx ]] && bar_grew && r=0
    step "meanwhile a bar over the icon grows" $r "(filled: ${bar:-})"
    r=1; [[ -n $tx && $(over_icon) == "$before_bar" ]] && r=0
    step "and is gone afterwards" $r
    r=1; ((full_view == 0)) && wait_until "$(scaled 10)" empty_view && r=0
    step "the Trash view open meanwhile then shows no item" $r \
        "($( ((full_view == 0)) || echo 'no items before; ')$(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"

    # Restore Selected Items of the Trash view puts the selected items back
    # where they were deleted from, without their .trashinfo, and the view
    # shows them no more; with another file in the place of one it asks, and
    # Keep Both puts it back under a numbered name. The menu emptied the
    # trashes: the view has the section of the home directory, back.txt,
    # taken.txt and tokeep.txt (for a later step, sorted last)
    rm -f "$T/back.txt" "$T/taken.2.txt"
    echo mine > "$T/taken.txt"
    plant_in "$TRASH" back.txt 1 "$T"
    plant_in "$TRASH" taken.txt 1 "$T"
    plant_in "$TRASH" tokeep.txt 1 "$T"
    # restored <file> <its text> <item>: the file is back, the item gone
    restored() { [[ $(cat "$T/$1" 2>/dev/null) == "$2" && ! -e $TRASH/files/$3 && ! -e $TRASH/info/$3.trashinfo ]]; }
    not_in_view() { trash_rows && [[ -z $(row_of "^$1 ") ]]; }
    r=1
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && trash_rows &&
        [[ -n $(first_row) && $(row_of '^back\.txt ') == $(($(first_row) + 1)) ]]; then
        click_row $((VIEW_ROW1 + ROW_STEP))
        bar_button 0
        wait_until "$(scaled 20)" restored back.txt back.txt back.txt && wait_until "$(scaled 10)" not_in_view 'back\.txt' && r=0
    fi
    step "Restore Selected Items puts the selected item back where it was deleted from, without its .trashinfo" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"

    r=1
    click_row $((VIEW_ROW1 + ROW_STEP))
    bar_button 0
    answer_dialog k && wait_until "$(scaled 20)" restored taken.2.txt taken.txt taken.txt &&
        [[ $(cat "$T/taken.txt") == mine ]] && r=0
    step "another file in its place: a question, and Keep Both puts it back as taken.2.txt" $r \
        "($(ls "$T" | tr '\n' ' '))"

    # The restored back.txt deleted again in a lister on the right (its
    # first row): the Trash view, open on the left, shows it again, and
    # tokeep.txt selected there before stays selected. First the view shows
    # what Keep Both left: tokeep.txt alone
    in_view() { trash_rows && [[ -n $(row_of "^$1 ") ]]; }
    kept_alone() { in_view 'tokeep\.txt' && [[ -z $(row_of '^taken\.txt ') ]]; }
    before=$(lister_ids)
    r=1
    keep=; back=
    if wait_until "$(scaled 20)" kept_alone && click_row $((VIEW_ROW1 + ROW_STEP)) && right_lister &&
        goto_dir right "$T"; then
        read -r _ LX LY _ <<< "$(lister_window left)"
        read -r _ RX RY _ <<< "$(lister_window right)"
        xd mousemove $((LIST_X + RX - LX)) $((ROW1 + RY - LY)) click 1; pause 0.5
        click "$BUTTON_DELETE"
        answer_dialog p && wait_until "$(scaled 20)" trashed "$T/back.txt" &&
            wait_until "$(scaled 10)" in_view 'back\.txt' && r=0
    fi
    step "the restored item deleted again in another lister: the open Trash view shows it again" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"
    r=1
    if [[ -n $(row_of '^tokeep\.txt ') && -n $(row_of '^back\.txt ') ]]; then
        view_shot
        keep=$(row_bg $(($(row_of '^tokeep\.txt ') - $(first_row))))
        back=$(row_bg $(($(row_of '^back\.txt ') - $(first_row))))
        [[ -n $keep && -n $back && $keep != "$back" ]] && r=0
    fi
    step "and keeps tokeep.txt selected there" $r "(tokeep.txt $keep, back.txt $back)"
    rm -f "$TRASH/files/back.txt" "$TRASH/info/back.txt.trashinfo" "$TRASH/files/tokeep.txt" \
        "$TRASH/info/tokeep.txt.trashinfo"
    close_new_listers "$before"
    wait_screen "$(scaled 10)" 1

    # Delete in the Trash view asks: Cancel keeps the selected item, Delete
    # removes it for good and the view shows it no more. A lister on the
    # right is the source with a file selected (the view is never the
    # source): the file stays where it is, and no other question comes. The
    # question takes the keyboard and so the activation from the lister, as
    # the click on the bank does with a window manager: the second click
    # still finds the view. Once the right lister was active, the view is no
    # longer the lister active last: after a cancelled question the button
    # moves the file of the right lister into the Trash (Proceed: the
    # question of the view has no such button)
    rm -rf "$T/side"; mkdir -p "$T/side"; echo keep > "$T/side/keep.txt"
    plant_in "$TRASH" doomed.txt 1 "$T"
    before=$(lister_ids)
    r=1
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && trash_rows &&
        [[ -n $(first_row) && $(row_of '^doomed\.txt ') == $(($(first_row) + 1)) ]] &&
        right_lister && goto_dir right "$T/side"; then
        read -r _ LX LY _ <<< "$(lister_window left)"
        read -r _ RX RY _ <<< "$(lister_window right)"
        xd mousemove $((LIST_X + RX - LX)) $((ROW1 + RY - LY)) click 1; pause 0.5
        click_row $((VIEW_ROW1 + ROW_STEP))
        click "$BUTTON_DELETE"
        if answer_dialog Escape && pause 1 && planted doomed.txt; then
            click "$BUTTON_DELETE"
            answer_dialog d && wait_until "$(scaled 20)" gone doomed.txt &&
                wait_until "$(scaled 10)" not_in_view 'doomed\.txt' && pause 2 && no_dialog &&
                [[ -e $T/side/keep.txt ]] && activate_lister right && click "$BUTTON_DELETE" &&
                answer_dialog Escape && pause 1 && [[ -e $T/side/keep.txt ]] && click "$BUTTON_DELETE" &&
                answer_dialog p && wait_until "$(scaled 20)" trashed "$T/side/keep.txt" && pause 1 && no_dialog &&
                r=0
        fi
    fi
    step "Delete in the Trash view asks; Cancel keeps the item, Delete removes it for good, the source on the right stays, then goes into the Trash once active" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300); side: $(ls "$T/side" 2>/dev/null))"
    if ! no_dialog; then
        xd windowfocus "$(dialog_window)"; pause 0.5; xd key Escape; pause 1
    fi
    close_new_listers "$before"
    wait_screen "$(scaled 10)" 1
    activate_lister left

    # Delete with the name of a file, while the Trash view is the lister
    # active last: an item of that name lies in the Trash and another one is
    # selected. It takes the file of the source on the right into the Trash,
    # asks nothing about the selected item and leaves it there
    rm -rf "$T/side"; mkdir -p "$T/side"; echo named > "$T/side/twin.txt"
    plant_in "$TRASH" doomed.txt 1 "$T"
    plant_in "$TRASH" twin.txt 1 "$T"
    before=$(lister_ids)
    r=1
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash" && trash_rows &&
        [[ -n $(first_row) && $(row_of '^doomed\.txt ') == $(($(first_row) + 1)) && -n $(row_of '^twin\.txt ') ]] &&
        right_lister && goto_dir right "$T/side"; then
        activate_lister left
        click_row $((VIEW_ROW1 + ROW_STEP))
        dopus_cmd "+Delete twin.txt QUIET"
        wait_until "$(scaled 10)" trashed "$T/side/twin.txt" && pause 1 && no_dialog && planted doomed.txt &&
            planted twin.txt && r=0
    fi
    step "Delete with the name of a file takes that file, not the item selected in the Trash view" $r \
        "(twin.txt $([[ -e $T/side/twin.txt ]] && echo there || echo gone), doomed.txt $(planted doomed.txt && echo there || echo gone), $(no_dialog && echo no question || echo a question))"
    if ! no_dialog; then
        xd windowfocus "$(dialog_window)"; pause 0.5; xd key Escape; pause 1
    fi
    close_new_listers "$before"
    wait_screen "$(scaled 10)" 1
    activate_lister left
    rm -f "$TRASH"/files/{doomed,twin}.* "$TRASH"/info/{doomed,twin}.*

    # Empty Trash of the view asks, then empties each trash of the user: the
    # view shows no item
    plant young 1
    plant_many
    [[ -z ${other:-} ]] || plant_in "$other" aa-other 3
    other_empty() { [[ -z ${other:-} || -z $(ls -A "$other/files" 2>/dev/null) ]]; }
    r=1
    if setpath left "Trash:" && wait_until "$(scaled 10)" showing left "Trash"; then
        bar_button 1
        [[ -z $tx ]] || bar_watch
        answer_dialog e && wait_until "$(scaled 60)" empty_trash && other_empty &&
            wait_until "$(scaled 10)" empty_view && r=0
        [[ -z $tx ]] || bar=$(bar_seen)
    fi
    step "Empty Trash of the view asks and empties each trash, the view shows no item" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"
    r=1; [[ -n $tx ]] && bar_grew && r=0
    step "its bar over the icon of the desktop grows too" $r "(filled: ${bar:-})"
    rm -rf "$T/back.txt" "$T/taken.txt" "$T/taken.2.txt" "$T/side"
else
    echo "SKIP the Trash of the desktop: less than 21% free on $HOME"
fi
goto_dir left "$T"

finish gui-trash
