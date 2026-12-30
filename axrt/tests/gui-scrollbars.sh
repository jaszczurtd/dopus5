#!/usr/bin/env bash
# The scroll bars of the GTK theme in the borders of a lister, as run-dopus
# starts DOpus (dopus-dialog --scrollbar-theme, AXRT_THEME): with a GTK
# theme of the fixture in colours of its own the bars fill the right and
# bottom borders without arrows, 85 percent as thick as the borders of
# pixblue, the corner between them is the junction of the theme with the
# resize grip of GTK, the knob keeps the shortest slider of the theme, takes its
# pressed colour while held, scrolls when dragged, a click on the bar pages,
# and the knob takes its backdrop colour in an inactive window. A dual
# lister has the same bar between its panels (Program/lister_dual.c), drawn
# by the window decorator as the bars in the borders. An icon group with such
# bars closes. Standalone: it starts DOpus itself.
# gui-scrollbars.sh <run directory>
set -uo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
bundle=$1
export LC_ALL=C.UTF-8
DOPUS_PID=0
. "$tests/lib.sh"

theme=dopus-test-scrollbars
TROUGH=405060 SLIDER=a0b0c0 PRESSED=d01010 BACKDROP=808080 JUNCTION=20f020
MIN=60 # the shortest slider of the theme, in pixels
B=20   # the bars: 85 percent of the borders of 24 pixels of pixblue
C=$((B / 2))
work=$TEST_WORK/scrollbars
mkdir -p "$work/many" "${XDG_DATA_HOME:?}/themes/$theme/gtk-3.0"
cat > "$XDG_DATA_HOME/themes/$theme/gtk-3.0/gtk.css" << EOF
scrollbar { -GtkScrollbar-has-backward-stepper: false; -GtkScrollbar-has-forward-stepper: false; }
scrollbar trough { background-color: #$TROUGH; }
scrollbar slider { background-color: #$SLIDER; }
scrollbar slider:active { background-color: #$PRESSED; }
scrollbar slider:backdrop { background-color: #$BACKDROP; }
scrollbar.vertical slider { min-height: ${MIN}px; }
scrollbar.horizontal slider { min-width: ${MIN}px; }
scrolledwindow junction { background-color: #$JUNCTION; }
EOF
(cd "$work/many" && touch file-{0001..2000})

stop() {
    [[ $DOPUS_PID != 0 ]] || return 0
    kill -TERM "$DOPUS_PID" 2> /dev/null
    wait_until "$(scaled 30)" eval '! running "$DOPUS_PID"' || kill -KILL "$DOPUS_PID" 2> /dev/null
    wait "$DOPUS_PID" 2> /dev/null
    DOPUS_PID=0
}
trap stop EXIT

GTK_THEME=$theme "$bundle/run-dopus" > "$work/dopus.log" 2>&1 < /dev/null &
DOPUS_PID=$!
r=1
wait_until "$(scaled 60)" lister_window left && pause 3 && r=0
step "run-dopus starts DOpus with a GTK theme of the fixture" $r
if [[ $r != 0 ]]; then
    cat "$work/dopus.log"
    bash "$tests/hang-dump.sh" "$DOPUS_PID" "$work/dopus-hang.txt"
    exit 1
fi
r=1
goto_dir left "$work/many" && r=0
step "a lister shows a directory of 2000 files" $r
read -r _ X Y WIDTH HEIGHT <<< "$(lister_window left)"

# column <x> <y> <height>: the colours of a column of the screen from the
# top, one rrggbb a line
column() { screen_part "$1" "$2" 1 "$3" | pamdepth 255 2> /dev/null | tail -c $(($3 * 3)) | od -An -tx1 -v -w3 | tr -d ' '; }
# row <x> <y> <width>: the colours of a row of the screen from the left
row() { screen_part "$1" "$2" "$3" 1 | pamdepth 255 2> /dev/null | tail -c $(($3 * 3)) | od -An -tx1 -v -w3 | tr -d ' '; }
# block <x> <y> <side>: the colours of a square of the screen, row by row
block() { screen_part "$1" "$2" "$3" "$3" | pamdepth 255 2> /dev/null | tail -c $(($3 * $3 * 3)) | od -An -tx1 -v -w3 | tr -d ' '; }
# knob <colour> [<x>]: the first row and the number of rows of that colour
# in the column x of the window, by default the middle of the right border,
# "<top> <rows>" (top -1 without any)
knob() {
    column "${2:-$((X + WIDTH - C))}" "$Y" $((HEIGHT - B)) | awk -v c="$1" '$1 == c { if (!n) t = NR - 1; n++ } END { print (n ? t : -1), n + 0 }'
}
one_of() { [[ " $2 " == *" $1 "* ]]; }

mid=$((Y + HEIGHT / 2))
right=$(pixel $((X + WIDTH - 1)) "$mid") inner=$(pixel $((X + WIDTH - B)) "$mid")
# the width of the bar: the trough from the right edge of the window
bar_w=$(row $((X + WIDTH - 40)) "$mid" 40 | tac | awk -v c="$TROUGH" '$1 != c { exit } { n++ } END { print n + 0 }')
r=1
[[ $right == "$TROUGH" && $inner == "$TROUGH" && $bar_w == "$B" ]] && r=0
step "the vertical bar of the theme fills the right border, $B columns" $r \
    "(outer column $right, inner column $inner, trough $TROUGH, $bar_w columns)"
mid=$((X + WIDTH / 2))
bottom=$(pixel "$mid" $((Y + HEIGHT - 1))) top=$(pixel "$mid" $((Y + HEIGHT - B)))
bar_h=$(column "$mid" $((Y + HEIGHT - 40)) 40 | tac |
    awk -v t="$TROUGH" -v s="$SLIDER" '$1 != t && $1 != s { exit } { n++ } END { print n + 0 }')
r=1
one_of "$bottom" "$TROUGH $SLIDER" && one_of "$top" "$TROUGH $SLIDER" && [[ $bar_h == "$B" ]] && r=0
step "the horizontal bar of the theme fills the bottom border, $B rows" $r \
    "(bottom row $bottom, top row $top, $bar_h rows)"
# the corner: the junction, with the stripes of the grip in the square of
# 14 pixels 3 pixels away from the right and bottom edges and in a pixel
# around it
read -r inside stripes outside <<< "$(block $((X + WIDTH - B)) $((Y + HEIGHT - B)) "$B" |
    awk -v j="$JUNCTION" -v b="$B" '{ x = (NR - 1) % b; y = int((NR - 1) / b) }
        x == 1 && y == 1 { i = $1 } $1 != j { if (x >= 2 && y >= 2 && x < b - 2 && y < b - 2) s++; else o++ }
        END { print i, s + 0, o + 0 }')"
r=1
[[ $inside == "$JUNCTION" ]] && ((stripes >= C && outside == 0)) && r=0
step "the corner between the bars is the junction of the theme with the resize grip" $r \
    "($inside, junction $JUNCTION; $stripes pixels of the grip, $outside other)"
end=$(pixel $((X + WIDTH - C)) $((Y + HEIGHT - B - 2)))
r=1
[[ $end == "$TROUGH" ]] && r=0
step "without stepper buttons in the theme the vertical bar reaches the corner" $r "($end above the corner)"

read -r ktop rows <<< "$(knob "$SLIDER")"
r=1
((ktop >= 0 && rows >= MIN && rows <= MIN + 2)) && r=0
step "the knob is as long as the shortest slider of the theme" $r "($rows rows from row $ktop, shortest $MIN)"

if ((ktop >= 0)); then
    xd mousemove $((X + WIDTH - C)) $((Y + ktop + rows / 2)) mousedown 1
    pause 1
    held=$(pixel $((X + WIDTH - C)) $((Y + ktop + rows / 2)))
    # dragged down by 150 pixels, it scrolls the list
    for i in 1 2 3 4 5 6; do
        xd mousemove $((X + WIDTH - C)) $((Y + ktop + rows / 2 + 25 * i))
        sleep 0.05
    done
    pause 0.5
    xd mouseup 1
    pause 1
    r=1
    [[ $held == "$PRESSED" ]] && r=0
    step "held, the knob takes the pressed colour of the theme" $r "($held, pressed $PRESSED)"
    read -r moved _ <<< "$(knob "$SLIDER")"
    r=1
    ((moved >= ktop + 140 && moved <= ktop + 160)) && r=0
    step "dragging the knob down by 150 pixels moves it with the mouse" $r "(top row $ktop, then $moved)"
    # a click on the bar below the knob scrolls down by a page, a page of
    # 2000 files moves the knob a few pixels
    xd mousemove $((X + WIDTH - C)) $((Y + HEIGHT - 60)) click 1
    pause 1
    read -r paged _ <<< "$(knob "$SLIDER")"
    r=1
    ((moved >= 0 && paged > moved && paged <= moved + 20)) && r=0
    step "a click on the bar below the knob scrolls down by a page" $r "(top row $moved, then $paged)"
fi

# the desktop of DOpus takes the activation
xd mousemove 150 700 click 1
pause 1.5
read -r btop brows <<< "$(knob "$BACKDROP")"
r=1
((btop >= 0 && brows >= MIN)) && r=0
step "in an inactive window the knob takes the backdrop colour of the theme" $r "($brows rows from row $btop)"

# Lister/Close All, then Lister/Dual Lister of the menu of the screen (as
# gui-dual.sh); the left panel shows the directory of 2000 files
screen_menu 70 80 116
gone_all() { [[ -z $(lister_window left) && -z $(lister_window right) ]]; }
wait_until "$(scaled 20)" gone_all

# Without arrows the horizontal bar is the last object of the window; it was in
# the list of objects twice (Library/boopsi.c) and closing the window freed it
# twice. A lister adds its path field after it, an icon group nothing.
group_name="Scroll bars"
group_window() { win=$(xd search --onlyvisible --name "^$group_name\$" 2> /dev/null | head -n 1); [[ -n $win ]]; }
no_group_window() { ! group_window; }
r=1
if new_group_menu && wait_until "$(scaled 15)" new_dialog && focus_gtk_window "$(dialog_window)"; then
    xd type "$group_name"
    xd key Return
    if wait_until "$(scaled 15)" group_window && pause 1 && eval "$(window_shell "$win")"; then
        xd mousemove $((X + 16)) $((Y + 10)) click 1
        wait_until "$(scaled 10)" no_group_window && pause 2 && alive && r=0
    fi
fi
step "closing an icon group whose scroll bars have no arrows" $r

before=$(windows_now)
screen_menu 70 80 196
opened() { [[ -n $(new_windows "$before") ]]; }
r=1
if wait_until "$(scaled 20)" opened; then
    pause 3
    dual=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$dual")"
    xd mousemove $((X + WIDTH / 4)) $((Y + HEIGHT - 35)) click 1
    pause 0.5
    if guard; then
        xd key ctrl+x
        xd type --delay 40 "$(aros_path "$work/many")"
        xd key Return
        shows() { [[ $(xd getwindowname "$dual" 2> /dev/null) == *many ]]; }
        wait_until "$(scaled 10)" shows && pause 3 && r=0
    fi
fi
step "the left panel of a dual lister shows the directory of 2000 files" $r
if ((r == 0)); then
    # the bar between the panels: the run of trough and knob colours in the
    # middle half of a row halfway down the window
    read -r first last <<< "$(row $((X + WIDTH / 4)) $((Y + HEIGHT / 2)) $((WIDTH / 2)) |
        awk -v t="$TROUGH" -v s="$SLIDER" '$1 == t || $1 == s { if (!f) f = NR; l = NR } END { print f + 0, l + 0 }')"
    r=1
    ((first > 0 && last - first + 1 == bar_w)) && r=0
    step "the bar between the panels has the colours of the theme and the width of the bar in the border" $r \
        "($((first > 0 ? last - first + 1 : 0)) of $bar_w columns)"
    bx=$((X + WIDTH / 4 + (first + last) / 2 - 1))
    read -r ktop rows <<< "$(knob "$SLIDER" "$bx")"
    r=1
    ((ktop >= 0 && rows >= MIN && rows <= MIN + 2)) && r=0
    step "its knob is as long as the shortest slider of the theme" $r "($rows rows from row $ktop, shortest $MIN)"
    # a point of the desktop outside the window takes the activation
    for point in "150 700" "1200 700" "1200 100" "150 100"; do
        read -r px py <<< "$point"
        ((px < X || px >= X + WIDTH || py < Y || py >= Y + HEIGHT)) && break
    done
    xd mousemove "$px" "$py" click 1
    pause 1.5
    read -r btop brows <<< "$(knob "$BACKDROP" "$bx")"
    r=1
    ((btop >= 0 && brows >= MIN)) && r=0
    step "in an inactive window its knob takes the backdrop colour of the theme" $r \
        "($brows rows from row $btop; window $X,$Y ${WIDTH}x$HEIGHT, desktop clicked at $px,$py)"
fi
stop
rm -rf -- "$bundle/DOpus5/Groups/$group_name" "$bundle/DOpus5/Groups/$group_name.info"
exit $((fails > 0))
