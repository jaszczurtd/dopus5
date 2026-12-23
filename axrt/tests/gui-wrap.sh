#!/usr/bin/env bash
# gui-wrap.sh: long names break into rows in the name column of a lister
# (Program/lister_show.c, dirlist_scroll.c; at most 3 rows, the last one
# ending in "..."), after gui-scenario.sh. Rows are read back through Print
# (the lp of run-tests.sh records the file it gets in $TEST_WORK/lp.log):
# a click on the second row of a broken name selects that entry; a name
# longer than three rows takes exactly three, also one with no place to
# break (it breaks where the column ends); End (of a PC keyboard) scrolls
# to the last row of the last entry, Home, Page Down and Page Up as well; the other columns fit beside the name column, so there
# is nothing to scroll sideways. Name rows in the Environment
# (Lister Display) sets the number of rows. A name is edited in one row
# (the middle button on any row of the entry), then breaks into rows again.
# Sizes in units (Lister Display) shows the Size column in KB, MB, GB, TB.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/wrap

long_b="b-this-file-name-is-longer-than-the-name-column.txt"
long_c="c-$(printf 'very-long-name-part-%02d-' $(seq 1 3))and-more-text-end.txt"   # 92 characters
long_z="z-the-last-entry-has-a-long-name-in-two-rows-or-more.txt"
rm -rf "$W"; mkdir -p "$W/dir"
for f in a-short.txt "$long_b" "$long_c" "$long_z"; do echo x > "$W/$f"; done
for n in $(seq -w 0 69); do echo x > "$W/m-$n.txt"; done

# row_entry <row from the top of the list>: the file a click on that row
# selects, as Print hands it to lp (empty: none)
row_entry() { printed_entry "$LIST_X" $((ROW1 + $1 * ROW_STEP)); }

r=1
goto_dir left "$W" && r=0
step "the lister shows the drawer of long names" $r
wait_screen "$(scaled 20)" 2

# rows 0 (dir) and 1 (a-short.txt), then the rows of b-...
e2=$(row_entry 2); e3=$(row_entry 3)
r=1; [[ $e2 == "$long_b" && $e3 == "$long_b" ]] && r=0
step "a click on the second row of a broken name selects that entry" $r "(row 2: ${e2:-none}, row 3: ${e3:-none})"

# b-... takes 2 or 3 rows; c-... (12 parts) takes exactly 3, then m-00
e4=$(row_entry 4)
rb=2; [[ $e4 == "$long_b" ]] && rb=3
c_first=$((2 + rb))
ec=$(row_entry $((c_first + 2))); em=$(row_entry $((c_first + 3)))
r=1; [[ $ec == "$long_c" && $em == m-00.txt ]] && r=0
step "a name longer than three rows takes three (the last ends in ...)" $r \
    "(b $rb rows; row $((c_first + 2)): ${ec:-none}, row $((c_first + 3)): ${em:-none})"

# End must put z-... at the last full row above the path field. Use the
# lister bounds to find that row so pixels from other windows cannot count.
left_accepts_keys() {
    local focus
    focus=$(xd getwindowfocus -f 2>/dev/null) || return 1
    [[ $focus == "$1" ]] && return 0
    # PointerRoot (1) and the root window route keys to the window under the pointer.
    if [[ $focus == 1 || $focus == "$2" ]]; then
        [[ $(xd getmouselocation --shell | sed -n 's/^WINDOW=//p') == "$1" ]]
    else
        [[ $(xd getwindowfocus 2>/dev/null) == "$1" ]]
    fi
}
root_window=$(xwininfo -root | awk '/^xwininfo: Window id:/ { print $4; exit }')
if read -r lw _ ly _ lheight <<< "$(lister_window left)" && [[ -n $lw ]] &&
    xd windowraise "$lw" && activate_lister left &&
    wait_until "$(scaled 10)" left_accepts_keys "$lw" "$((root_window))"; then
    top=$((ROW1 - ROW_STEP / 2))
    rows=$(((ly + lheight - 45 - top) / ROW_STEP))
    xd key End; wait_screen "$(scaled 10)" 1
    el=$(row_entry $((rows - 1)))
    r=1; [[ $el == "$long_z" ]] && r=0
    step "End scrolls to the last row of the last entry" $r "(row $rows: ${el:-none})"
else
    step "test setup gives the left lister keyboard focus before End" 1
fi

# Environment, Lister Display, Name rows (Alt+N): 1 row per name, saved
# without pressing Enter; then 3 again. name_rows <rows> <key that closes
# the editor>
name_rows() {
    gtk_env_open || return 1
    xd key alt+n ctrl+a; xd type "$1"; pause 0.5
    xd key "$2"
    wait_until "$(scaled 20)" no_env_editor && pause 3 && wait_screen "$(scaled 20)" 2 || return 1
    # back to the top of the list (Home of a PC keyboard)
    click_row "$ROW1"; pause 0.5; xd key Home; wait_screen "$(scaled 10)" 1
}
r=1
if name_rows 1 alt+s; then
    e3=$(row_entry 3)
    [[ $e3 == "$long_c" ]] && r=0
fi
step "Save takes Name rows without Enter: every name in one row" $r "(row 3: ${e3:-none})"
r=1; name_rows 3 alt+u && e3=$(row_entry 3) && [[ $e3 == "$long_b" ]] && r=0
step "and 3 again: the names break into rows" $r "(row 3: ${e3:-none})"

# Page Down and Page Up of a PC keyboard (AROS raw keys 0x49, 0x48): a page
# down, then back to the top (the lister active first, a click on its title)
read -r lw lx ly _ _ <<< "$(lister_window left)" || true
xd mousemove $((lx + 150)) $((ly + 12)) click 1; pause 0.5
xd key Next; wait_screen "$(scaled 10)" 1
e1=$(row_entry 1)
xd mousemove $((lx + 150)) $((ly + 12)) click 1; pause 0.5
xd key Prior; wait_screen "$(scaled 10)" 1
e1b=$(row_entry 1)
r=1; [[ -n $e1 && $e1 != a-short.txt && $e1b == a-short.txt ]] && r=0
step "Page Down and Page Up of a PC keyboard scroll the list by a page" $r "(row 1 after Page Down: ${e1:-none}, after Page Up: ${e1b:-none})"

# in-place edit (middle button) on the second row of b-...: that entry, its
# name in one row while it is edited; after Return the file has the new name
# and the names break into rows again
click "$BUTTON_NONE"; pause 0.5
# the lister active first (a click on its title bar): the keys go to it
read -r lw lx ly _ _ <<< "$(lister_window left)" || true
xd mousemove $((lx + 150)) $((ly + 12)) click 1; pause 0.5
xd mousemove "$LIST_X" $((ROW1 + 3 * ROW_STEP)) click 2; pause 1
xd key shift+Right; xd type X; xd key Return; pause 2
wait_screen "$(scaled 10)" 1
r=1; [[ -f $W/${long_b}X ]] && r=0
b_files=("$W"/b-*)
step "the middle button on the second row of a broken name edits that entry" $r "(${#b_files[@]} b- files)"
e3=$(row_entry 3)
r=1; [[ $e3 == "${long_b}X" ]] && r=0
step "after the edit the name breaks into rows again" $r "(row 3: ${e3:-none})"

# nothing to scroll sideways: Ctrl+Right (to the right end of the list)
# leaves the lister as it is. Active before its picture (a click on its
# title bar)
xd mousemove $((lx + 150)) $((ly + 12)) click 1; pause 0.5
wait_screen "$(scaled 5)" 1
before=$(xwd_sum -id "$lw")
xd key ctrl+Right; pause 1
wait_screen "$(scaled 5)" 1
r=1; [[ $(xwd_sum -id "$lw") == "$before" ]] && r=0
step "the columns fit beside the name column: nothing to scroll horizontally" $r
xd key ctrl+Left; pause 0.5

click "$BUTTON_NONE"

# Measure the distance between the ink of two identically shaped names.
# This also checks the geometry of a lister that was already open.
S=$TEST_WORK/row-spacing
shot=$TEST_WORK/wrap.xwd
mkdir -p "$S"
for f in HHHHA HHHHB HHHHC; do echo x > "$S/$f"; done
row_pitch() {
    local x
    read -r _ x _ <<< "$(lister_window left)" || return 1
    xwd -root -silent > "$shot" || return 1
    # The column-title border may also show up above the three names. The
    # names begin after the column of the file icons (as wide as a row, 16
    # pixels at most here, and six clear pixels), which the ink leaves out.
    "$XWDLINES" "$shot" $((x + 30)) $((ROW1 - 6)) 30 74 pos |
        awk '{ first = second; second = last; last = $1 }
             END { if (NR < 3 || last - second != second - first) exit 1; print last - second }'
}
# row_spacing <pixels> <key that closes the editor>: Row spacing (px) of
# Lister Display, which has no key (S is the key of Save): the search shows
# its row first, a click goes into its number
row_spacing() {
    gtk_env_open || return 1
    gtk_env_find "row spacing"
    xd mousemove $((X + 265)) $((Y + 81)) click 1; pause 0.3
    xd key ctrl+a; xd type "$1"; pause 0.5
    xd key "$2"
    wait_until "$(scaled 20)" no_env_editor && pause 3 && wait_screen "$(scaled 20)" 2
}

r=1; goto_dir left "$S" && wait_screen "$(scaled 10)" 1 && pitch=$(row_pitch) && [[ $pitch == 10 ]] && r=0
step "an old environment uses the default two pixels of row spacing" $r "(${pitch:-?} pixels per row)"
r=1; row_spacing 8 alt+s && pitch=$(row_pitch) && [[ $pitch == 16 ]] && r=0
step "Save applies eight pixels of row spacing without Enter" $r "(${pitch:-?} pixels per row)"

# Rows of 16 pixels are twice as high as topaz 8, whose text sits in their
# middle. The date of a name in two rows (30 characters break where the
# column ends) is in the middle of both rows, drawn in part in each: its
# ink is as high as the date of a name in one row. The strip lies in the
# Date column, left of Access; the last two lines of ink are the dates.
T=$TEST_WORK/two-rows
rm -rf "$T"; mkdir -p "$T"
echo x > "$T/a$(printf '%029d' 0)"; echo x > "$T/b"
date_heights() {
    local x w
    read -r _ x _ w _ <<< "$(lister_window left)" || return 1
    xwd -root -silent > "$shot" || return 1
    "$XWDLINES" "$shot" $((x + w - 200)) $((ROW1 - 6)) 80 74 pos |
        awk '{ h[NR] = $2 - $1 + 1 } END { if (NR < 2) exit 1; print h[NR - 1], h[NR] }'
}
r=1; heights=
if goto_dir left "$T" && wait_screen "$(scaled 10)" 1 && heights=$(date_heights); then
    read -r two one <<< "$heights"
    ((two == one)) && r=0
fi
step "the date of a name in two rows is whole between them" $r "(${heights:-?} pixels of ink, two rows and one)"
goto_dir left "$S" && wait_screen "$(scaled 10)" 1
r=1; row_spacing 0 alt+u && pitch=$(row_pitch) && [[ $pitch == 8 ]] && r=0
step "Use applies zero spacing to the open lister" $r "(${pitch:-?} pixels per row)"
env_file=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
dopus_cmd "+LoadEnvironment $(aros_path "$env_file")"
r=1; goto_dir left "$S" && wait_screen "$(scaled 10)" 1 && pitch=$(row_pitch) && [[ $pitch == 16 ]] && r=0
step "loading the environment restores the saved row spacing" $r "(${pitch:-?} pixels per row)"
r=1; row_spacing 2 alt+s && pitch=$(row_pitch) && [[ $pitch == 10 ]] && r=0
step "restoring the default returns to ten pixels per row" $r "(${pitch:-?} pixels per row)"

# An ASCII parent lets the test navigate with the mouse into a UTF-8
# directory. Check the window title and select a wrapped UTF-8 filename.
U=$TEST_WORK/utf8-list
# the en dash as bytes: the pre-commit hook turns the character into '-'
dash=$'\xe2\x80\x93'
udir="część $dash sieć"
uname="Szkolenie techniczne samochodowe sieci informatyczne $dash część1.mp4"
mkdir -p "$U/$udir"
touch "$U/$udir/$uname"
r=1
if goto_dir left "$U"; then
    read -r lw _ <<< "$(lister_window left)"
    xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
    wait_until "$(scaled 10)" showing left "$udir" && r=0
fi
step "the X11 lister title preserves the UTF-8 directory name" $r "($(lister_title left))"
r=1
if showing left "$udir" && wait_screen "$(scaled 10)" 1; then
    [[ $(row_entry 1) == "$uname" ]] && r=0
fi
step "a click on a wrapped UTF-8 row selects the exact Linux filename" $r

# A name with no place to break (120 zeros) breaks where the column ends:
# three rows, then the next entry, nothing to scroll sideways
Z=$TEST_WORK/wrap-zeros
zeros=$(printf '%0120d' 0)
rm -rf "$Z"; mkdir -p "$Z"; echo x > "$Z/$zeros"; echo x > "$Z/after.txt"
r=1
if goto_dir left "$Z" && wait_screen "$(scaled 10)" 1; then
    z1=$(row_entry 1); z2=$(row_entry 2); z3=$(row_entry 3)
    [[ $z1 == "$zeros" && $z2 == "$zeros" && $z3 == after.txt ]] && r=0
fi
step "a name without a place to break takes three rows" $r "(rows 1-3: ${z1:-none}, ${z2:-none}, ${z3:-none})"
click "$BUTTON_NONE"
read -r -a zg <<< "$(lister_window left)" || true
r=1
if [[ ${#zg[@]} == 5 ]]; then
    xd mousemove $((zg[1] + 150)) $((zg[2] + 12)) click 1; pause 0.5
    wait_screen "$(scaled 5)" 1
    before=$(xwd_sum -id "${zg[0]}")
    xd key ctrl+Right; pause 1
    wait_screen "$(scaled 5)" 1
    [[ $(xwd_sum -id "${zg[0]}") == "$before" ]] && r=0
    xd key ctrl+Left; pause 0.5
fi
step "and leaves nothing to scroll horizontally" $r

# Environment, Lister Display, Sizes in units (beside Row spacing): the Size
# column in KB, MB, GB, TB of 1024 bytes, as PrintDir lists the drawer
# (sparse files); off again: bytes
Z=$TEST_WORK/size-units
rm -rf "$Z"; mkdir -p "$Z"
printf '%0512d' 0 > "$Z/a-512"
sizes_made=0
for s in b-2.6M:2726297 c-1M:1048575 d-1.5G:1610612736 e-2T:2199023255552; do
    truncate -s "${s#*:}" "$Z/${s%%:*}" || sizes_made=1
done
# size_units: Sizes in units (Lister Display) over and Use; it has no key
# (U is the key of Use), the search shows its row
size_units() {
    gtk_env_open || return 1
    gtk_env_find "sizes in units"
    gtk_env_first_row
    xd key alt+u
    wait_until "$(scaled 20)" no_env_editor
}
# size_of <file>: its Size column in a PrintDir listing of the drawer
listing() {
    : > "$TEST_WORK/lp.out"
    click "$BUTTON_NONE"; pause 0.5
    dopus_cmd "+PrintDir"
    wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out"
}
size_of() { awk -v f="$1" '$1 == f { print $2; exit }' "$TEST_WORK/lp.out"; }
r=1
if [[ $sizes_made == 0 ]] && goto_dir left "$Z" && wait_screen "$(scaled 10)" 1 && listing; then
    [[ $(size_of b-2.6M | tr -dc 0-9) == 2726297 ]] && r=0
fi
step "the Size column shows bytes" $r "(b-2.6M: $(size_of b-2.6M))"
r=1
if size_units && pause 2 && listing; then
    [[ $(size_of a-512) == 512B && $(size_of b-2.6M) =~ ^2[.,]6MB$ && $(size_of c-1M) == 1MB &&
        $(size_of d-1.5G) =~ ^1[.,]5GB$ && $(size_of e-2T) == 2TB ]] && r=0
fi
step "Sizes in units shows 512B, 2.6MB, 1MB (not 1024KB), 1.5GB and 2TB" $r \
    "($(for f in a-512 b-2.6M c-1M d-1.5G e-2T; do printf '%s ' "$(size_of $f)"; done))"
r=1
if size_units && pause 2 && listing; then
    [[ $(size_of e-2T | tr -dc 0-9) == 2199023255552 ]] && r=0
fi
step "and off again: bytes" $r "(e-2T: $(size_of e-2T))"
# away from the drawer before it goes (the lister would show the drawer
# above it, under its device name)
goto_dir left "$W"
rm -rf "$Z"

# Resize by less than one row at a time. Find a new band of ink shorter
# than the preceding name, at the same row pitch. It must also be clickable.
partial_row() (
    local win x y w h i bands row py result
    P=$TEST_WORK/partial-row
    mkdir -p "$P"
    # One line per file even when Access leaves a narrow Name column.
    # A wrapped suffix would make the band number differ from the file number.
    for i in $(seq -w 0 79); do echo x > "$P/HHH$i"; done
    goto_dir left "$P" && wait_screen "$(scaled 10)" 1 || return 1
    read -r win x y w h <<< "$(lister_window left)"
    [[ -n $win ]] || return 1
    trap 'xd windowsize "$win" "$w" "$h"; pause 1' EXIT
    for ((i = 1; i <= ROW_STEP; ++i)); do
        xd windowsize --sync "$win" "$w" "$((h + i))" || return 1
        pause 0.4
        xwd -root -silent > "$shot" || return 1
        # the names, after the column of the file icons
        bands=$("$XWDLINES" "$shot" $((x + 30)) $((ROW1 - 4)) 24 $((y + h + i - ROW1 - 12)) pos) || return 1
        read -r row py <<< "$(awk -v pitch="$ROW_STEP" '
            NR == 1 { top = $1; height = $2 - $1 }
            $1 == top + (NR - 1) * pitch && $2 - $1 < height && NR > 6 {
                print NR - 1, $1; exit
            }' <<< "$bands")"
        [[ -n $row ]] || continue
        result=$(printed_entry "$LIST_X" "$py")
        [[ $result == "$(printf 'HHH%02d' "$row")" ]] && return 0
    done
    return 1
)
r=1; partial_row && r=0
step "an incompletely visible row shows clipped text and selects its file" $r

# Give each fixture the same icon; the only differences in its label are
# the middle of the name, or the suffix. This compares the visible pixels.
labels=$TEST_WORK/label-lines
label_start="Bardzo długa nazwa "
label_middle=$(printf 'żółć%.0s' {1..18})
label_name="${label_start}${label_middle}gdzieśtam.jpg"
theme_dir=${XDG_DATA_DIRS%%:*}/icons/hicolor/48x48/mimetypes
label_fixture() {
    local folder=$labels/$1 name=$2
    mkdir -p "$folder"
    if [[ $3 == ACTION ]]; then mkdir "$folder/$name"; else touch "$folder/$name"; fi
    cp "$theme_dir/image-x-generic.png" "$folder/$name.info"
}
label_fixture label-file "$label_name" ICON
label_fixture label-middle "${label_start}${label_middle//ż/ź}gdzieśtam.jpg" ICON
label_fixture label-suffix "${label_start}${label_middle}gdzieśtam.png" ICON
label_fixture label-drawer "${label_start}${label_middle}gdzieśtam" ACTION

open_label() {
    label_win=""
    dopus_cmd "+ScanDir $(aros_path "$labels/$1")/ NEW MODE=$2 SHOWALL"
    wait_until "$(scaled 20)" named_window "$1$" >/dev/null || return 1
    read -r label_win _ <<< "$(named_window "$1$")"
    [[ -n $label_win ]] || return 1
    wait_screen "$(scaled 10)" 1
}
label_closed() { ! xwininfo -id "$label_win" >/dev/null 2>&1; }
close_label() {
    local geometry WINDOW X Y WIDTH HEIGHT
    [[ -n ${label_win:-} ]] || return 0
    geometry=$(window_shell "$label_win") || return 1
    eval "$geometry"
    xd mousemove $((X + WIDTH / 2)) $((Y + 10)) click 1
    xd windowfocus "$label_win"
    xd mousemove $((X + 16)) $((Y + 16)) click 1
    wait_until "$(scaled 10)" label_closed || return 1
    label_win=""
}
label_picture() {
    local cy
    xwd -silent -id "$label_win" > "$shot" || return 1
    cy=$(python3 "$THEME_PY" count "$shot" | awk '$1 == "image-x-generic" && $2 > 500 { print $4 }')
    [[ $cy =~ ^[0-9]+$ ]] || return 1
    label_top=$((cy + 26))
    label_count=$("$XWDLINES" "$shot" 6 "$label_top" 125 74 all)
}
label_sum() (
    set -o pipefail
    xwdtopnm "$shot" 2>/dev/null |
        pnmcut -left 6 -top "$label_top" -width 125 -height 74 2>/dev/null |
        md5sum
)
icon_label_lines() {
    local WINDOW X Y WIDTH HEIGHT
    gtk_env_open || return 1
    xd key Down Down # Icons
    gtk_env_tab 1    # Icon Layout
    xd key alt+l ctrl+a; xd type "$1"
    xd key "$2"
    wait_until "$(scaled 20)" no_env_editor && wait_screen "$(scaled 10)" 1
}

r=1
if open_label label-file ICON && label_picture && [[ $label_count == 3 ]]; then r=0; fi
step "a long Unicode file label uses at most three lines by default" $r "(${label_count:-?} lines)"
r=1
if [[ -n ${label_win:-} ]] && icon_label_lines 1 alt+s && label_picture && [[ $label_count == 1 ]] &&
    one_line=$(label_sum); then
    r=0
fi
step "saving one label line redraws the open icon lister" $r "(${label_count:-?} lines)"
close_label || step "close the file icon lister" 1
r=1
if open_label label-middle ICON && label_picture && [[ $label_count == 1 ]] && same_middle=$(label_sum); then
    [[ $same_middle == "${one_line:-}" ]] && r=0
fi
step "changes in the omitted middle leave the label pixels alone" $r
close_label || step "close the icon lister for the middle-name sample" 1
r=1
if open_label label-suffix ICON && label_picture && [[ $label_count == 1 && -n ${one_line:-} ]] &&
    suffix=$(label_sum); then
    [[ $suffix != "$one_line" ]] && r=0
fi
step "changing the filename extension changes the shortened label" $r
close_label || step "close the icon lister for the extension sample" 1

r=1
if open_label label-drawer ACTION && label_picture && [[ $label_count == 1 ]] &&
    icon_label_lines 3 alt+s && label_picture && [[ $label_count == 3 ]]; then r=0; fi
step "the limit also applies to a drawer in Icon Action" $r "(${label_count:-?} lines)"
close_label || step "close the Icon Action lister" 1

# The fixture gives each icon a unique colour. A file shows the icon of its
# type (HHHH-file, with no pattern of a type: application-x-generic) in the
# column of the folder icons, and on a folder row there are six clear
# pixels after the themed image.
F=$TEST_WORK/folder-icons
mkdir -p "$F/HHHH-1" "$F/HHHH-ż"
touch "$F/HHHH-file"
folder_marks() {
    local x
    read -r _ x _ <<< "$(lister_window left)" || return 1
    xwd -root -silent > "$shot" || return 1
    gap_ink=$("$XWDLINES" "$shot" $((x + 7 + ROW_STEP)) $((ROW1 - 4)) 6 8 all) || return 1
    file_ink=$("$XWDLINES" "$shot" $((x + 5)) $((ROW1 + 2 * ROW_STEP - 4)) 10 8 all)
}
folder_pixels() {
    local window
    read -r window _ <<< "$(lister_window left)" || return 1
    [[ -n $window ]] && xwd -id "$window" -silent > "$shot" || return 1
    python3 "$THEME_PY" count "$shot" | awk -v icon="$1" '$1 == icon { print $2 }'
}
folder_icons_visible() { [[ $(folder_pixels "${1:-folder}") -eq $((2 * ROW_STEP * ROW_STEP)) ]]; }
folder_icons_hidden() { [[ $(folder_pixels folder) == 0 ]]; }
file_icon_visible() { [[ $(folder_pixels application-x-generic) -eq $((ROW_STEP * ROW_STEP)) ]]; }
file_icon_hidden() { [[ $(folder_pixels application-x-generic) == 0 ]]; }
# name_offset: name_off, twice the distance from the middle of the file's
# icon to the middle of the ink of its name in the row (HHHH-file reaches
# neither above the capitals nor below the baseline), and name_rows, the
# rows of that ink and of the icon
name_offset() {
    local n ix iy top bottom icon_top
    name_off="" name_rows=""
    xwd -root -silent > "$shot" || return 1
    read -r _ n ix iy <<< "$(python3 "$THEME_PY" count "$shot" | awk '$1 == "application-x-generic"')"
    [[ $n == $((ROW_STEP * ROW_STEP)) ]] || return 1
    # the mean of a square icon's rows and columns, rounded down
    icon_top=$((iy - (ROW_STEP - 1) / 2))
    read -r top bottom <<< "$("$XWDLINES" "$shot" $((ix + ROW_STEP)) $((icon_top - 1)) 40 $((ROW_STEP + 2)) pos | head -n 1)"
    [[ -n $bottom ]] || return 1
    name_rows="name $top-$bottom, icon $icon_top-$((icon_top + ROW_STEP - 1))"
    name_off=$((top + bottom - 2 * icon_top - (ROW_STEP - 1)))
}
folder_icon_option() {
    local editor
    screen_menu 158 186 96
    wait_until "$(scaled 20)" env_editor >/dev/null || return 1
    editor=$(env_editor)
    xprop -id "$editor" WM_CLASS | grep -q '"dopus-dialog"' || return 1
    focus_gtk_window "$editor" || return 1
    if [[ $# -ge 2 ]]; then
        xd key alt+g ctrl+a "$2"
    else
        xd key alt+e
    fi
    xd key "$1"
    wait_until "$(scaled 20)" no_env_editor &&
        wait_until "$(scaled 20)" showing left folder-icons &&
        wait_screen "$(scaled 10)" 1
}
r=1
if goto_dir left "$F" && wait_screen "$(scaled 10)" 1 && folder_marks &&
    ((gap_ink == 0 && file_ink > 0)) && folder_icons_visible && file_icon_visible; then r=0; fi
gutter="(folder pixels $(folder_pixels folder), file icon pixels $(folder_pixels application-x-generic)"
gutter+=", ink in gap ${gap_ink:-?}, ink at file edge ${file_ink:-?})"
step "themed folder icons have a six-pixel gap and a file shows the icon of its type" $r "$gutter"
r=1; name_offset && ((name_off >= -1 && name_off <= 1)) && r=0
step "a name is in the middle of its row, as the icon beside it" $r "(${name_rows:-no icon or name})"

# HHHH-1 with four appended letters is longer than HHHH-file. Folders and
# files have icons of one width, so the edited name with its icon is wider
# than both that file and the other folder.
column_titles_sum() (
    set -o pipefail
    screen_part "$1" $((ROW1 - 21)) 220 13 | md5sum
)
r=1
if read -r lw lx _ <<< "$(lister_window left)" && [[ -n $lw ]]; then
    xd mousemove $((lx + 35)) "$ROW1" click 2; pause 1
    xd key shift+Right
    if before=$(column_titles_sum "$lx"); then
        xd type XXXX
        wait_screen "$(scaled 10)" 1 && after=$(column_titles_sum "$lx") && [[ $after != "$before" ]] && r=0
    fi
    xd key Escape
fi
step "the Name column grows while editing a folder past the longest name" $r

r=1
if folder_icon_option alt+s 0 && folder_marks && ((gap_ink > 0 && file_ink > 0)) && folder_icons_visible; then r=0; fi
step "the saved icon-to-name spacing changes the name position in the open lister" $r
r=1
if folder_icon_option alt+s 6 && folder_marks && ((gap_ink == 0)) && folder_icons_visible; then r=0; fi
step "restoring six pixels restores the gap after the icon" $r

gtk_settings=$XDG_CONFIG_HOME/gtk-3.0/settings.ini
printf '[Settings]\ngtk-icon-theme-name=dopus-test-alt\n' > "$gtk_settings"
r=1; wait_until "$(scaled 30)" folder_icons_visible folder@alt && folder_icons_hidden && r=0
step "the open name lister takes the folder icon of the new icon theme" $r
printf '[Settings]\ngtk-icon-theme-name=hicolor\n' > "$gtk_settings"
r=1; wait_until "$(scaled 30)" folder_icons_visible && r=0
step "restoring the theme restores the folder icon" $r

r=1
if folder_icon_option alt+s && folder_marks && ((file_ink > 0)) && folder_icons_hidden && file_icon_hidden; then r=0; fi
step "Folder, file and drive icons off removes the icons of folders and files and leaves the names at the edge" $r
r=1
if folder_icon_option alt+u && folder_icons_visible; then r=0; fi
step "Use restores the folder icon immediately" $r
env_file=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
dopus_cmd "+LoadEnvironment $(aros_path "$env_file")"
r=1
if goto_dir left "$F" && wait_screen "$(scaled 10)" 1 &&
    folder_icons_hidden; then r=0; fi
step "LoadEnvironment remembers the saved icon setting" $r
r=1
folder_icon_option alt+s && folder_icons_visible && r=0
step "restore folder icons for the next tests" $r
goto_dir left "$W" || step "return the left lister to the wrap fixture" 1

finish gui-wrap
