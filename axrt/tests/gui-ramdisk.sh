#!/usr/bin/env bash
# gui-ramdisk.sh: RAM Disk: is a directory of the host that Linux programs
# share (run-tests.sh: AXRT_RAM_DIR). A file copied from a lister to RAM
# Disk: lands in that directory, so does a file sent there by Copy in its
# pop-up menu (after the places), a file a Linux program writes there shows in
# a lister of RAM Disk:, and a double-click opens each of them with xdg-open
# on its host path, in its drawer (run-tests.sh records xdg-open in
# $TEST_WORK/xdg-open.log as "<working directory>|<arguments>"). At the
# end the listers leave the drawer of the test in RAM Disk: and it goes.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
: "${AXRT_RAM_DIR:?AXRT_RAM_DIR is not set}"
M=$TEST_WORK/ramdisk
R=$AXRT_RAM_DIR/s12
OPENED=$TEST_WORK/xdg-open.log

rm -rf "$M" "$R"
mkdir -p "$M" "$R"
echo "a note for the RAM Disk" > "$M/r-note.txt"


setpath right "RAM Disk:s12/" && setpath left "$(aros_path "$M")/"
wait_until "$(scaled 30)" showing left ramdisk
wait_screen "$(scaled 20)" 1
click "$BUTTON_ALL"
pause 1
click "$BUTTON_COPY"
copied() { cmp -s "$M/r-note.txt" "$R/r-note.txt"; }
r=1; wait_until "$(scaled 30)" copied && r=0
step "a file copied to RAM Disk: is in the host directory" $r "$(ls "$R" 2>/dev/null | tr '\n' ' ')"

# Copy in the pop-up menu of a file offers the places of the device list,
# then RAM Disk: (Program/backdrop_popup.c), and no DF0:. "to Desktop" and
# "to other..." stay the last two items, so RAM: is the third from the end.
# The places are those of the account (HOME: is its home directory, not the
# HOME of the tests): HOME and at least two XDG directories, so Copy has
# more items than RAM:, DF0:, Desktop and other... of the classic menu. The
# test copies to RAM: only. Open With (the program of the type and
# Other...) is the first item with a submenu, Copy the second.
shot=$TEST_WORK/ramdisk.xwd
popup_shown_after() { [[ -n $(new_windows "$1") ]]; }
copy_items=0
copy_to_ram_by_menu() {
    local before menu sub="" subs=0 y b2 i n top bottom X Y WIDTH HEIGHT
    local -a items=()
    before=$(windows_now)
    xd mousemove "$LIST_X" "$ROW1"; pause 0.3; xd mousedown 3
    if wait_until "$(scaled 5)" popup_shown_after "$before"; then
        menu=$(new_windows "$before" | head -n 1)
        eval "$(window_shell "$menu")"
        # each 16-pixel item gets a stop; a submenu may take a moment
        for ((y = 8; y < HEIGHT && subs < 2; y += 12)); do
            b2=$(windows_now)
            xd mousemove --window "$menu" 48 "$y"
            for ((i = 0; i < 6; i++)); do
                pause 0.2
                sub=$(new_windows "$b2" | head -n 1)
                [[ -n $sub ]] && break
            done
            [[ -n $sub ]] && subs=$((subs + 1))
        done
    fi
    # the items are the lines of text in the left half of the submenu, away
    # from its edges and shadow
    if ((subs == 2)) && xwd -id "$sub" -silent > "$shot"; then
        eval "$(window_shell "$sub")"
        mapfile -t items < <("$XWDLINES" "$shot" 8 4 $((WIDTH / 2 - 8)) $((HEIGHT - 10)) pos)
        copy_items=${#items[@]}
        n=$((copy_items - 3))
        if ((n >= 0)); then
            read -r top bottom <<< "${items[n]}"
            xd mousemove --window "$sub" 40 $(((top + bottom) / 2)); pause 0.6
            xd mouseup 3
            return 0
        fi
    fi
    xd mousemove 640 790; pause 0.3; xd mouseup 3
    return 1
}
rm -f "$AXRT_RAM_DIR/r-note.txt"
in_ram() { cmp -s "$M/r-note.txt" "$AXRT_RAM_DIR/r-note.txt"; }
r=1; copy_to_ram_by_menu && wait_until "$(scaled 30)" in_ram && r=0
pause 1
places=1; ((copy_items >= 6)) && places=0
step "Copy in the menu of a file lists the places of the device list" $places "($copy_items items)"
step "the item before to Desktop copies to RAM Disk: (no DF0:)" $r
rm -f "$AXRT_RAM_DIR/r-note.txt"

# rows: l-linux.txt (written by Linux), r-note.txt (the copy)
echo "written by a Linux program" > "$R/l-linux.txt"
setpath left "RAM Disk:s12/"
wait_until "$(scaled 30)" showing left s12
wait_screen "$(scaled 20)" 1
for y in "$ROW1" "$ROW2"; do
    xd mousemove "$LIST_X" "$y" click --repeat 2 --delay 120 1
    pause 1.5
done
opened() { grep -qxF "$R|$R/$1" "$OPENED"; }
r=1; wait_until "$(scaled 10)" opened l-linux.txt && r=0
step "a file a Linux program wrote to RAM Disk: shows and opens" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"
r=1; wait_until "$(scaled 10)" opened r-note.txt && r=0
step "the copy opens with xdg-open on its host path" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"

# away from s12 before it goes: RAM Disk: keeps only what the later parts
# expect (the fonts part counts the rows of its own files there)
setpath right "RAM Disk:" && setpath left "RAM Disk:"
wait_screen "$(scaled 10)" 1
rm -rf "$R" "$M"

finish gui-ramdisk
