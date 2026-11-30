#!/usr/bin/env bash
# gui-wrap.sh: long names break into rows in the name column of a lister
# (Program/lister_show.c, dirlist_scroll.c; at most 3 rows, the last one
# ending in "..."), after gui-scenario.sh. Rows are read back through Print
# (the lp of run-tests.sh records the file it gets in $TEST_WORK/lp.log):
# a click on the second row of a broken name selects that entry; a name
# longer than three rows takes exactly three; End (of a PC keyboard) scrolls
# to the last row of the last entry, Home, Page Down and Page Up as well; the other columns fit beside the name column, so there
# is nothing to scroll sideways. Name rows in the Environment
# (Lister Display) sets the number of rows. A name is edited in one row
# (the middle button on any row of the entry), then breaks into rows again.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/wrap
ROW=8   # pixels per row of the lister font (ROW2 - ROW1)

long_b="b-this-file-name-is-longer-than-the-name-column.txt"
long_c="c-$(printf 'very-long-name-part-%02d-' $(seq 1 3))and-more-text-end.txt"   # 92 characters
long_z="z-the-last-entry-has-a-long-name-in-two-rows-or-more.txt"
rm -rf "$W"; mkdir -p "$W/dir"
for f in a-short.txt "$long_b" "$long_c" "$long_z"; do echo x > "$W/$f"; done
for n in $(seq -w 0 69); do echo x > "$W/m-$n.txt"; done

# row_entry <row from the top of the list>: the file a click on that row
# selects, as Print hands it to lp (empty: none)
row_entry() { printed_entry "$LIST_X" $((ROW1 + $1 * ROW)); }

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

# End: the last row of the list is the last row of z-...
read -r lw lx ly _ lheight <<< "$(lister_window left)" || true
click_row "$ROW1"; pause 0.5
# (End of a PC keyboard: AROS raw key 0x71, Program/lister_idcmp.c)
xd key End; wait_screen "$(scaled 10)" 1
shot=$TEST_WORK/wrap.xwd
rows=0
# the rows of the list: from the first row down to above the path field
top=$((ROW1 - ROW / 2))
xwd -root -silent > "$shot" && rows=$("$XWDLINES" "$shot" $((lx + 6)) "$top" 100 $((ly + lheight - 45 - top)) 2>/dev/null)
el=
((${rows:-0} > 0)) && el=$(row_entry $((rows - 1)))
r=1; [[ $el == "$long_z" ]] && r=0
step "End scrolls to the last row of the last entry" $r "(${rows:-?} rows shown, last: ${el:-none})"

# Environment, Lister Display, Name rows (beside Striped Rows): 1 row per
# name, saved without pressing Enter; then 3 again
name_rows() {
    open_env_editor || return 1
    env_page "$ENV_LISTER_PAGE"; pause 1
    env_click "${ENV_NAME_ROWS[@]}"; pause 0.3
    xd key End BackSpace BackSpace BackSpace; xd type "$1"; pause 0.5
    env_click "$2" 305
    wait_until "$(scaled 20)" no_env_editor && pause 3 && wait_screen "$(scaled 20)" 2 || return 1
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
xd mousemove "$LIST_X" $((ROW1 + 3 * ROW)) click 2; pause 1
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
finish gui-wrap
