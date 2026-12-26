#!/usr/bin/env bash
# gui-gone.sh: a lister whose directory another program deletes shows the
# nearest directory above it that still exists, as a Linux file manager does;
# before, it kept showing the files of the deleted directory, and functions on
# them did nothing; an empty directory too. The lister title ends with the
# name of the directory shown.
# A file being written shows its size while the other rows stay undrawn.
# A notification for no change the lister shows does not read the directory;
# a move into a drawer and back draws the list once each way.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
G=$TEST_WORK/gone

rm -rf "$G"; mkdir -p "$G/sub/deeper"
echo text > "$G/sub/deeper/file.txt"

# A notification for nothing the lister reads (only the access time and the
# same mode set again: inotify reports both) leaves the lister alone; before,
# each one read the whole directory again, the list emptied and filled.
# A change of a mode outside the visible rows reads
# the drawer again with no change on the screen: no empty list, no "Reading
# directory..." title, no BUSY or OFF in place of SRCE, not even for a
# moment. A new file still shows. 300 files, so that
# a reread takes long enough to show on the screen
N=$TEST_WORK/notified
rm -rf "$N"; mkdir -p "$N"
for i in $(seq -w 1 300); do echo "$i" > "$N/n$i.txt"; done
chmod 0640 "$N/n003.txt"
# A second lister: the drawer's lister is then the source and the other one
# the destination, which a busy lister hands back and forth
listers_before=$(lister_ids)
right_lister || true
r=1; goto_dir left "$N" && r=0
step "the lister shows a drawer of 300 files" $r
wait_screen "$(scaled 20)" 2
read -r -a gw <<< "$(lister_window left)" || true
lister_sum() { xwd_sum -id "${gw[0]}"; }
# pictures: the different pictures of the lister over three seconds, taken
# one after another
pictures() {
    local end=$((SECONDS + 3))
    while ((SECONDS < end)); do lister_sum; done | sort -u | wc -l
}
first=$(lister_sum)
touch -a "$N/n001.txt"; chmod "$(stat -c %a "$N/n002.txt")" "$N/n002.txt"
sums=$(pictures)
r=1; [[ $sums == 1 && $(lister_sum) == "$first" ]] && r=0
step "a change of the access time and of nothing else leaves the lister as it is" $r "($sums different pictures)"
# transitions: how often the picture changes over three seconds, pictures
# taken one after another
# Each new picture goes to $TEST_WORK/gone-pictures, kept in $SHOT_DIR when
# the step fails
transitions() {
    local end=$((SECONDS + 3)) last='' sum n=0 x h
    rm -rf "$TEST_WORK/gone-pictures"; mkdir -p "$TEST_WORK/gone-pictures"
    x=$TEST_WORK/gone-pictures/now.xwd
    while ((SECONDS < end)); do
        # the sum of xwd_sum, of a dump kept for its picture
        xwd -silent -id "${gw[0]}" > "$x" 2>/dev/null
        read -r -a h <<< "$(head -c 80 "$x" | od -An -tu4 --endian=big -w80)"
        sum=$(tail -c +$((h[0] + h[19] * 12 + 1)) "$x" | md5sum | cut -c1-8)
        if [[ $sum != "$last" ]]; then
            [[ -n $last ]] && n=$((n + 1))
            xwdtopnm < "$x" 2>/dev/null | pnmtopng > "$TEST_WORK/gone-pictures/$n-$sum.png" 2>/dev/null
        fi
        last=$sum
    done
    rm -f "$x"
    echo "$n"
}
mode=$(stat -c %a "$N/n300.txt")
chmod "$(printf '%o' $((8#$mode ^ 8#20)))" "$N/n300.txt"
changes=$(transitions)
r=1; [[ $changes == 0 && $(lister_sum) == "$first" ]] && r=0
[[ $r == 0 ]] || { mkdir -p "${SHOT_DIR:-$TEST_WORK}" && cp "$TEST_WORK"/gone-pictures/*.png "${SHOT_DIR:-$TEST_WORK}/" 2>/dev/null; }
step "a change of a mode reads the drawer without a flicker" $r "($changes changes of the picture)"
# The same once more, with the drawing counted (DAMAGE extension): the
# status row right of the selection info (command and parent gadgets, SRCE)
# is not drawn again at all, not even with the same pixels, which the
# pictures above catch only by chance. Before, each reread drew it anew
damage='?'
tab_damage='?'
tab_left=
if [[ -x ${DAMAGE_WATCH:-} ]]; then
    # The scrollbar theme moves the button. Find the first pixel of its
    # fill below the top edge, then include its one-pixel left border.
    # The preceding column's right border is drawn on every reread.
    for ((x = gw[3] - 50; x <= gw[3] - 36; ++x)); do
        if [[ $(pixel $((gw[1] + x)) $((ROW1 - 20))) == b7bcc0 ]]; then
            tab_left=$((x - 1))
            break
        fi
    done
    if [[ -n $tab_left ]]; then
        "$DAMAGE_WATCH" "${gw[0]}" "$(scaled 3)" "$tab_left" $((ROW1 - gw[2] - 25)) 22 20 > "$TEST_WORK/gone-tab.txt" &
        tab_watcher=$!
    fi
    "$DAMAGE_WATCH" "${gw[0]}" "$(scaled 3)" $((gw[3] - 110)) 28 90 24 > "$TEST_WORK/gone-damage.txt" &
    watcher=$!
    wait_until 5 grep -q '^ready' "$TEST_WORK/gone-damage.txt"
    [[ -z $tab_left ]] || wait_until 5 grep -q '^ready' "$TEST_WORK/gone-tab.txt"
    chmod "$mode" "$N/n300.txt"
    wait "$watcher"
    damage=$(sed -n 's/^damage //p' "$TEST_WORK/gone-damage.txt")
    if [[ -n $tab_left ]]; then
        wait "$tab_watcher"
        tab_damage=$(sed -n 's/^damage //p' "$TEST_WORK/gone-tab.txt")
        echo "left $tab_left" >> "$TEST_WORK/gone-tab.txt"
    fi
fi
r=1; [[ $damage == 0 ]] && r=0
step "a reread for a change of a mode leaves the status of the lister undrawn" $r "($damage drawings: $(grep -c '^rect' "$TEST_WORK/gone-damage.txt" 2>/dev/null) rectangles)"
r=1; [[ $tab_damage == 0 ]] && r=0
step "a reread leaves the collapsed preview button undrawn" $r "(left edge ${tab_left:-not found}, $tab_damage drawings)"
# Group changes in a visible row must update the Linux permission column.
first=$(lister_sum)
changed() { [[ $(lister_sum) != "$first" ]]; }
chmod 0660 "$N/n003.txt"
r=1; wait_until "$(scaled 10)" changed && listing | grep -E '^n003[.]txt .*rw-rw----' >/dev/null && r=0
step "a visible mode change updates the group permissions" $r
first=$(lister_sum)
echo new > "$N/a-new.txt"
r=1; wait_until "$(scaled 10)" changed && r=0
step "a new file in the drawer still shows" $r

# A writer keeps the same file open. The list shows its size meanwhile,
# draws no other row for it, and accepts a right click. 1000 bytes first: the
# size keeps its four digits and so its column. A drawer of its own, shown
# from the top: only the files in view are followed
W=$TEST_WORK/written
rm -rf "$W"; mkdir -p "$W"
for i in $(seq -w 1 30); do echo "$i" > "$W/n$i.txt"; done
head -c 1000 /dev/zero > "$W/a-new.txt"
size_of() { listing | awk -v n="$1" '$1 == n { gsub(/[.,]/, "", $2); print $2 }'; }
shows_size() { [[ $(size_of "$1") == "$2" ]]; }
larger_than() { local n; n=$(size_of a-new.txt); [[ $n =~ ^[0-9]+$ ]] && ((n > $1)); }
r=1; goto_dir left "$W" && wait_until "$(scaled 10)" shows_size a-new.txt 1000 && r=0
step "the lister shows a file of 1000 bytes" $r
wait_screen "$(scaled 20)" 1
grow_file() {
    while [[ -e $TEST_WORK/writing ]] && ((SECONDS < end)); do
        printf x
        sleep 0.04
    done >> "$W/a-new.txt"
}
touch "$TEST_WORK/writing"
end=$((SECONDS + $(scaled 120)))
grow_file & writer=$!
pause 1
# row_drawings <name> <seconds> <first row> <rows>: starts to count the
# drawings of whole rows of the list; row_count <name> prints them
row_height=$((ROW2 - ROW1))
row_drawings() {
    local top=$((ROW1 - gw[2] - row_height / 2 + $3 * row_height))
    "$DAMAGE_WATCH" "${gw[0]}" "$(scaled "$2")" 0 $((top - 2)) "${gw[3]}" $(($4 * row_height + 4)) \
        > "$TEST_WORK/gone-$1.txt"
}
row_count() { sed -n 's/^damage //p' "$TEST_WORK/gone-$1.txt"; }
row_damage='?'
rest_damage='?'
if [[ -x ${DAMAGE_WATCH:-} ]]; then
    row_drawings row 4 0 1 & row_watcher=$!
    row_drawings rest 4 1 10 & rest_watcher=$!
    wait "$row_watcher" "$rest_watcher"
    row_damage=$(row_count row)
    rest_damage=$(row_count rest)
fi
r=1; [[ $row_damage =~ ^[0-9]+$ ]] && ((row_damage > 0)) && r=0
step "the row of a file being written is drawn during the write" $r "($row_damage drawings)"
r=1; [[ $rest_damage == 0 ]] && r=0
step "continuous writes to a file leave the other rows undrawn" $r "($rest_damage drawings)"
earlier=$(size_of a-new.txt)
r=1; [[ $earlier =~ ^[0-9]+$ ]] && wait_until "$(scaled 10)" larger_than "$earlier" &&
    kill -0 "$writer" 2>/dev/null && r=0
step "the size of a file grows in the lister during the write" $r "(from ${earlier:-no result})"
before=$(windows_now)
xd mousemove "$LIST_X" "$ROW2" click 3
file_menu() { [[ -n $(new_windows "$before") ]]; }
r=1; wait_until "$(scaled 3)" file_menu && r=0
step "a file menu opens while another file is growing" $r
[[ $r == 0 ]] && xd key Escape
pause 1
# A size of more digits than the column has room for: the columns after it
# move in every row
wide_damage='?'
if [[ -x ${DAMAGE_WATCH:-} ]]; then
    row_drawings wide 4 1 10 & wide_watcher=$!
    wait_until 5 grep -q '^ready' "$TEST_WORK/gone-wide.txt"
fi
head -c 5000000 /dev/zero >> "$W/a-new.txt"
if [[ -n ${wide_watcher:-} ]]; then
    wait "$wide_watcher"
    wide_damage=$(row_count wide)
fi
r=1; [[ $wide_damage =~ ^[0-9]+$ ]] && ((wide_damage >= 10)) && wait_until "$(scaled 10)" larger_than 5000000 &&
    kill -0 "$writer" 2>/dev/null && r=0
step "a larger size gets room in all rows during the write" $r "($(size_of a-new.txt) bytes, $wide_damage drawings)"
echo more > "$W/z-other.txt"
r=1; wait_until "$(scaled 10)" shows_size z-other.txt 5 && kill -0 "$writer" 2>/dev/null && r=0
step "a new file shows even while another file is growing" $r
rm -f "$TEST_WORK/writing"
wait "$writer"
size=$(stat -c %s "$W/a-new.txt")
r=1; wait_until "$(scaled 15)" shows_size a-new.txt "$size" && r=0
step "the lister shows the final size after the writer stops" $r "(expected $size bytes, saw $(size_of a-new.txt))"
close_new_listers "$listers_before"
wait_screen "$(scaled 20)" 2
setpath left "$(aros_path "$G/sub/deeper")"
wait_screen "$(scaled 20)" 1
r=1; showing left deeper && r=0
step "the lister shows the directory" $r "($(lister_title left))"

# two levels go at once
rm -rf "$G/sub"
r=1; wait_until "$(scaled 15)" showing left gone && r=0
step "after the directory is deleted, the lister shows the nearest one above it" $r "($(lister_title left))"

# An empty directory: no entry in it changes, and the lister has it open,
# so only its parent hears at once that it was deleted (AxRT 093)
mkdir -p "$G/empty"
r=1
if goto_dir left "$G/empty"; then
    wait_screen "$(scaled 20)" 1
    rmdir "$G/empty"
    wait_until "$(scaled 15)" showing left gone && r=0
fi
step "after an empty directory is deleted, the lister shows the one above it" $r "($(lister_title left))"

# Into a drawer and back while both get changes the lister does not show
# (access time, the same mode): the list is drawn once for each move and not
# again. Before, a change in the drawer just left read the new one once more,
# and each change read the drawer again: two or three redraws per move. The
# drawing of the list counted with the DAMAGE extension, a redraw being a run
# of at least 50 rectangles with no gap of 300 ms
NAV=$TEST_WORK/nav
rm -rf "$NAV"; mkdir -p "$NAV/inner"
for i in $(seq -w 1 40); do echo "$i" > "$NAV/z$i.txt"; echo "$i" > "$NAV/inner/i$i.txt"; done
redraws() {
    awk '/^rect/ { if (n && $6 - last > 300) { if (c >= 50) k++; c = 0 } c++; n++; last = $6 }
        END { if (c >= 50) k++; print k + 0 }' "$1"
}
moves='?'
if [[ -x ${DAMAGE_WATCH:-} ]] && goto_dir left "$NAV"; then
    wait_screen "$(scaled 20)" 2
    read -r -a gw <<< "$(lister_window left)" || true
    moves=''
    if [[ ${#gw[@]} == 5 ]]; then
        # the file list: below the status row, left of the slider, above the
        # path field
        "$DAMAGE_WATCH" "${gw[0]}" "$(scaled 12)" 0 33 $((gw[3] - 20)) $((gw[4] - 93)) > "$TEST_WORK/nav-damage.txt" &
        watcher=$!
        wait_until 5 grep -q '^ready' "$TEST_WORK/nav-damage.txt"
        touch -a "$NAV/z01.txt"
        xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 100 1
        wait_until "$(scaled 10)" showing left inner && moves+=in
        pause 1
        touch -a "$NAV/inner/i01.txt"; chmod "$(stat -c %a "$NAV/inner/i02.txt")" "$NAV/inner/i02.txt"
        pause 2
        touch -a "$NAV/inner/i03.txt"
        click "754 116"
        wait_until "$(scaled 10)" showing left nav && moves+=,back
        pause 1
        touch -a "$NAV/z02.txt"; chmod "$(stat -c %a "$NAV/z03.txt")" "$NAV/z03.txt"
        wait "$watcher"
    fi
fi
n='?'; [[ $moves == in,back ]] && n=$(redraws "$TEST_WORK/nav-damage.txt")
r=1; [[ $n == 2 ]] && r=0
step "into a drawer and back, with changes that show nothing: the list is drawn once per move" $r "($n redraws, moves: $moves)"

# A lister that opens while another reads its directory again after a change
# outside: one of them is the source, the other the destination. Before, the
# reading lister put its SRCE aside while busy, found the new lister the
# source when done and stayed OFF; Copy then asked for a destination.
# 6000 files, so that the reread is still going when the new lister opens
# lister_role <left|right>: SRCE, DEST or OFF, from the colour of the status
# field (green, red, the colour of the window) right of the parent gadget
lister_role() {
    local g rgb
    read -r -a g <<< "$(lister_window "$1")" || return 1
    [[ ${#g[@]} == 5 ]] || return 1
    # Sample the fill above the letters. The left edge at width - 66 can
    # land on the black border when the slider is wider.
    rgb=$(xwd -silent -id "${g[0]}" 2>/dev/null | xwdtopnm 2>/dev/null |
        pnmcut -left $((g[3] - 49)) -top 33 -width 1 -height 1 2>/dev/null | pnmtoplainpnm 2>/dev/null | tail -n 1)
    awk -v rgb="$rgb" 'BEGIN { split(rgb, c, " ")
        if (c[2] > c[1] + 40) r = "SRCE"; else if (c[1] > c[2] + 40) r = "DEST"; else r = "OFF"
        printf "%s(%s)", r, rgb }'
}
R=$TEST_WORK/race
rm -rf "$R"; mkdir -p "$R"
(cd "$R" && seq -w 1 6000 | sed 's/^/r/; s/$/.txt/' | xargs touch)
roles='?'
if goto_dir left "$R"; then
    wait_screen "$(scaled 30)" 2
    listers_before=$(lister_ids)
    touch -m -d '2001-01-01 00:00' "$R/r0001.txt"
    # the read starts 0.9 s after the last change of a file
    pause 1.1
    if lister_window right > /dev/null; then
        xd mousemove 1100 600 click --repeat 2 --delay 200 1
    else
        # Without gui-scenario the desktop double-click would open the
        # device list. Only a directory can become the destination.
        xd mousemove 1100 600 click 1
        remote_cmd "ScanDir $(aros_path "$G") NEW"
    fi
    if wait_until "$(scaled 10)" lister_window right > /dev/null; then
        wait_screen "$(scaled 40)" 3
        roles="$(lister_role left) $(lister_role right)"
    fi
fi
r=1; [[ $roles == SRCE*" "DEST* || $roles == DEST*" "SRCE* ]] && r=0
step "a lister opened during a reread of another: one is the source, one the destination" $r "($roles)"
close_new_listers "$listers_before"

finish gui-gone
