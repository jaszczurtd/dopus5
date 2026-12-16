#!/usr/bin/env bash
# gui-colours.sh: colours of files and folders, kept by path in
# DOpus5:System/file-colours (Program/linux_file_colours.c), after
# gui-sort.sh. run-tests.sh makes zfile and writes a colour for it there
# before DOpus starts: the lister shows it when it reads the drawer. FileColour
# COLOUR=... gives the selected files a colour: the lister draws their names
# in it at once (topaz 8 has no smoothing, so the text has one colour) and
# the file of the profile has it. Selected, a coloured row has the colours of
# the selection; a sort change moves the colours with the names and a colour
# change keeps the order. A reread keeps them, Clear takes one away.
# Rename, an in-place edit of the name and Move (into a folder, and to RAM
# Disk: on another device, as a copy and a delete) take the colour along;
# Delete takes it away, of a folder with those below it, also in a folder
# no lister reads again, and so does a delete by another program at the
# next read of the drawer. A second lister on the drawer shows a new colour at
# once. Set Colour... in the pop-up menu of an entry asks for the colour in
# a GTK form (OK gives the colour it shows), Clear Colour takes it away.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/colours
S=$W/drawer
CF=$RUN_DIR/DOpus5/System/file-colours
shot=$TEST_WORK/colours.xwd
rm -rf "$W"; mkdir -p "$S/adir"
for f in afile bfile cfile dfile zfile adir/inner; do echo x > "$S/$f"; done

cat > "$W/record" <<'RECORD'
#!/usr/bin/env bash
names=()
while (( $# > 0 )) && [[ $1 != END ]]; do
    names+=("${1%/}")
    shift
done
echo "${names[*]}" > "$(dirname "$0")/order.tmp"
mv "$(dirname "$0")/order.tmp" "$(dirname "$0")/order"
RECORD
chmod +x "$W/record"

BANK=$W/colours.bank
buttons=("Red|0|0|FileColour COLOUR=ff0000"
         "Blue|0|0|FileColour COLOUR=#0000ff"
         "Clear|0|0|FileColour CLEAR"
         "Rename|0|0|Rename bfile bnew"
         "Move in|0|0|Move TO $(aros_path "$S")/adir"
         "Move out|0|0|Move TO \"RAM Disk:\""
         "Delete|0|0|Delete QUIET"
         "Delete deep|0|0|Delete \"$(aros_path "$S")/sub/deep\" QUIET"
         "Reverse|0|0|Set flags +reverse"
         "Forward|0|0|Set flags -reverse"
         "Order|32|1|../record {O} END")
r=1
goto_dir left "$S" && load_bank "$BANK" "Colours" "${buttons[@]}" && r=0
step "the colours bank opens over the drawer" $r
eval "$(test_bank_window 'Colours')"
bx=$((X + WIDTH / 2)); by=$((Y + 13))
read -r _ LX LY _ <<< "$(lister_window left)"

# press <label>...: the buttons of the bank with those labels
press() {
    local label i
    for label in "$@"; do
        for i in "${!buttons[@]}"; do
            [[ ${buttons[i]%%|*} == "$label" ]] || continue
            xd mousemove "$bx" $((by + 12 * i)) click 1; pause 0.8
        done
    done
}
# select_rows <row>...: those rows of the left lister selected alone
# (from 0, the first row of the list)
select_rows() {
    local i
    click "$BUTTON_NONE"; pause 0.5
    for i in "$@"; do click_row $((ROW1 + i * ROW_STEP)); done
}
# colour_of <host path>: its colour in the profile (RRGGBB), empty without
colour_of() { awk -v p="$1" 'substr($0, 8) == p { print tolower(substr($0, 1, 6)) }' "$CF" 2>/dev/null; }
has_colour() { [[ $(colour_of "$1") == "$2" ]]; }
no_colour() { [[ -z $(colour_of "$1") ]]; }
# Colours on the screen in $shot: row_colours <x> <y> <w>, those of a row
# of a list from y on, w pixels wide, the most common first; ink <row> [dx
# dy]: the text colour of the Name column in that row of the left lister (or
# of the lister dx, dy from it), the first that is not the background
row_colours() { "$XWDLINES" "$shot" "$1" "$2" "$3" "$ROW_STEP" hist | awk '{ print $1 }'; }
ink() { row_colours $((LX + 22 + ${2:-0})) $((ROW1 - 4 + $1 * ROW_STEP + ${3:-0})) 90 | grep -vx "$bg" | head -n 1; }
screen_shot() { wait_screen "$(scaled 10)" 1; xwd -root -silent > "$shot"; }
# inks <row>...: the text colours of those rows, with spaces
inks() { local i; for i in "$@"; do printf '%s ' "$(ink "$i")"; done; }
# order: the entries of the left lister in list order ({O} of a button)
order() {
    rm -f "$W/order"
    click "$BUTTON_ALL"; pause 0.5
    press Order
    wait_until "$(scaled 10)" test -s "$W/order" && cat "$W/order"
    click "$BUTTON_NONE"; pause 0.5
}

# rows: adir afile bfile cfile dfile zfile, row 7 empty
activate_lister left
click "$BUTTON_NONE"; pause 0.5
screen_shot
bg=$(row_colours $((LX + 22)) $((ROW1 - 4 + 7 * ROW_STEP)) 90 | head -n 1)
plain=$(ink 4)
r=1; [[ $(ink 5) == 0000aa && -n $plain && $plain != 0000aa ]] && r=0
step "a colour in the profile at the start shows when the lister reads the drawer" $r \
    "(zfile $(ink 5), dfile $plain, background $bg)"

before_order=$(order)
select_rows 2; press Red
r=1; wait_until "$(scaled 10)" has_colour "$S/bfile" ff0000 && r=0
screen_shot
[[ $(ink 2) == ff0000 && $(ink 1) == "$plain" ]] || r=1
step "FileColour on a selected file: its name in the colour at once, the colour in the profile" $r \
    "(afile bfile: $(inks 1 2); profile: $(colour_of "$S/bfile"))"

select_rows 1 3; press Blue
r=1; wait_until "$(scaled 10)" has_colour "$S/cfile" 0000ff && has_colour "$S/afile" 0000ff && r=0
screen_shot
[[ $(inks 1 2 3 4) == "0000ff ff0000 0000ff $plain " ]] || r=1
step "on two selected files, #RRGGBB too" $r "(afile to dfile: $(inks 1 2 3 4))"
got=$(order)
r=1; [[ -n $got && $got == "$before_order" ]] && r=0
step "a colour change keeps the order" $r "(order: $got, before: $before_order)"

# selected: bfile (red) and dfile (no colour of its own)
select_rows 2 4; pause 0.5
screen_shot
sel_b=$(row_colours $((LX + 22)) $((ROW1 - 4 + 2 * ROW_STEP)) 90 | head -n 2 | sort | tr '\n' ' ')
sel_d=$(row_colours $((LX + 22)) $((ROW1 - 4 + 4 * ROW_STEP)) 90 | head -n 2 | sort | tr '\n' ' ')
r=1; [[ -n $sel_b && $sel_b == "$sel_d" && $sel_b != *ff0000* ]] && r=0
step "a selected coloured row has the colours of the selection" $r "(bfile $sel_b, dfile $sel_d)"
click "$BUTTON_NONE"; pause 0.5

# reversed: adir zfile dfile cfile bfile afile
press Reverse; pause 1
screen_shot
r=1; [[ $(inks 1 2 3 4 5) == "0000aa $plain 0000ff ff0000 0000ff " ]] && r=0
step "a sort change moves the colours with the names" $r "(zfile to afile: $(inks 1 2 3 4 5))"
press Forward; pause 1

# another program adds a file: rows adir afile bfile cfile dfile efile zfile
echo x > "$S/efile"
reread_shows() { screen_shot; [[ $(inks 1 2 3 6) == "0000ff ff0000 0000ff 0000aa " ]]; }
r=1; wait_until "$(scaled 10)" reread_shows && r=0
step "a reread after another program adds a file keeps the colours" $r "(afile bfile cfile zfile: $(inks 1 2 3 6))"

select_rows 1; press Clear
r=1; wait_until "$(scaled 10)" no_colour "$S/afile" && r=0
screen_shot
[[ $(ink 1) == "$plain" && $(ink 3) == 0000ff ]] || r=1
step "FileColour CLEAR takes the colour of the selected file away" $r "(afile cfile: $(inks 1 3))"

# rows adir afile bnew cfile dfile efile zfile
press Rename
r=1; wait_until "$(scaled 10)" has_colour "$S/bnew" ff0000 && no_colour "$S/bfile" && r=0
screen_shot
[[ $(ink 2) == ff0000 ]] || r=1
step "Rename: the colour follows the new name" $r "(bnew: $(ink 2), profile: $(colour_of "$S/bnew"))"

# in-place edit (middle button) of bnew, the lister active first (the keys
# go to it): rows adir afile bnewX cfile dfile efile zfile
activate_lister left
click "$BUTTON_NONE"; pause 0.5
xd mousemove "$LIST_X" $((ROW1 + 2 * ROW_STEP)) click 2; pause 1
xd key shift+Right; xd type X; xd key Return; pause 1
r=1; wait_until "$(scaled 10)" has_colour "$S/bnewX" ff0000 && no_colour "$S/bnew" && [[ -f $S/bnewX ]] && r=0
screen_shot
[[ $(ink 2) == ff0000 ]] || r=1
step "an in-place edit of the name: the colour follows" $r "(bnewX: $(ink 2), profile: $(colour_of "$S/bnewX"))"

select_rows 3; press "Move in"
r=1; wait_until "$(scaled 10)" has_colour "$S/adir/cfile" 0000ff && no_colour "$S/cfile" && r=0
step "Move into a folder: the colour follows" $r "(profile: $(colour_of "$S/adir/cfile"))"

# rows adir afile bnewX dfile efile zfile; RAM Disk: is a host directory of
# another device: Move copies and deletes
ram=$(realpath "$AXRT_RAM_DIR")
ram_colour() { has_colour "$AXRT_RAM_DIR/zfile" 0000aa || has_colour "$ram/zfile" 0000aa; }
select_rows 5; press "Move out"
r=1; wait_until "$(scaled 15)" ram_colour && no_colour "$S/zfile" && [[ -f $ram/zfile ]] && r=0
step "Move to RAM Disk: (copy and delete): the colour follows" $r \
    "(profile: $(grep zfile "$CF" 2>/dev/null | tr '\n' ' '))"
rm -f "$ram/zfile"

# rows adir afile bnewX dfile efile
select_rows 2; press Delete
r=1; wait_until "$(scaled 10)" no_colour "$S/bnewX" && [[ ! -e $S/bnewX ]] && r=0
step "Delete takes the colour away" $r "(profile: $(colour_of "$S/bnewX"))"

select_rows 0; press Red
wait_until "$(scaled 10)" has_colour "$S/adir" ff0000
select_rows 0; press Delete
r=1; wait_until "$(scaled 10)" no_colour "$S/adir" && no_colour "$S/adir/cfile" && [[ ! -e $S/adir ]] && r=0
step "Delete of a folder takes its colour and those below it away" $r \
    "(profile: $(grep adir "$CF" 2>/dev/null | tr '\n' ' '))"

# rows afile dfile efile
select_rows 2; press Blue
wait_until "$(scaled 10)" has_colour "$S/efile" 0000ff
rm -f "$S/efile"
r=1; wait_until "$(scaled 15)" no_colour "$S/efile" && r=0
step "a file another program deletes loses its colour when the lister reads the drawer" $r

# a second lister on the drawer, on the right: afile dfile
before=$(lister_ids)
r=1; right_lister && goto_dir right "$S" && r=0
wait_screen "$(scaled 20)" 2
read -r _ RX RY _ <<< "$(lister_window right)"
dx=$((RX - LX)) dy=$((RY - LY))
activate_lister left
select_rows 1; press Red
wait_until "$(scaled 10)" has_colour "$S/dfile" ff0000 || r=1
second_shows() { screen_shot; [[ $(ink 1 "$dx" "$dy") == ff0000 ]]; }
wait_until "$(scaled 10)" second_shows || r=1
step "a second lister on the drawer shows the new colour at once" $r "(dfile there: $(ink 1 "$dx" "$dy"))"
close_new_listers "$before"
wait_screen "$(scaled 10)" 1
activate_lister left

# The pop-up menu of afile (row 0): Set Colour... and Clear Colour above
# the View submenu and Copy Path, at the bottom. Its rows have the height
# of those of the menu of the path field (three items and a separator), a
# separator is 6 pixels high, the border 3 pixels
menu_row_height() {
    # shellcheck disable=SC2034
    local WINDOW X Y WIDTH HEIGHT g menus
    read -r -a g <<< "$(lister_window left)"
    menus=$(windows_now)
    xd mousemove $((g[1] + 196)) $((g[2] + g[4] - 35)); pause 0.3; xd mousedown 3
    path_menu_open() { [[ -n $(new_windows "$menus") ]]; }
    if wait_until "$(scaled 8)" path_menu_open; then
        eval "$(window_shell "$(new_windows "$menus" | head -n 1)")"
        echo $(((HEIGHT - 12) / 3))
    fi
    xd mousemove 1200 700; pause 0.3; xd mouseup 3; pause 0.5
}
# entry_menu <row> <item from the bottom of Set Colour... (3) and Clear
# Colour (2)>: holds the right button on that row, releases it on that item
entry_menu() {
    # shellcheck disable=SC2034
    local WINDOW X Y WIDTH HEIGHT menus
    menus=$(windows_now)
    xd mousemove "$LIST_X" $((ROW1 + $1 * ROW_STEP)); pause 0.3; xd mousedown 3
    entry_menu_open() { [[ -n $(new_windows "$menus") ]]; }
    if ! wait_until "$(scaled 8)" entry_menu_open; then
        xd mouseup 3
        return 1
    fi
    pause 0.5
    eval "$(window_shell "$(new_windows "$menus" | head -n 1)")"
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 3 - $2 * item_h - 12 - item_h / 2)); pause 0.5
    xd mouseup 3; pause 0.5
}
colour_form() { gtk_window_named 'File Colour'; }
no_colour_form() { [[ -z $(colour_form) ]]; }
focus_colour_form() { focus_gtk_window "$(colour_form)"; }
item_h=$(menu_row_height)
r=1
if [[ -n $item_h ]] && entry_menu 0 3 && wait_until "$(scaled 15)" focus_colour_form; then
    xd key alt+o
    wait_until "$(scaled 10)" no_colour_form && wait_until "$(scaled 10)" has_colour "$S/afile" cc0000 && r=0
fi
screen_shot
[[ $(ink 0) == cc0000 ]] || r=1
step "Set Colour... in the pop-up menu: the GTK form gives the colour it shows" $r \
    "(item height ${item_h:-?}, afile: $(ink 0), profile: $(colour_of "$S/afile"))"
r=1
entry_menu 0 2 && wait_until "$(scaled 10)" no_colour "$S/afile" && r=0
step "Clear Colour in the pop-up menu takes it away" $r "(profile: $(colour_of "$S/afile"))"

# Delete with the path of a file in a folder that no lister reads again (a
# read of the drawer keeps the colours below its folders): the colour goes
# with the file all the same
mkdir -p "$S/sub"; echo x > "$S/sub/deep"
r=1
goto_dir left "$S/sub" && select_rows 0 && press Red && wait_until "$(scaled 10)" has_colour "$S/sub/deep" ff0000 && r=0
goto_dir left "$S" || r=1
press "Delete deep"
wait_until "$(scaled 10)" test ! -e "$S/sub/deep" || r=1
pause 1
no_colour "$S/sub/deep" || r=1
step "Delete of a file in a folder no lister shows takes its colour away" $r \
    "(profile: $(colour_of "$S/sub/deep"))"

r=1; close_bank "$BANK" "Colours" && r=0
step "the bank closes" $r
finish gui-colours
