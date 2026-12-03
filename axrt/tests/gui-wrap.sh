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

# Environment, Lister Display, Name rows (beside Striped Rows): 1 row per
# name, saved without pressing Enter; then 3 again
lister_display_integer() {
    local value=$1 button=$2
    shift 2
    open_env_editor || return 1
    env_page "$ENV_LISTER_PAGE"; pause 1
    env_click "$@"; pause 0.3
    xd key End BackSpace BackSpace BackSpace; xd type "$value"; pause 0.5
    env_click "$button" "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor && pause 3 && wait_screen "$(scaled 20)" 2 || return 1
}
name_rows() {
    lister_display_integer "$1" "$2" "${ENV_NAME_ROWS[@]}" || return 1
    # back to the top of the list (Home of a PC keyboard)
    click_row "$ROW1"; pause 0.5; xd key Home; wait_screen "$(scaled 10)" 1
}
r=1
if name_rows 1 49; then
    e3=$(row_entry 3)
    [[ $e3 == "$long_c" ]] && r=0
fi
step "Save takes Name rows without Enter: every name in one row" $r "(row 3: ${e3:-none})"
r=1; name_rows 3 239 && e3=$(row_entry 3) && [[ $e3 == "$long_b" ]] && r=0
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
    # The column-title border may also show up above the three names.
    "$XWDLINES" "$shot" $((x + 6)) $((ROW1 - 6)) 50 74 pos |
        awk '{ first = second; second = last; last = $1 }
             END { if (NR < 3 || last - second != second - first) exit 1; print last - second }'
}
row_spacing() { lister_display_integer "$1" "$2" 233 288; }

r=1; goto_dir left "$S" && wait_screen "$(scaled 10)" 1 && pitch=$(row_pitch) && [[ $pitch == 10 ]] && r=0
step "an old environment uses the default two pixels of row spacing" $r "(${pitch:-?} pixels per row)"
r=1; row_spacing 8 49 && pitch=$(row_pitch) && [[ $pitch == 16 ]] && r=0
step "Save applies eight pixels of row spacing without Enter" $r "(${pitch:-?} pixels per row)"
r=1; row_spacing 0 239 && pitch=$(row_pitch) && [[ $pitch == 8 ]] && r=0
step "Use applies zero spacing to the open lister" $r "(${pitch:-?} pixels per row)"
env_file=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
dopus_cmd "+LoadEnvironment $(aros_path "$env_file")"
r=1; goto_dir left "$S" && wait_screen "$(scaled 10)" 1 && pitch=$(row_pitch) && [[ $pitch == 16 ]] && r=0
step "loading the environment restores the saved row spacing" $r "(${pitch:-?} pixels per row)"
r=1; row_spacing 2 49 && pitch=$(row_pitch) && [[ $pitch == 10 ]] && r=0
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
ENV_SIZE_UNITS=(358 288)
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
if env_option "$ENV_LISTER_PAGE" "${ENV_SIZE_UNITS[@]}" && pause 2 && listing; then
    [[ $(size_of a-512) == 512B && $(size_of b-2.6M) =~ ^2[.,]6MB$ && $(size_of c-1M) == 1MB &&
        $(size_of d-1.5G) =~ ^1[.,]5GB$ && $(size_of e-2T) == 2TB ]] && r=0
fi
step "Sizes in units shows 512B, 2.6MB, 1MB (not 1024KB), 1.5GB and 2TB" $r \
    "($(for f in a-512 b-2.6M c-1M d-1.5G e-2T; do printf '%s ' "$(size_of $f)"; done))"
r=1
if env_option "$ENV_LISTER_PAGE" "${ENV_SIZE_UNITS[@]}" && pause 2 && listing; then
    [[ $(size_of e-2T | tr -dc 0-9) == 2199023255552 ]] && r=0
fi
step "and off again: bytes" $r "(e-2T: $(size_of e-2T))"
# away from the drawer before it goes (the lister would show the drawer
# above it, under its device name)
goto_dir left "$W"
rm -rf "$Z"

finish gui-wrap
