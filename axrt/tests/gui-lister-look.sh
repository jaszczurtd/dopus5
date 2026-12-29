#!/usr/bin/env bash
# The look GTK of a lister that DOpus draws itself (DOPUS_GTK_LISTER=opus,
# Program/linux_lister_look.c), with two GTK themes of the fixture, a light
# and a dark one in colours of their own: the rows are 9 pixels higher than
# the text, a click selects the row under the pointer from its first line to
# its last, the icons and names stand clear of the left edge, the preview
# panel is separated by a line of one pixel in the border colour of the theme,
# and the status text stays when the window changes its size. The rows, the
# field titles, the path field and the frame have the colours of the theme;
# they follow a change of the theme of the session (Program/linux_skin.c) and
# of Look of listers while DOpus runs, also in the view by icon and in a dual
# lister. Standalone: it starts DOpus itself with a profile of its own.
# gui-lister-look.sh <run directory>
set -uo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
bundle=$1
export LC_ALL=C.UTF-8
DOPUS_PID=0
. "$tests/lib.sh"

FOLDER=5a0ac8 # the icon of a drawer in the icon theme of the tests
ROW=17        # Topaz 8 and the 9 pixels of a list of GTK
INSET=10      # from the edge of the list to an icon
ICON=16       # the side of a menu icon of GTK
GAP=10        # the least space from an icon to its name
E=10          # a column of the window inside the inset of the list
MARK="4 7"    # the mark of the keys in its row: first line and height
BAR=20        # a scroll bar in the border, 85 percent of the 24 pixels of pixblue
work=$TEST_WORK/lister-look
export XDG_CONFIG_HOME=$work/config DOPUS_PORTABLE=0
unset DESKTOP_AUTOSTART_ID GTK_THEME
profile=$XDG_CONFIG_HOME/dopus5/Environment/default
mkdir -p "$work/files" "${profile%/*}" "$XDG_CONFIG_HOME/gtk-3.0"
cp "$bundle/DOpus5/Environment/default" "$profile"
python3 -B "$tests/envflags.py" "$profile" +LINUX_FRAMES +LINUX_GTK || exit 1

# colours <light|dark>: the colours of that theme; theme <light|dark>: writes
# it and makes it the theme of the session
colours() {
    if [[ $1 == light ]]; then
        BASE=fff0f0 TEXT=101010 SELECTED=2040a0 SELECTED_TEXT=ffff00 BORDER=803020
        FACE=f0f0e0 HEADER=e0e0ff TROUGH=405060
    else
        BASE=202830 TEXT=f0e0d0 SELECTED=a06010 SELECTED_TEXT=00ffff BORDER=90c0a0
        FACE=302838 HEADER=403020 TROUGH=605040
    fi
}
theme() {
    local css=${XDG_DATA_HOME:?}/themes/dopus-test-$1/gtk-3.0
    colours "$1"
    mkdir -p "$css"
    cat > "$css/gtk.css" << CSS
@define-color borders #$BORDER;
window { background-color: #$FACE; color: #787870; }
button { background: #c0ffc0; }
treeview.view { background-color: #$BASE; color: #$TEXT; }
treeview.view:selected { background-color: #$SELECTED; color: #$SELECTED_TEXT; }
treeview.view header button { background: #$HEADER; }
scrollbar { -GtkScrollbar-has-backward-stepper: false; -GtkScrollbar-has-forward-stepper: false; }
scrollbar trough { background-color: #$TROUGH; }
row { min-height: 40px; } /* the groups of the Environment editor, as gtk_env_open expects them */
CSS
    printf '[Settings]\ngtk-theme-name=dopus-test-%s\n' "$1" > "$XDG_CONFIG_HOME/gtk-3.0/settings.ini"
}
# names of eight characters, which a column of the least width takes in one row
(cd "$work/files" && mkdir folder && touch file-00{1..5})

stop() {
    [[ $DOPUS_PID != 0 ]] || return 0
    kill -TERM "$DOPUS_PID" 2> /dev/null
    wait_until "$(scaled 30)" eval '! running "$DOPUS_PID"' || kill -KILL "$DOPUS_PID" 2> /dev/null
    wait "$DOPUS_PID" 2> /dev/null
    DOPUS_PID=0
}
trap stop EXIT

# runs <colour> <x> <y> <width> <height>: the runs of that colour in a row or
# a column of the screen (one side is 1), "<start> <length>" a line
runs() {
    screen_part "$2" "$3" "$4" "$5" | pamdepth 255 2> /dev/null | tail -c $(($4 * $5 * 3)) |
        od -An -tx1 -v -w3 | tr -d ' ' | awk -v c="$1" '
            $1 == c { if (!n) s = NR - 1; n++; next } n { print s, n; n = 0 } END { if (n) print s, n }'
}
# most <x> <y> <width> <height>: the most frequent colour of a row or a column
most() {
    screen_part "$@" | pamdepth 255 2> /dev/null | tail -c $(($3 * $4 * 3)) | od -An -tx1 -v -w3 | tr -d ' ' |
        sort | uniq -c | sort -rn | awk 'NR == 1 { print $2 }'
}
# list_colours: the background of the list, the text of its second row, the
# background and text of its fourth, selected row. ink <colour> <y>: that
# colour when the text of the row at y has it
list_colours() {
    local y=$((LIST + 3 * ROW + ROW / 2)) x=$((X + E))
    echo "$(pixel $x $((LIST + 7 * ROW))) $(ink "$TEXT" $((LIST + ROW)))" \
        "$(pixel $x $y) $(ink "$SELECTED_TEXT" $((LIST + 3 * ROW)))"
}
ink() {
    local n
    for ((n = 0; n < ROW; n++)); do
        [[ -z $(runs "$1" $((X + 36)) $(($2 + n)) 100 1) ]] || { echo "$1"; return; }
    done
    echo none
}
# path_field <x>: the colours down through the path field at that column of
# the screen, one letter for each run: F the window, B a border, L the list
# (with or without the text of the field)
path_field() {
    screen_part "$1" $((Y + HEIGHT - BAR - 44)) 1 42 | pamdepth 255 2> /dev/null | tail -c 126 | od -An -tx1 -v -w3 |
        tr -d ' ' | uniq | sed "s/^$FACE\$/F/; s/^$BORDER\$/B/; s/^$BASE\$/L/; s/^......\$/t/" | tr -d '\n' |
        sed -E 's/L(t+L)+/L/g'
}
trough() { pixel $((X + WIDTH - 1)) $((Y + HEIGHT / 2)); }
geometry() { read -r window X Y WIDTH HEIGHT <<< "$(lister_window left)" && [[ -n ${HEIGHT:-} ]]; }
# list_is <colour>: the list has that background; themed: that of the theme
# written last
list_is() { [[ $(pixel $((X + E)) $((LIST + 7 * ROW))) == "$1" ]]; }
themed() { list_is "$BASE"; }
icons_shown() { [[ -n $(runs "$FOLDER" "$X" $((Y + BAR)) $((WIDTH - BAR)) 1) ]]; }
# shares: the background of the list, the text and the background of a
# selected name, those of them the view shows, "-" for others
shares() {
    screen_part "$X" "$Y" 400 200 | pamdepth 255 2> /dev/null | tail -c 240000 | od -An -tx1 -v -w3 | tr -d ' ' |
        sort | uniq -c | awk -v b="$BASE" -v t="$TEXT" -v s="$SELECTED" '
            { n[$2] = $1 } END { print (n[b] > 40000 ? b : "-"), (n[t] > 100 ? t : "-"), (n[s] > 100 ? s : "-") }'
}
dual_fields() { echo "$(path_field $((X + WIDTH / 2 - 60))) $(path_field $((X + WIDTH - BAR - 60)))"; }
# stale <colours>: the number of pixels of the lister in one of those colours
# (rrggbb|...), of the theme before, or below the field titles in that of the
# screen, where nothing was drawn
stale() {
    screen_part "$X" "$Y" "$WIDTH" "$HEIGHT" | pamdepth 255 2> /dev/null | tail -c $((WIDTH * HEIGHT * 3)) |
        od -An -tx1 -v -w3 | tr -d ' ' | awk -v old="$1" -v screen="$SCREEN_COLOUR" -v above=$(((LIST - Y) * WIDTH)) '
            $0 ~ old || (NR > above && $0 == screen) { n++ } END { print n + 0 }'
}
theme_parts() { echo "$BASE|$FACE|$HEADER|$TROUGH"; }
no_accent() { [[ -z $(runs "$SELECTED" "$X" $((Y + HEIGHT - BAR / 2)) "$WIDTH" 1) ]]; }
dual_shown() { [[ $(dual_fields) == "LFBLBF LFBLBF" ]]; }
single_shown() { [[ $(path_field $((X + WIDTH / 2))) == LFBLBF ]]; }
# check_look <what>: every part of the lister in the colours of the theme
check_look() {
    local list titles path bar r=1
    list=$(list_colours) titles=$(most $((X + 8)) $((LIST - 6)) 150 1)
    path=$(path_field $((X + 400))) bar=$(trough)
    [[ $list == "$BASE $TEXT $SELECTED $SELECTED_TEXT" ]] && r=0
    step "$1: the rows and the selected one in the colours of the theme" $r "($list)"
    r=1
    [[ $titles == "$HEADER" && $path == LFBLBF && $bar == "$TROUGH" ]] && r=0
    step "$1: the field titles, the path field and the scroll bar in the colours of the theme" $r \
        "(titles $titles, path field $path, bar $bar)"
}
# status_text: a part of the screen inside the status text, one rrggbb a line
status_text() {
    screen_part $((X + 14)) $((Y + 13)) 160 12 | pamdepth 255 2> /dev/null | tail -c 5760 |
        od -An -tx1 -v -w3 | tr -d ' '
}
# select_row <n> [<x> <y>]: a click into the middle of row n, or at that
# place of the row, toggles it
select_row() { xd mousemove $((X + ${2:-120})) $((LIST + $1 * ROW + ${3:-ROW / 2})) click 1; pause 0.5; }
# rows_on <x>: the numbers of the selected rows, seen at that column
rows_on() {
    local n
    for n in 0 1 2 3 4 5; do
        [[ $(pixel $((X + $1)) $((LIST + n * ROW + ROW / 2))) != "$SELECTED" ]] || printf '%s' "$n"
    done
}
# insets: the space left of each icon in the first row, one for each list
insets() {
    local y=$((LIST + ROW / 2))
    { runs "$(pixel $((X + E)) "$y")" "$X" "$y" "$WIDTH" 1 | sed 's/$/ list/'; runs "$FOLDER" "$X" "$y" "$WIDTH" 1; } | sort -n |
        awk '$3 == "list" { end = $1 + $2; n = $2; next } { print end == $1 ? n : 0 }' | paste -sd ' '
}

theme light
DOPUS_GTK_LISTER=opus "$bundle/run-dopus" > "$work/dopus.log" 2>&1 < /dev/null &
DOPUS_PID=$!
r=1
wait_until "$(scaled 60)" lister_window left && pause 3 && r=0
step "DOpus draws the listers of the look GTK" $r
if [[ $r != 0 ]]; then
    cat "$work/dopus.log"
    bash "$tests/hang-dump.sh" "$DOPUS_PID" "$work/dopus-hang.txt"
    exit 1
fi
r=1
goto_dir left "$work/files" && r=0
step "a lister shows a directory of a folder and five files" $r
wait_screen "$(scaled 20)" 2
geometry

# without a selection, which would draw the text again
before=$(status_text)
xd windowsize --sync "$window" 900 "$HEIGHT"
wait_screen "$(scaled 20)" 2
after=$(status_text)
colours=$(sort -u <<< "$before" | wc -l)
r=1
((colours > 1)) && [[ $after == "$before" ]] && r=0
step "the status text stays when the window changes its size" $r "($colours colours, then $(sort -u <<< "$after" | wc -l))"

# the list starts below the field titles, at the first row in its colour
read -r first rows <<< "$(runs "$BASE" $((X + E)) "$Y" 1 $((HEIGHT - 60)) | sort -k2,2nr | head -n 1)"
LIST=$((Y + ${first:-0}))
SCREEN_COLOUR=$(pixel 1270 790)
echo "window $X,$Y ${WIDTH}x$HEIGHT, list from $LIST, ${rows:-0} rows"
# the row of the folder, the first one: list, icon, list, name
y=$((LIST + ROW / 2))
read -r list inset _ gap _ <<< "$(runs "$BASE" "$X" "$y" 100 1 | paste -sd ' ')"
icon=$(runs "$FOLDER" "$X" "$y" 100 1)
r=1
[[ $inset == "$INSET" && $icon == "$((list + INSET)) $ICON" ]] && ((gap >= GAP && gap <= GAP + 2)) && r=0
step "an icon stands clear of the left edge of the list and of its name" $r \
    "($inset pixels, icon $icon, ${gap:-0} pixels)"
select_row 0
select_row 3
band=$(runs "$SELECTED" $((X + E)) "$LIST" 1 $((ROW * 6)) | paste -sd ' ')
r=1
read -r top _ <<< "$band"
[[ $band == "$top $ROW $((top + 3 * ROW)) $ROW" ]] && ((top < 2)) && r=0
step "the rows are $ROW pixels high and a click selects the row under the pointer" $r "($band)"
# The first line of row 1 left of its icon and the last one of row 2, then
# the other two lines, with rows 0 and 3 selected
r=1
select_row 1 "$E" "$top"
select_row 2 "$E" $((top + ROW - 1))
band=$(rows_on "$E")
select_row 1 "$E" $((top + ROW - 1))
pause 0.5
select_row 2 "$E" "$top"
[[ $band == 0123 && $(rows_on "$E") == 03 ]] && r=0
step "a click on the first or the last line of a row reaches that row" $r "($band, then $(rows_on "$E"))"
# Space shows the mark of the keys left of the first row in the colour of its
# text, this row is selected; Space again takes the mark away
r=1
xd mousemove $((X + 120)) $((LIST + 8 * ROW)) click 1
wait_screen "$(scaled 10)" 1
xd key space
wait_screen "$(scaled 10)" 1
mark=$(runs "$SELECTED_TEXT" $((X + E)) $((LIST + top)) 1 "$ROW")
xd key space
wait_screen "$(scaled 10)" 1
[[ $mark == "$MARK" && -z $(runs "$SELECTED_TEXT" $((X + E)) $((LIST + top)) 1 "$ROW") ]] && r=0
step "the mark of the keys has the place and the colour of the text of its row" $r "(${mark:-none})"
line=$(runs "$BORDER" "$X" $((Y + HEIGHT - 100)) 870 1 | paste -sd ' ')
r=1
[[ $line =~ ^[0-9]+\ 1$ ]] && r=0
step "the preview panel is separated by one line of one pixel" $r "($line)"
narrow=$WIDTH WIDTH=900
check_look "with the light theme"

r=1
id=$window old=$(theme_parts)
theme dark
wait_until "$(scaled 20)" themed && wait_screen "$(scaled 10)" 1 && left=$(stale "$old")
xd windowsize --sync "$window" "$narrow" "$HEIGHT"
wait_screen "$(scaled 20)" 2 && geometry && [[ $window == "$id" && ${left:-} == 0 ]] && r=0
step "the open lister follows the theme of the session, a dark one now" $r "(${left:-?} pixels as before)"
check_look "with the dark theme"

# Look of listers (Environment, Fonts and Frames) while DOpus runs: Mixed has
# the white background of the package and keeps the scroll bars of the theme.
# look <colour> <key...>: chooses the look and waits for a list in that colour
look() {
    local colour=$1
    shift
    gtk_env_page_keys 1 0 alt+k "$@" alt+u && wait_until "$(scaled 30)" opened_in "$colour" &&
        wait_screen "$(scaled 20)" 1
}
opened_in() { geometry && list_is "$1"; }
r=1
look ffffff Home Down && [[ $(trough) == "$TROUGH" ]] && r=0
step "Look of listers Mixed: the colours of Environment, the scroll bars of the theme" $r "(bar $(trough))"
bar_themed() { [[ $(trough) == "$TROUGH" ]]; }
r=1
theme light
wait_until "$(scaled 20)" bar_themed && list_is ffffff && theme dark && wait_until "$(scaled 20)" bar_themed && r=0
step "in the look Mixed too the scroll bars follow the theme" $r "(bar $(trough))"
r=1
look "$BASE" End && r=0
step "Look of listers GTK again" $r
check_look "chosen while DOpus runs"

# The view by icon: the names on the background of the list; Space marks the
# name of the first icon
r=1 names=
remote_cmd "Set MODE icon"
wait_until "$(scaled 20)" icons_shown && wait_screen "$(scaled 20)" 2 && names=$(shares) && r=0
[[ ${names:-} == "$BASE $TEXT -" ]] || r=1
step "the view by icon has the names and the background of the theme" $r "(${names:-no icons})"
name_marked() { names=$(shares) && [[ $names == "$BASE $TEXT $SELECTED" ]]; }
r=1 left= old=$(theme_parts)
theme light
wait_until "$(scaled 20)" themed && wait_screen "$(scaled 10)" 1 && left=$(stale "$old")
xd mousemove $((X + E)) $((LIST + 7 * ROW)) click 1
wait_screen "$(scaled 10)" 1
xd key space
wait_until "$(scaled 5)" name_marked && [[ $left == 0 ]] && r=0
step "it follows the theme, and the name marked with the keys is in its colour" $r "($names, ${left:-?} pixels as before)"
remote_cmd "Set MODE name"

# Lister/Dual Lister: both halves with their own path field; the bottom
# border between their scroll bars has the colour of the frame
r=1
wait_screen "$(scaled 20)" 2
xd mousemove $((X + E)) $((LIST + 7 * ROW)) click 1
screen_menu 70 80 196
wait_until "$(scaled 20)" dual_shown && wait_screen "$(scaled 20)" 1 && no_accent && r=0
step "both path fields of a dual lister in the colours of the theme" $r "($(dual_fields))"
r=1
before=$(rows_on $((WIDTH / 2 - 2)))
select_row 4 $((WIDTH / 2 + 60))
wait_screen "$(scaled 10)" 1
after=$(rows_on $((WIDTH / 2 - 2)))
[[ $(insets) == "$INSET $INSET" && $before != *4* && $after == *4* && ${after/4/} == "$before" ]] && r=0
step "both lists have the space left of the icons, and a click in the second one selects its row" $r \
    "($(insets) pixels, rows ${before:-none}, then ${after:-none})"
r=1
xd windowsize --sync "$window" $((WIDTH + 40)) "$HEIGHT"
wait_screen "$(scaled 20)" 2 && geometry && dual_shown && no_accent && r=0
step "a dual lister made wider has them too" $r "($(dual_fields))"
r=1 left= old=$(theme_parts)
theme dark
wait_until "$(scaled 20)" themed && wait_until "$(scaled 10)" dual_shown && wait_screen "$(scaled 10)" 1 &&
    left=$(stale "$old")
[[ $left == 0 ]] && r=0
step "the dual lister follows the theme" $r "($(dual_fields), ${left:-?} pixels as before)"
r=1
screen_menu 70 80 196
wait_until "$(scaled 20)" single_shown && wait_screen "$(scaled 20)" 1 && no_accent && r=0
step "a lister with one list again has them too" $r "($(path_field $((X + WIDTH / 2))))"
stop
exit $((fails > 0))
