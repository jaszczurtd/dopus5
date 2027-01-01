#!/usr/bin/env bash
# GUI scenario on a freshly started DOpus (see lib.sh): opens a second
# lister, copies a file and a drawer (dates kept), moves a file and a drawer
# into the Trash of the desktop with one question, deletes them for good
# with Delete PERMANENT and its questions, makes a drawer, extracts a tar
# archive with the xadopus module (dates and permissions kept, also when a
# drawer is copied out of the archive), opens the type-ahead field of a lister
# and closes it by activating the other lister, extracts an LHA archive
# with xadopus.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/scenario
FX=$TEST_WORK/fixtures

rm -rf "$M" "$FX"
mkdir -p "$M/src/nested" "$M/src/zdeldir" "$M/dst" "$M/xad" "$FX/source/nested"
echo "probe file" > "$M/src/probe.txt"; echo child > "$M/src/nested/child.txt"
echo a > "$M/src/zdeldir/a.txt"; echo b > "$M/src/zdel.txt"
touch -d "2026-11-20 23:38:50" "$M/src/probe.txt" "$M/src/nested/child.txt" "$M/src/nested"
echo "archived file" > "$FX/source/probe.txt"; echo "nested file" > "$FX/source/nested/child.txt"
mkdir -p "$FX/source/nested/deep"; echo "open to all" > "$FX/source/nested/deep/open.txt"
chmod 755 "$FX/source/probe.txt"; chmod 440 "$FX/source/nested/child.txt"
chmod 666 "$FX/source/nested/deep/open.txt"; chmod 777 "$FX/source/nested/deep"; chmod 750 "$FX/source/nested"
touch -d "2025-07-01 12:34:56" "$FX/source/probe.txt" "$FX/source/nested/deep/open.txt" "$FX/source/nested"
touch -d "2024-01-02 03:04:05" "$FX/source/nested/child.txt" "$FX/source/nested/deep"
tar -C "$FX/source" -cf "$FX/dot.tar" .

# A second lister on the right. Do not start a copy into an incomplete
# path while the lister is still opening.
if ! right_lister || ! goto_dir right "$M/dst" || ! goto_dir left "$M/src"; then
    step "the listers show the source and destination for Copy" 1
    finish gui-scenario
    exit 1
fi
# rows: nested, zdeldir, probe.txt, zdel.txt
click_row "$ROW1" "$ROW3"
click "$BUTTON_COPY"
copied() {
    cmp -s "$M/src/probe.txt" "$M/dst/probe.txt" && cmp -s "$M/src/nested/child.txt" "$M/dst/nested/child.txt" &&
        [[ $(stat -c %Y "$M/src/probe.txt") == $(stat -c %Y "$M/dst/probe.txt") ]]
}
r=1; wait_until "$(scaled 20)" copied && r=0
pause 2.5                                  # listers reread before the next clicks
step "copy file and drawer with date" $r

# Into the Trash (Program/linux_trash.c): Proceed moves the selection, a
# file and a non-empty drawer, without another question
click_row "$ROW2" "$ROW4"
click "$BUTTON_DELETE"
deleted() { [[ ! -e $M/src/zdel.txt && ! -e $M/src/zdeldir ]]; }
trashed_both() { trashed "$M/src/zdel.txt" && trashed "$M/src/zdeldir"; }
r=1; answer_dialog p && wait_until "$(scaled 20)" deleted && trashed_both && pause 1.5 && no_dialog && r=0
step "Proceed moves a file and a non-empty drawer into the Trash, one question" $r

# Delete PERMANENT: Proceed confirms the selection and then the non-empty
# directory; the separately selected file still has its own Delete button
mkdir -p "$M/src/zdeldir"; echo a > "$M/src/zdeldir/a.txt"; echo b > "$M/src/zdel.txt"
goto_dir left "$M/src"
click "$BUTTON_NONE"; pause 0.3
click_row "$ROW2" "$ROW4"
dopus_cmd "+Delete PERMANENT"
r=1; answer_dialog p && answer_dialog p && answer_dialog d && wait_until "$(scaled 20)" deleted && r=0
pause 1.5
step "Delete PERMANENT: Proceed confirms the non-empty directory in a mixed selection" $r

wait_until "$(scaled 20)" no_dialog
click "$BUTTON_MAKEDIR"
made() { [[ -d $M/src/made ]]; }
r=1; answer_dialog_text made && wait_until "$(scaled 20)" made && r=0
pause 1.2
step "makedir" $r

# Delete PERMANENT: one confirmation covers the entire tree. Include a hidden
# file and a directory symlink so deletion must remove the link and preserve
# its target.
D=$M/delete-one
mkdir -p "$D/list/tree/sub dir/żółć" "$D/outside"
printf 'nested\n' > "$D/list/tree/sub dir/żółć/item.txt"
printf 'hidden\n' > "$D/list/tree/.hidden"
long_prefix=$(printf '%0180d' 0)
long_child="$D/list/tree/${long_prefix}a/${long_prefix}b/${long_prefix}c"
mkdir -p "$long_child" "$D/list/tree/${long_prefix}b"
printf 'deep\n' > "$long_child/item.txt"
printf 'sibling\n' > "$D/list/tree/${long_prefix}b/item.txt"
printf 'keep\n' > "$D/outside/keep.txt"
ln -s ../../outside "$D/list/tree/link"
delete_one() { click "$BUTTON_NONE"; pause 0.3; click_row "$ROW1"; dopus_cmd "+Delete PERMANENT"; }
tree_intact() {
    [[ $(cat "$D/list/tree/sub dir/żółć/item.txt") == nested &&
       $(cat "$D/list/tree/.hidden") == hidden && -L $D/list/tree/link &&
       $(cat "$long_child/item.txt") == deep ]]
}
r=1
if goto_dir left "$D/list"; then
    delete_one
    answer_dialog a && wait_until "$(scaled 8)" no_dialog && tree_intact && r=0
fi
step "Abort leaves the entire non-empty directory intact" $r
if ! no_dialog; then
    xd key Escape
    wait_until "$(scaled 8)" no_dialog
fi
r=1
if goto_dir left "$D/list"; then
    delete_one
    answer_dialog p && wait_until "$(scaled 12)" test ! -e "$D/list/tree" &&
        [[ $(cat "$D/outside/keep.txt") == keep ]] && no_dialog && r=0
fi
step "one Proceed removes long nested names and preserves the symlink target" $r
if ! no_dialog; then
    xd key Escape
    wait_until "$(scaled 8)" no_dialog
fi

# A command argument can name a directory link outside the current lister.
# Its path and its type must both come from the link in the parent directory.
ln -s "$D/outside" "$D/list/shortcut"
r=1
if execute_command ok "+Delete \"$(aros_path "$D/list/shortcut")\" QUIET"; then
    wait_until "$(scaled 12)" test ! -L "$D/list/shortcut" &&
        [[ $(cat "$D/outside/keep.txt") == keep ]] && trashed "$D/list/shortcut" && r=0
fi
step "Delete by path moves the directory link into the Trash and preserves its target" $r

# A colon in a Linux name is U+F03A for AmigaDOS: Delete PERMANENT deletes
# the drawer with such a child (Proceed for the selection and for the
# non-empty drawer) and the next selected file (its own Delete button)
colon_tree() {
    mkdir -p "$D/colon/bad"
    printf 'literal\n' > "$D/colon/bad/photo:edited.txt"
    printf 'next\n' > "$D/colon/next.txt"
}
colon_gone() { [[ ! -e $D/colon/bad && ! -e $D/colon/next.txt ]]; }
colon_tree
r=1
if goto_dir left "$D/colon"; then
    click "$BUTTON_ALL"
    dopus_cmd "+Delete PERMANENT"
    answer_dialog p && answer_dialog p && answer_dialog d && wait_until "$(scaled 8)" colon_gone &&
        wait_until "$(scaled 8)" no_dialog && r=0
fi
step "Delete PERMANENT deletes a drawer with a child name with ':'" $r
if ! no_dialog; then
    xd key Escape
    wait_until "$(scaled 8)" no_dialog
fi
# The Trash takes the drawer whole: nothing below it is read
colon_tree
r=1
if goto_dir left "$D/colon"; then
    # Under Memcheck the next bank click can arrive while All is still busy.
    click "$BUTTON_ALL"
    wait_screen "$(scaled 10)" 1 && click "$BUTTON_DELETE" &&
        answer_dialog p && wait_until "$(scaled 8)" colon_gone && trashed "$D/colon/bad" &&
        trashed "$D/colon/next.txt" && r=0
fi
step "a drawer with that child name goes into the Trash whole" $r
if ! no_dialog; then
    xd key Escape
    wait_until "$(scaled 8)" no_dialog
fi

# attributes <directory> [<umask>]: name, permissions without the bits of the
# umask, and time in seconds of everything in it
attributes() {
    local name mode time
    find "$1" -mindepth 1 -printf '%P %m %Ts\n' | sort | while read -r name mode time; do
        printf '%s %o %s\n' "$name" $((8#$mode & ~8#${2:-0})) "$time"
    done
}
# extracted_as <source> <copy>: the same contents, times and permissions
# (these through the umask, as with tar)
extracted_as() { diff -r "$1" "$2" && [[ $(attributes "$1" "$(umask)") == "$(attributes "$2")" ]]; }
extracted() { extracted_as "$FX/source" "$M/xad"; }
r=1
# Wait for the directory to finish loading before selecting dot.tar.
# As in the LHA test, the drawer is first and the archive is second.
if goto_dir right "$M/xad" && goto_dir left "$FX" && wait_screen "$(scaled 20)" 1; then
    click_row "$ROW2"
    dopus_cmd "+XADExtract"
    wait_until "$(scaled 20)" extracted && r=0
fi
pause 2
step "xadopus extract tar: contents, dates and permissions, also of drawers" $r "($(attributes "$M/xad" | tr '\n' '|'))"

# typing in a lister opens a field over its path field that jumps to the
# name typed; when the lister window goes inactive without a click (here the
# X focus moves to the other lister, as when a new window opens), DOpus ends
# the field while its gadget is still active and frees the gadget at once
click_row "$ROW1"
xd type --delay 80 "do"; pause 1
read -r other _ <<< "$(lister_window right)" || true
[[ -n $other ]] && xd windowfocus "$other"
pause 2
alive; step "type-ahead field closed by another window" $?

# an LHA archive (User Menu: View archive and Extract archive go to XAD;
# tests/lha.py writes it, as Linux systems seldom have an LHA packer)
L=$M/lha
rm -rf "$L" "$M/xadlha"; mkdir -p "$L/files/nested" "$M/xadlha" "$M/xad *picked"
printf 'archived file\n' > "$L/files/one.txt"; printf 'second file\n' > "$L/files/two words.txt"
printf 'selected child\n' > "$L/files/nested/child.txt"
printf 'other child\n' > "$L/files/nested/other.txt"
binary_file "$L/files/blob.bin" 3000
touch -d "2025-07-01 12:34:56" "$L/files"/*.txt
# one.txt: protected from writing and deleting (bits 0x05), with a comment.
# two words.txt: a comment longer than the 79 characters a file can have
long_note=$(printf 'note %.0s' {1..30})
python3 "$(dirname "${BASH_SOURCE[0]}")/lha.py" --root "$L/files" \
    --note "$L/files/one.txt" 0x05 "a note" --note "$L/files/two words.txt" 0 "$long_note" "$L/test.lha" \
    "$L/files"/*.txt "$L/files"/*.bin "$L/files/nested"/*.txt
pause 1
setpath right "$(aros_path "$M/xadlha")/" && setpath left "$(aros_path "$L")/"
wait_screen "$(scaled 20)" 1
# rows: files, test.lha
click_row "$ROW2"
dopus_cmd "+XADExtract"
lha_extracted() { diff -r "$L/files" "$M/xadlha"; }
r=1; wait_until "$(scaled 20)" lha_extracted && r=0
pause 2
step "xadopus extract lha" $r
# Bits of the Amiga: every file has e, which makes no program of it here;
# the group and others get what the owner has, less the umask
attribute() {
    python3 -c 'import os, sys; print(os.getxattr(sys.argv[1], sys.argv[2]).decode())' "$1" "$2" 2>/dev/null
}
note() { attribute "$1" user.xdg.comment; }
mark_original() { python3 -c 'import os, sys; os.setxattr(sys.argv[1], "user.xdg.comment", b"original")' "$1"; }
lha_kept() {
    [[ $(stat -c '%a %Y' "$M/xadlha/one.txt" "$M/xadlha/two words.txt") == \
        "$(printf '%o %s\n' $((0444 & ~$(umask))) "$(stat -c %Y "$L/files/one.txt")" \
            $((0666 & ~$(umask))) "$(stat -c %Y "$L/files/two words.txt")")" && $(note "$M/xadlha/one.txt") == "a note" &&
        $(note "$M/xadlha/two words.txt") == "${long_note:0:79}" &&
        $(attribute "$M/xadlha/one.txt" user.amiga.protection) == 1 && -z $(note "$M/xadlha/blob.bin") ]]
}
kept_now() {
    stat -c '%a %y' "$M/xadlha/one.txt" "$M/xadlha/two words.txt" | tr '\n' '|'
    echo " $(note "$M/xadlha/one.txt")|$(note "$M/xadlha/two words.txt")|$(attribute "$M/xadlha/one.txt" user.amiga.protection)"
}
r=1; wait_until "$(scaled 5)" lha_kept && r=0
step "LHA files keep the date, write and delete protection and the first 79 characters of the comment" $r \
    "($(kept_now))"

# A skipped entry keeps its contents and metadata. Replace All must also
# clear the old comment of a file whose replacement has none.
chmod u+w "$M/xadlha/one.txt"; echo changed > "$M/xadlha/one.txt"; chmod 444 "$M/xadlha/one.txt"
mark_original "$M/xadlha/blob.bin"
extract_lha_again() {
    click "$BUTTON_NONE"; pause 0.5
    click_row "$ROW2"
    dopus_cmd "+XADExtract"
}
skipped=$(stat -c '%i %a %y' "$M/xadlha/one.txt" "$M/xadlha")
extract_lha_again
r=1
answer_dialog s && answer_dialog k && wait_until "$(scaled 10)" no_dialog && wait_screen "$(scaled 10)" 1 &&
    [[ $(cat "$M/xadlha/one.txt") == changed && $(note "$M/xadlha/blob.bin") == original &&
       $(stat -c '%i %a %y' "$M/xadlha/one.txt" "$M/xadlha") == "$skipped" ]] && r=0
step "Skip and Skip All leave the files and target directory untouched" $r
extract_lha_again
r=1; answer_dialog e && wait_until "$(scaled 20)" lha_extracted && wait_until "$(scaled 5)" lha_kept && no_dialog && r=0
step "extracted again with Replace All, a read-only file is replaced too" $r \
    "(one.txt: $(head -n 1 "$M/xadlha/one.txt"); $(kept_now))"
if ! no_dialog; then
    xd windowfocus "$(dialog_window)"; pause 0.5; xd key Escape; pause 1
fi

# The factory double-click action browses an LHA in its source lister.
double_row() { xd mousemove "$LIST_X" "$1" click --repeat 2 --delay 100 1; }
# left_rows, right_rows: a checksum of the top rows of the lister. parent
# [<command...>]: the Parent button once the screen stays the same for a
# second, until the command succeeds (without one: until the top rows
# change), at most three clicks. xadopus goes to the parent with "lister
# read", which a lister still locked by Copy drops: Copy unlocks it
# asynchronously, after its file is there
top_rows() {
    local X Y WIDTH HEIGHT WINDOW
    eval "$(window_shell "$1")"
    screen_part $((X + 6)) $((Y + 95)) $((WIDTH - 40)) 60 | md5sum
}
left_rows() { top_rows "$left"; }
right_rows() { top_rows "$right"; }
rows_changed() { [[ $(left_rows) != "$1" ]]; }
parent() {
    local try rows
    for try in 1 2 3; do
        wait_screen "$(scaled 10)" 1
        rows=$(left_rows)
        click "754 116"
        if (($#)); then
            wait_until "$(scaled 5)" "$@" && return 0
        else
            wait_until "$(scaled 5)" rows_changed "$rows" && return 0
        fi
    done
    return 1
}
if goto_dir right "$M/xad *picked" && goto_dir left "$L"; then
    before=$(windows_now)
    read -r left _ <<< "$(lister_window left)"
    read -r right _ <<< "$(lister_window right)"
    nothing_picked=$(right_rows)
    archive_in_left() {
        [[ $(xd getwindowname "$left") == 'XADopus: test.lha' && $(windows_now) == "$before" ]]
    }
    double_row "$ROW2"
    r=1; wait_until "$(scaled 15)" archive_in_left && r=0
    step "double-click opens the LHA in the same lister" $r
    if [[ $r == 0 ]]; then
        double_row "$ROW1"; pause 1
        click_row "$ROW1"
        click "$BUTTON_COPY"
        picked_child() {
            cmp -s "$L/files/nested/child.txt" "$M/xad *picked/child.txt" &&
                [[ $(find "$M/xad *picked" -mindepth 1 | wc -l) == 1 ]]
        }
        r=1; wait_until "$(scaled 15)" picked_child && r=0
        step "Copy extracts only the selected file from the LHA subdirectory" $r
        picked_shown() {
            [[ $(xd getwindowname "$right") == *'xad *picked' && $(right_rows) != "$nothing_picked" ]]
        }
        r=1; wait_until "$(scaled 10)" picked_shown && r=0
        step "the destination, a drawer with a space and a * in its name, shows it" $r "($(xd getwindowname "$right"))"

        # The entry goes to T: (/tmp) for the program that opens it, where a
        # file of this name belongs to somebody else.
        other="/tmp/two words.txt"
        echo "not of the archive" > "$other"
        rm -f "$TEST_WORK/xdg-open.log"
        entry_opened() {
            opened=$(sed -n '$s/^[^|]*|//p' "$TEST_WORK/xdg-open.log" 2>/dev/null)
            [[ $opened == */"two words.txt" ]] && cmp -s "$opened" "$L/files/two words.txt"
        }
        r=1; parent && double_row "$ROW4" && wait_until "$(scaled 15)" entry_opened &&
            [[ $(<"$other") == "not of the archive" ]] && r=0
        step "a double-click on an entry opens a copy of its own and leaves a file of its name in /tmp alone" $r \
            "(${opened:-nothing opened}: $(<"$other"))"

        # Parent from the archive root; the module deletes the copy with it.
        left_archive() { [[ $(xd getwindowname "$left") == "ROOT (/):"*lha && $(windows_now) == "$before" ]]; }
        entry_gone() { [[ ! -e $opened && ! -e ${opened%/*} ]]; }
        r=1; parent left_archive && r=0
        step "Parent leaves the LHA and returns to the original directory" $r
        r=1; wait_until "$(scaled 10)" entry_gone && [[ -e $other ]] && r=0
        step "the copy of the entry is gone with it" $r "($(ls -d "${opened:-/tmp/none}" "${opened%/*}" 2>/dev/null))"
        rm -f "$other"
    else
        # Keep this test isolated from the separate-lister ZIP case below.
        if read -r zw zx zy _ <<< "$(named_window '^XADopus: test.lha$')" && [[ -n $zw && $zw != "$left" ]]; then
            xd mousemove $((zx + 16)) $((zy + 16)) click 1
            pause 1
        fi
    fi
else
    step "open the source and destination directories for LHA browsing" 1
fi

# An archive lister has a virtual path. With Workbench icon positions
# enabled, closing it must leave DOpus running. icon_positions turns Store
# icon positions in .info files (Icon Settings; it has no key, the search
# shows its row) over and Uses it
icon_positions() {
    gtk_env_open || return 1
    gtk_env_find "store icon positions"
    gtk_env_first_row
    xd key alt+u
    wait_until "$(scaled 20)" no_env_editor
}
zip=archive_with_a_basename_longer_than_32.zip
bsdtar -a -cf "$L/$zip" -C "$L/files" .
r=1
if icon_positions && goto_dir left "$L"; then
    click_row "$ROW2"
    dopus_cmd "+XADOpen"
    archive_window() { named_window '^XADopus: archive_with_a'; }
    if wait_until "$(scaled 15)" archive_window; then
        read -r zw zx zy _ <<< "$(archive_window)"
        xd mousemove $((zx + 16)) $((zy + 16)) click 1
        archive_closed() { ! windows_now | grep -qx "$zw"; }
        wait_until "$(scaled 10)" archive_closed && pause 2 && alive && r=0
    fi
    alive && icon_positions
fi
step "closing a separate ZIP lister with Workbench icon positions leaves DOpus running" $r

# Copy of a drawer out of a tar archive in a lister: the drawer and what is in
# it keep their dates and permissions. The names in dot.tar start with ./
mkdir -p "$M/xad-drawer"
drawer_copied() {
    extracted_as "$FX/source/nested" "$M/xad-drawer/nested" &&
        [[ $(stat -c '%a %Y' "$M/xad-drawer/nested") == "$(stat -c '%a %Y' "$FX/source/nested")" ]]
}
r=1
if goto_dir right "$M/xad-drawer" && goto_dir left "$FX"; then
    read -r left _ <<< "$(lister_window left)"
    before=$(windows_now)
    tar_in_left() { [[ $(xd getwindowname "$left") == 'XADopus: dot.tar' && $(windows_now) == "$before" ]]; }
    tar_left() { [[ $(xd getwindowname "$left") == "ROOT (/):"* ]]; }
    double_row "$ROW2"
    if wait_until "$(scaled 15)" tar_in_left && wait_screen "$(scaled 10)" 1; then
        click_row "$ROW1"
        click "$BUTTON_COPY"
        wait_until "$(scaled 15)" drawer_copied && parent tar_left && r=0
    fi
fi
step "Copy of a drawer out of a tar archive keeps the dates and permissions" $r \
    "($(attributes "$M/xad-drawer" | tr '\n' '|'))"

keep_original() {
    printf 'original data\n' > "$1"
    mark_original "$1"
    touch -d @1234567890 "$1"
    chmod 444 "$1"
}
original_intact() {
    [[ -f $1 && $(cat "$1") == 'original data' && $(note "$1") == original &&
       $(stat -c '%a %Y' "$1") == '444 1234567890' && $(find "${1%/*}" -mindepth 1 | wc -l) == 1 ]]
}
mkdir -p "$M/xad-conflict" "$M/xad-empty/same" "$M/xad-source"
tar -C "$M/xad-empty" -cf "$M/xad-source/drawer.tar" same
keep_original "$M/xad-conflict/same"
r=1
if goto_dir right "$M/xad-conflict" && goto_dir left "$M/xad-source"; then
    click_row "$ROW1"
    dopus_cmd "+XADExtract"
    answer_dialog o && wait_until "$(scaled 10)" no_dialog && wait_screen "$(scaled 10)" 1 &&
        original_intact "$M/xad-conflict/same" && r=0
fi
step "a drawer entry cannot change a regular file of the same name" $r

# Verify the stock filetype and selective extraction for each format.
A=$M/archive-formats
mkdir -p "$A/source/nested"
printf 'selected payload\n' > "$A/source/nested/child.txt"
printf 'unselected payload\n' > "$A/source/nested/other.txt"
for format in zip 7z tar tar.gz gz xz rar rar5; do
    mkdir -p "$A/src-$format" "$A/dst-$format"
    source=$A/src-$format
    archive=$source/item.$format
    case $format in
        tar) tar -cf "$archive" -C "$A/source" nested ;;
        tar.gz) tar -czf "$archive" -C "$A/source" nested ;;
        gz) gzip -c "$A/source/nested/child.txt" > "$archive" ;;
        xz) xz -c "$A/source/nested/child.txt" > "$archive" ;;
        # Two stored members with no explicit directory entry. RAR4 has a
        # Windows UTF-16 directory name, and RAR5 a UTF-8 file name.
        rar) base64 -d > "$archive" <<'RAR4'
UmFyIRoHAM+QcwAADQAAAAAAAADUqXQAglAAEQAAABEAAAACKzgNZwAAAVwdMDAAIAAAAHpv
bGNcY2hpbGQudHh0AACqfAHzAEIBBwGqXABjAGgAaQCqbABkAC4AdACqeAB0AHNlbGVjdGVk
IHBheWxvYWQKZJl0AIJQABMAAAATAAAAAqz2SMwAAAFcHTAwACAAAAB6b2xjXG90aGVyLnR4
dAAAqnwB8wBCAQcBqlwAbwB0AGgAqmUAcgAuAHQAqngAdAB1bnNlbGVjdGVkIHBheWxvYWQK
xD17AEAHAA==
RAR4
            ;;
        rar5) base64 -d > "$source/item 5.rar" <<'RAR5'
UmFyIRoHAQDFGjMyAwEAACkpBo8fAgIRBBGkgwIrOA1nAAEQbmVzdGVkL2NoaWxkLnR4dHNlbGVj
dGVkIHBheWxvYWQKVO8UkSICAhMEE6SDAqz2SMwAARNuZXN0ZWQvxbzDs8WCxIcudHh0dW5zZWxl
Y3RlZCBwYXlsb2FkChmyOjUDBQAA
RAR5
            ;;
        *) bsdtar -a -cf "$archive" -C "$A/source" nested ;;
    esac
done

for format in zip 7z tar tar.gz gz xz rar rar5; do
    source=$A/src-$format
    dest=$A/dst-$format
    archive=item.$format
    [[ $format == rar5 ]] && archive='item 5.rar'
    if ! goto_dir right "$dest" || ! goto_dir left "$source"; then
        step "$format: open the source and destination listers" 1
        continue
    fi
    read -r left _ <<< "$(lister_window left)"
    before=$(windows_now)
    opened_format() {
        [[ $(xd getwindowname "$left") == "XADopus: $archive" && $(windows_now) == "$before" ]]
    }
    double_row "$ROW1"
    r=1; wait_until "$(scaled 10)" opened_format && r=0
    step "$format: double-click opens in the original lister" $r
    if [[ $r != 0 ]]; then
        xd key Escape
        continue
    fi

    member=child.txt
    case $format in
        gz) ;;
        xz) member=item ;;
        *) double_row "$ROW1"; wait_screen "$(scaled 10)" 1 ;;
    esac
    click_row "$ROW1"
    click "$BUTTON_COPY"
    picked_format_member() {
        cmp -s "$A/source/nested/child.txt" "$dest/$member" &&
            [[ $(find "$dest" -mindepth 1 | wc -l) == 1 ]]
    }
    r=1; wait_until "$(scaled 15)" picked_format_member && r=0
    step "$format: Copy extracts only the selected file" $r

    returned_from_format() { [[ $(xd getwindowname "$left") == "ROOT (/):"*"src-$format" ]]; }
    r=0
    case $format in gz|xz) ;; *) parent || r=1 ;; esac
    ((r == 0)) && parent returned_from_format || r=1
    step "$format: Parent returns to the containing directory" $r
done

# Encrypted ZIP entries (ZipCrypto, AES-256): Copy asks for the password in
# a dialog of the desktop and extracts the entry; a wrong password asks
# again (AES only: ZipCrypto's one check byte lets 1 of 256 wrong ones pass)
for crypt in zipcrypt aes256; do
    source=$A/src-$crypt
    dest=$A/dst-$crypt
    mkdir -p "$source" "$dest"
    [[ $crypt == aes256 ]] && keep_original "$dest/child.txt"
    r=1
    if bsdtar --options "zip:encryption=$crypt" --passphrase 'Sekret 1' -a -cf "$source/locked.zip" \
        -C "$A/source" nested && goto_dir right "$dest" && goto_dir left "$source"; then
        read -r left _ <<< "$(lister_window left)"
        before=$(windows_now)
        opened_locked() { [[ $(xd getwindowname "$left") == "XADopus: locked.zip" && $(windows_now) == "$before" ]]; }
        double_row "$ROW1"
        if wait_until "$(scaled 10)" opened_locked; then
            double_row "$ROW1"; wait_screen "$(scaled 10)" 1
            click_row "$ROW1"
            click "$BUTTON_COPY"
            picked_locked() { cmp -s "$A/source/nested/child.txt" "$dest/child.txt"; }
            answered=0
            if [[ $crypt == aes256 ]]; then
                answer_dialog r && answer_dialog Escape && wait_until "$(scaled 10)" no_dialog &&
                    wait_screen "$(scaled 10)" 1 && original_intact "$dest/child.txt" || answered=1
                step "cancelling the password after Replace preserves the original" "$answered"
                click_row "$ROW1"
                click "$BUTTON_COPY"
                answer_dialog r && answer_dialog_text 'wrong one' || answered=1
            fi
            answer_dialog_text 'Sekret 1' || answered=1
            ((answered == 0)) && wait_until "$(scaled 15)" picked_locked && r=0
            returned_locked() { [[ $(xd getwindowname "$left") == "ROOT (/):"*"src-$crypt" ]]; }
            parent && parent returned_locked || r=1
        fi
    fi
    step "$crypt ZIP: Copy asks for the password$([[ $crypt == aes256 ]] && echo ', again after a wrong one,') and extracts the entry" $r
done

# An encrypted 7z entry, which libarchive cannot decrypt: Copy reports an
# error at once and does not ask for a password. The archive holds
# nested/child.txt with the password of the ZIP archives above
source=$A/src-locked-7z
dest=$A/dst-locked-7z
mkdir -p "$source" "$dest"
base64 -d > "$source/locked.7z" <<'LOCKED7Z'
N3q8ryccAAT9gM0PIAAAAAAAAAB6AAAAAAAAAH83gBq/GvPjTJkmop4PIJh10jQh569+oFntcxAXqOxv
jUMzPQEEBgABCSAABwsBAAIkBvEHARJTD+4JaVpkPo1AL22Tw6PBHbQBAAEADBERAAgKASs4DWcAAAUB
GQMAAAARIwBuAGUAcwB0AGUAZAAvAGMAaABpAGwAZAAuAHQAeAB0AAAAGQAUCgEAAEh7yXPq2wEVBgEA
IIC0gQAA
LOCKED7Z
r=1
if goto_dir right "$dest" && goto_dir left "$source"; then
    read -r left _ <<< "$(lister_window left)"
    before=$(windows_now)
    opened_7z() { [[ $(xd getwindowname "$left") == "XADopus: locked.7z" && $(windows_now) == "$before" ]]; }
    double_row "$ROW1"
    if wait_until "$(scaled 10)" opened_7z; then
        double_row "$ROW1"; wait_screen "$(scaled 10)" 1
        click_row "$ROW1"
        click "$BUTTON_COPY"
        # The error has the button _OK, which o answers; o in the text
        # field of a question about the password would answer nothing
        fresh=1
        answer_dialog o && pause 2 && no_dialog && alive && [[ ! -e $dest/child.txt ]] && fresh=0
        step "an encrypted 7z entry: Copy reports an error without a password prompt or partial file" $fresh
        keep_original "$dest/child.txt"
        wait_screen "$(scaled 10)" 1
        click_row "$ROW1"
        click "$BUTTON_COPY"
        answer_dialog r && answer_dialog o && pause 2 && no_dialog && alive && original_intact "$dest/child.txt" && r=0
        if ! no_dialog; then
            xd windowfocus "$(dialog_window)"; pause 0.5; xd key Escape; pause 1
        fi
        returned_7z() { [[ $(xd getwindowname "$left") == "ROOT (/):"*src-locked-7z ]]; }
        parent && parent returned_7z || r=1
    fi
fi
step "an encrypted 7z entry: Replace reports an error without asking for a password and leaves the original intact" $r

mkdir -p "$A/whole-7z"
r=1
if goto_dir right "$A/whole-7z" && goto_dir left "$A/src-7z"; then
    click_row "$ROW1"
    dopus_cmd "+XADExtract"
    extracted_7z() { diff -r "$A/source" "$A/whole-7z"; }
    wait_until "$(scaled 15)" extracted_7z && r=0
fi
step "XADExtract extracts the whole 7z archive" $r

# XAD must report an unrecognised archive before it changes the source
# lister. The error shows as a dialog of the desktop; its button "_OK"
# (AsyncRequest of the module) answers to o, the letter the label marks
mkdir -p "$A/unreadable-archive"
printf 'This file contains no archive data.\n' > "$A/unreadable-archive/broken.lha"
archive_error() { named_dialog '^Error$'; }
archive_error_gone() { ! archive_error >/dev/null; }
r=1
if goto_dir left "$A/unreadable-archive"; then
    click_row "$ROW1"
    dopus_cmd "+XADOpenInLister"
    if wait_until "$(scaled 15)" archive_error; then
        pause 1
        xd windowfocus "$(archive_error)"; pause 0.5
        xd key o
        wait_until "$(scaled 10)" archive_error_gone && showing left unreadable-archive && alive && r=0
    fi
fi
step "an unrecognised archive reports the error in a dialog; o answers its _OK" $r

finish gui-scenario
