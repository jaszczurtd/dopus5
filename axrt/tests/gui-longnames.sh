#!/usr/bin/env bash
# gui-longnames.sh: names of Linux longer than the 107 characters of a
# FileInfoBlock (up to 255 bytes), after gui-wrap.sh. The runtime cuts them
# there; DOpus takes them whole from the directory (Program/linux_launch.c,
# buffers.c), the runtime takes a cut name back (AxRT 079), and the
# functions keep room for them (FUNC_PATH_LEN). Print hands the whole names
# to lp (the lp of run-tests.sh records them in $TEST_WORK/lp.log), also
# inside a drawer of a long name; Copy copies a long file and a long drawer
# with a long file in it, and the destination lister shows the copy whole;
# a double-click hands the whole path to xdg-open; an in-place edit renames
# a long file; Delete deletes one.
# Each long entry takes three rows of the lister (gui-wrap.sh).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
L=$TEST_WORK/long
R=$TEST_WORK/long-dst
OPEN_LOG=$TEST_WORK/xdg-open.log
ROW=8

part() { printf "$1-%02d-" $(seq 1 "$2"); }
name_a="a-$(part long-name 11)end.txt"     # 152 characters
name_b="b-$(part long-name 14)end.txt"     # 191
name_c="c-$(part long-name 18)end.txt"     # 243
name_d="d-$(part long-drawer 8)end"        # 125
name_e="e-$(part long-name 12)end.txt"     # 165
rm -rf "$L" "$R"; mkdir -p "$L/$name_d" "$R"
for f in "$name_a" "$name_b" "$name_c" "$L/$name_d/$name_e"; do
    case $f in /*) echo long > "$f" ;; *) echo long > "$L/$f" ;; esac
done

# no requester left open after a step that failed (an error requester of
# DOpus would take the clicks of the next steps)
dismiss() { no_requester || { xd key Escape; wait_until "$(scaled 5)" no_requester; }; }

# row_entry <row>: the file a click on that row of the left lister selects,
# as Print hands it to lp
row_entry() { printed_entry "$LIST_X" $((ROW1 + $1 * ROW)); }

r=1; right_lister && goto_dir left "$L" && goto_dir right "$R" && r=0
step "the listers show the drawers of long names" $r
wait_screen "$(scaled 20)" 2
# the rows of the right lister lie that far below those of the left one; a
# click near its right edge (another lister may cover its left part) still
# selects the entry of the row
read -r _ _ left_y _ <<< "$(lister_window left)" || true
read -r _ right_x right_y right_w _ <<< "$(lister_window right)" || true
RIGHT_ROW_X=$((${right_x:-0} + ${right_w:-0} - 100))
RIGHT_DY=$((${right_y:-0} - ${left_y:-0}))

# the drawer d-... in rows 0-2, then a-..., b-..., c-... in three rows each
e3=$(row_entry 3); e6=$(row_entry 6); e9=$(row_entry 9)
r=1; [[ $e3 == "$name_a" && $e6 == "$name_b" && $e9 == "$name_c" ]] && r=0
step "names of 152, 191 and 243 characters stay whole: Print hands them to lp" $r \
    "(${#e3}, ${#e6}, ${#e9} characters)"

# Copy b-... to the right lister: the copy has the whole name, and the
# destination lister shows it whole (the drawer is empty: b-... in rows 0-2)
click "$BUTTON_NONE"; pause 0.5
click_row $((ROW1 + 6 * ROW))
click "$BUTTON_COPY"
copied() { [[ -s $R/$name_b ]]; }
r=1; wait_until "$(scaled 20)" copied && r=0
step "Copy copies a file of 191 characters with its name" $r
dismiss
pause 2
activate_lister right   # the source for Print
eb=$(printed_entry "$RIGHT_ROW_X" $((ROW1 + RIGHT_DY)))
r=1; [[ $eb == "$name_b" ]] && r=0
step "the destination lister shows the copy with its whole name" $r "(${#eb} characters)"

# Copy the drawer d-... (with e-... in it)
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_COPY"
tree_copied() { [[ -s $R/$name_d/$name_e ]]; }
r=1; wait_until "$(scaled 20)" tree_copied && r=0
step "Copy copies a drawer of 125 characters with a file of 165 in it" $r
dismiss
pause 2

# into the drawer d-... (a double-click): the path of the lister keeps the
# long name, Print hands the whole path of e-... to lp
click "$BUTTON_NONE"; pause 0.5
xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
wait_screen "$(scaled 20)" 2
pe=$(printed_path "$LIST_X" "$ROW1")
r=1; [[ $pe == "$L/$name_d/$name_e" ]] && r=0
step "inside a drawer of 125 characters Print hands the whole path to lp" $r "(${#pe} characters)"
r=1; goto_dir left "$L" && r=0
step "back to the drawer of long names" $r
wait_screen "$(scaled 20)" 2

# a double-click on c-...: xdg-open gets its whole path
: > "$OPEN_LOG"
click "$BUTTON_NONE"; pause 0.5
xd mousemove "$LIST_X" $((ROW1 + 9 * ROW)) click --repeat 2 --delay 120 1
opened() { grep -qF "$L/$name_c" "$OPEN_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" opened && r=0
step "a double-click hands the whole path of a long file to xdg-open" $r
dismiss
click "$BUTTON_NONE"; pause 0.5

# in-place edit (middle button) of a-...: one more character (the lister
# active first: the keys go to it)
activate_lister left
xd mousemove "$LIST_X" $((ROW1 + 3 * ROW)) click 2; pause 1
xd key shift+Right; xd type X; xd key Return; pause 2
r=1; [[ -f $L/${name_a}X && ! -e $L/$name_a ]] && r=0
step "an in-place edit renames a file of 152 characters" $r
dismiss
wait_screen "$(scaled 10)" 1

# Delete b-...: Proceed, then Delete in the requester that names the file
# (its name broken into lines: wider than the screen, it did not open and
# Delete ended as Aborted). The requesters open inactive, without the keys:
# a click on the first button, near the bottom left corner
first_button() {
    local qx qy qh
    read -r _ qx qy _ qh <<< "$(requester_window)" || return 1
    xd mousemove $((qx + 38)) $((qy + qh - 18)) click 1
}
click "$BUTTON_NONE"; pause 0.5
click_row $((ROW1 + 6 * ROW))
click "$BUTTON_DELETE"
r=1
if wait_until "$(scaled 20)" requester_window; then
    pause 1
    read -r first _ <<< "$(requester_window)" || true
    first_button
    other_requester() { local id; read -r id _ <<< "$(requester_window)" && [[ $id != "$first" ]]; }
    if wait_until "$(scaled 10)" other_requester; then
        pause 1
        first_button
    fi
    gone_b() { [[ ! -e $L/$name_b ]]; }
    wait_until "$(scaled 20)" gone_b && r=0
fi
step "Delete deletes a file of 191 characters (the requester with its name opens)" $r
dismiss

finish gui-longnames
