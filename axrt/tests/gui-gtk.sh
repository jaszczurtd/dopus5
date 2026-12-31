#!/usr/bin/env bash
# gui-gtk.sh: the look GTK of the listers (Environment, Fonts and Frames,
# Look of listers). A lister in Name mode is a window of the dialog helper
# with a list, a toolbar, a status bar and a path field of GTK
# (Library/linux_dialog_lister.c); DOpus keeps its hidden Intuition window
# and does the work (Program/linux_lister_view.c). The window tells what it
# shows in its property _DOPUS_LISTER, which the steps read: the rows of a
# directory, a selection made in the list and one made by DOpus, clicks that
# are answered at once and draw nothing in the hidden window, the order after
# a click on a column, a directory entered by a double click and by the path
# field, its parent by BackSpace, the menu of a row, a requester over the
# lister, the selection of DOpus by the mouse (a click turns a row on and
# off, the button moved over rows does the same for each, a frame from below
# the rows), the menus of the status bar, the colours of files, long names in
# rows, a name edited in the list, the preview of the selected files, the
# buttons of the Trash view, a file dragged to another lister once the
# pointer leaves the list to the side, the view by icon in a window of DOpus
# (where the list was moved to) and the way back, a list that lost its
# helper, and the window closed from the window manager. The other two looks
# follow: Mixed gives the listers the frame of the window manager
# (dopus/LinuxFrames 1), Amiga the frames of Intuition.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
FRAMES_VAR=$(realpath -m "$TEST_WORK/../run/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames")
var_is() { [[ $(cat "$FRAMES_VAR" 2>/dev/null) == "$1" ]]; }

# gtk_lister <left|right>: "id x y width height" of the lister of GTK
# widgets on that half of the screen
gtk_lister() {
    local id X Y WIDTH HEIGHT WINDOW best=
    for id in $(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null); do
        xprop -id "$id" -notype WM_WINDOW_ROLE 2>/dev/null | grep -q '"dopus-lister"' || continue
        eval "$(window_shell "$id")"
        if [[ $1 == left ]]; then ((X < 640)) || continue; else ((X >= 640)) || continue; fi
        best="$id $X $Y $WIDTH $HEIGHT"
    done
    [[ -n $best ]] && printf '%s\n' "$best"
}
gtk_id() { gtk_lister "$1" | cut -d' ' -f1; }
no_gtk_lister() { [[ -z $(gtk_lister left) && -z $(gtk_lister right) ]]; }

# state <id>: the lines of _DOPUS_LISTER; state_line <id> <key> the text of
# its first line with that key; state_names <id> the names of its rows;
# state_flags <id> <name> the flags of that row (2: selected)
state() { xprop -id "$1" -notype _DOPUS_LISTER 2>/dev/null | sed -e 's/^[^"]*"//' -e 's/"$//' -e 's/\\n/\n/g'; }
state_line() { state "$1" | sed -n "s/^$2 //p" | head -n 1; }
state_names() { state "$1" | sed -n 's/^row [0-9]* //p'; }
state_flags() { state "$1" | awk -v name="$2" '$1 == "row" && substr($0, length($1 $2) + 3) == name { print $2; exit }'; }
selected() { (($(state_flags "$1" "$2") & 2)); }
names_are() { [[ $(state_names "$1" | tr '\n' ' ') == "$2" ]]; }
line_is() { [[ $(state_line "$1" "$2") == "$3" ]]; }
line_has() { [[ $(state_line "$1" "$2") == *"$3"* ]]; }

# row_xy <id> <name>: the middle of the name of that row on the screen
row_xy() {
    local X Y WIDTH HEIGHT WINDOW n px py i
    local -a sizes
    eval "$(window_shell "$1")" || return 1
    n=$(state_names "$1" | grep -nxF -- "$2" | head -n 1 | cut -d: -f1)
    read -r px py _ <<< "$(state_line "$1" place)"
    # Wrapped names can make the rows above the target taller.
    read -r -a sizes <<< "$(state_line "$1" heights)"
    [[ -n $py && -n $n ]] && ((n <= ${#sizes[@]})) || return 1
    for ((i = 0; i < n - 1; ++i)); do py=$((py + sizes[i])); done
    echo "$((X + px + 60)) $((Y + py + sizes[n - 1] / 2))"
}
click_name() { local xy; xy=$(row_xy "$1" "$2") || return 1; click "$xy"; pause 0.5; }
# part_xy <id> <part>: the middle of that button of the status bar on the
# screen (state lines "part <name> <x> <y>")
part_xy() {
    local X Y WIDTH HEIGHT WINDOW px py
    eval "$(window_shell "$1")" || return 1
    read -r px py <<< "$(state_line "$1" "part $2")"
    [[ -n $py ]] && echo "$((X + px)) $((Y + py))"
}
# sweep <id> <name> <name>: the left button down on the first row, moved
# to the second and let go, sooner than a button held still edits a name
sweep() {
    local from to fx fy tx ty
    from=$(row_xy "$1" "$2") && to=$(row_xy "$1" "$3") || return 1
    read -r fx fy <<< "$from"; read -r tx ty <<< "$to"
    xd mousemove "$fx" "$fy"; sleep 0.2; xd mousedown 1; sleep 0.1
    xd mousemove "$fx" $(((fy + ty) / 2)); sleep 0.1; xd mousemove "$tx" "$ty"; sleep 0.2
    xd mouseup 1; pause 0.5
}

# release_focus: without a window manager the focus stays on the window a
# step gave it, and the desktop of DOpus then opens no screen menu. The root
# window takes it back, so the window under the pointer gets the keys again
release_focus() {
    wmctrl -m > /dev/null 2>&1 && return 0
    xd windowfocus "$(xwininfo -root | awk '/Window id:/ { print $4 }')" 2>/dev/null || true
}

# gtk_path <id> <host path>: enters the path in the path field, at the
# bottom of the window
gtk_path() {
    local X Y WIDTH HEIGHT WINDOW
    eval "$(window_shell "$1")" || return 1
    focus_gtk_window "$1" || return 1
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 16)) click 1; pause 0.4
    xd key ctrl+a; xd type --delay 30 "$2"; xd key Return; pause 0.8
    release_focus
}
# gtk_goto <left|right> <directory>: until the list shows that directory with
# the rows of ls there and the lister is free again (a busy lister takes
# nothing done in its list). One state has to say all three: the rows of the
# last directory stay until the new ones come, and there may be as many
gtk_shows() {
    state "$1" | awk -v path="path $2" -v rows="rows $3" '
        $0 == path || $0 == rows || $0 == "busy 0" { ++met } END { exit met != 3 }'
}
gtk_goto() {
    local id
    id=$(gtk_id "$1") && gtk_path "$id" "$2" &&
        wait_until "$(scaled 20)" gtk_shows "$id" "${2%/}/" \
            "$(find "$2" -mindepth 1 -maxdepth 1 -not -name '.*' | wc -l)"
}

# env_use <key...>: the keys in the Environment editor on Lister Display,
# the last of which closes it with a change. DOpus then opens its windows
# again: the list on the left is a new window of a new helper, which L names
# from then on
lister_pid() { xprop -id "$1" -notype _NET_WM_PID 2>/dev/null | sed -n 's/.*= //p'; }
env_use() {
    local old
    old=$(lister_pid "$L")
    gtk_env_keys "$@" || return 1
    reopened() { local id; id=$(gtk_id left) && [[ $(lister_pid "$id") != "$old" ]]; }
    wait_until "$(scaled 10)" reopened || true
    L=$(gtk_id left)
    [[ -n $L ]]
}

# look <key...>: the keys in Look of listers (Fonts and Frames, the first
# tab of Appearance), then Use. The list of choices takes Home for Amiga and
# End for GTK; Down from Home is Mixed
look() { gtk_env_page_keys 1 0 alt+k "$@" alt+u; }

G=$TEST_WORK/gtk; rm -rf "$G"; mkdir -p "$G/src/sub" "$G/dst" "$G/wrap" "$G/view/folder" "$G/edit" "$G/many"
echo one > "$G/src/b-one.txt"; echo two > "$G/src/a-two.txt"; echo in > "$G/src/sub/inner.txt"
LONG="a name long enough to break into several rows of the list $(printf 'word %.0s' 1 2 3 4 5 6 7 8 9 10 11 12)end.txt"
echo long > "$G/wrap/$LONG"; echo short > "$G/wrap/b źródło.txt"
ppmmake '#20c820' 96 48 > "$G/view/lake.ppm"; echo text > "$G/view/notes.txt"
touch "$G"/many/{001..200}.txt
echo old > "$G/edit/old.txt"; echo keep > "$G/edit/keep.txt"

r=1
look End && wait_until "$(scaled 30)" gtk_lister left > /dev/null && wait_until "$(scaled 5)" var_is 1 && r=0
step "Look of listers GTK: the lister is a window of GTK widgets, dopus/LinuxFrames 1" $r
L=$(gtk_id left)
pause 2

# The window of DOpus behind the list is not on the screen
r=1; [[ -z $(lister_window left) ]] && r=0
step "the Intuition window of that lister is hidden" $r

r=1
gtk_goto left "$G/src" && names_are "$L" "sub a-two.txt b-one.txt " && line_is "$L" path "$G/src/" &&
    (($(state_line "$L" tools) > 0)) && r=0
step "the list shows the directory entered in the path field, the directory first; the toolbar has its buttons" \
    $r "($(state_names "$L" | tr '\n' ' ') path $(state_line "$L" path), tools $(state_line "$L" tools))"

# columns <id>: the titles of the columns, the sorted one with + (A to Z) or -
columns() { state "$1" | sed -n 's/^column //p' | tr '\n' '|'; }
r=1; [[ $(columns "$L") == 'Name +|'* ]] && r=0
step "the title of the Name column shows the order the list is sorted in" $r "($(columns "$L"))"

# Striped Rows of the Environment (Alt+P on Lister Display) reaches the list
striped_is() { line_is "$L" striped "$1"; }
was=$(state_line "$L" striped)
r=1
env_use alt+p alt+u && wait_until "$(scaled 20)" striped_is $((1 - was)) && r=0
pause 2
env_use alt+p alt+u && wait_until "$(scaled 20)" striped_is "$was" || r=1
pause 2
step "Striped Rows turned on and off in the Environment stripes the rows of the list and clears them" $r \
    "(striped $(state_line "$L" striped), before $was)"

# A click selects the row: DOpus counts it in the status bar (one of the two
# files, in the default status text), which comes back
r=1
! line_has "$L" info "F:[1/2]" && click_name "$L" a-two.txt && wait_until "$(scaled 10)" line_has "$L" info "F:[1/2]" &&
    selected "$L" a-two.txt && ! selected "$L" b-one.txt && r=0
step "a row clicked in the list is selected in DOpus (its status bar counts it)" $r "($(state_line "$L" info))"

# As in a lister of DOpus a click on a selected row deselects it (later than
# a double click, which would open the file)
r=1
pause 1
click_name "$L" a-two.txt && wait_until "$(scaled 10)" line_is "$L" selected 0 && ! line_has "$L" info "F:[1/2]" && r=0
step "a click on the selected row deselects it" $r "(selected $(state_line "$L" selected), $(state_line "$L" info))"

# A row takes the clicks from its first line of pixels to its last (the next
# row comes later than a double click)
row_edges() {
    local xy x y i=0 name
    local -a sizes
    read -r -a sizes <<< "$(state_line "$L" heights)"
    for name in "$@"; do
        xy=$(row_xy "$L" "$name") || return 1
        read -r x y <<< "$xy"
        y=$((y - sizes[i] / 2))
        click "$x $y"
        wait_until "$(scaled 10)" line_is "$L" selected 1 && selected "$L" "$name" || return 1
        click "$x $((y + sizes[i] - 1))"
        wait_until "$(scaled 10)" line_is "$L" selected 0 || return 1
        pause 0.5
        i=$((i + 1))
    done
}
r=1
pause 1
row_edges sub a-two.txt b-one.txt && r=0
step "a click on the first or the last line of a row reaches that row" $r \
    "(selected $(state_line "$L" selected), rows $(state "$L" | sed -n 's/^row //p' | tr '\n' '|'))"

# DOpus answers a click at once, also after a rest, in which it looks at its
# list only ten times a second (Program/linux_wake.c): the status text tells
r=1
answer=
if xy=$(row_xy "$L" a-two.txt); then
    # shellcheck disable=SC2086 # x and y
    xd mousemove $xy
    answer=$("$CLICK_LATENCY" "$L" 0 0 240 28 6 2200) && ((answer <= $(scaled 35))) && r=0
fi
step "the status text of the list answers a click on a file within 35 ms" $r "(median ${answer:-?} ms)"

# What nobody sees is not drawn: a click used to draw the rows of the hidden
# window of DOpus anew, with a thousand calls to the X server, before the
# lister answered it
writes() { sed -n 's/^syscw: //p' "/proc/$DOPUS_PID/io"; }
r=1
calls=
if gtk_goto left "$G/many"; then
    pause 1
    before=$(writes); sleep 2; idle=$(($(writes) - before))
    before=$(writes)
    for name in 002 004 006 008; do click_name "$L" $name.txt; done
    wait_until "$(scaled 10)" line_is "$L" selected 4 && calls=$(($(writes) - before)) && ((calls < idle * 3 + 200)) && r=0
fi
step "clicks on rows draw nothing in the hidden window of DOpus" $r "(calls ${calls:-none} for 4 clicks, ${idle:-none} in 2 s without)"
gtk_goto left "$G/src"

# The bank selects in DOpus: the list follows
r=1
bank_button 0 && wait_until "$(scaled 10)" line_is "$L" selected 3 && r=0
step "All of the button bank selects every row of the list" $r "(selected $(state_line "$L" selected))"
r=1
bank_button 1 && wait_until "$(scaled 10)" line_is "$L" selected 0 && r=0
step "None deselects them" $r "(selected $(state_line "$L" selected))"

# The left button moved over rows gives each the state of the first; the
# files stay in the list
r=1
sweep "$L" a-two.txt b-one.txt && wait_until "$(scaled 10)" line_is "$L" selected 2 && selected "$L" a-two.txt &&
    selected "$L" b-one.txt && ! selected "$L" sub && [[ -f $G/src/a-two.txt && -z $(ls "$G/dst") ]] && r=0
step "the left button moved over rows selects each row it passes and drags no file" $r \
    "(selected $(state_line "$L" selected))"
r=1
pause 1
sweep "$L" b-one.txt a-two.txt && wait_until "$(scaled 10)" line_is "$L" selected 0 && r=0
step "moved over selected rows it deselects them" $r "(selected $(state_line "$L" selected))"

# From the room below the rows a frame selects the rows it covers
r=1
bank_button 1
if wait_until "$(scaled 10)" line_is "$L" selected 0 && from=$(row_xy "$L" b-one.txt) && to=$(row_xy "$L" a-two.txt); then
    read -r fx fy <<< "$from"; read -r tx ty <<< "$to"
    read -r _ _ ph <<< "$(state_line "$L" place)"
    xd mousemove $((fx + 80)) $((fy + 3 * ph)); sleep 0.2; xd mousedown 1; sleep 0.1
    xd mousemove $((fx + 40)) $((fy + ph)); sleep 0.1; xd mousemove "$tx" "$ty"; sleep 0.3
    xd mouseup 1
    wait_until "$(scaled 10)" line_is "$L" selected 2 && selected "$L" a-two.txt && selected "$L" b-one.txt &&
        ! selected "$L" sub && r=0
fi
step "a frame drawn from below the rows selects the rows it covers" $r "(selected $(state_line "$L" selected))"
bank_button 1; wait_until "$(scaled 10)" line_is "$L" selected 0

# A click on the title of the sorted column turns the order round
name_title() {
    local X Y WIDTH HEIGHT WINDOW px py ph
    eval "$(window_shell "$L")" || return 1
    read -r px py ph <<< "$(state_line "$L" place)"
    xd mousemove $((X + px + 60)) $((Y + py - ph / 2)) click 1; pause 0.5
}
r=1
name_title && wait_until "$(scaled 10)" names_are "$L" "sub b-one.txt a-two.txt " && [[ $(columns "$L") == 'Name -|'* ]] && r=0
step "a click on the title of the Name column reverses the order of the names" $r \
    "($(state_names "$L" | tr '\n' ' '), $(columns "$L"))"
name_title; wait_until "$(scaled 10)" names_are "$L" "sub a-two.txt b-one.txt "

# A click made before the list shows the new order means the file on the
# screen: DOpus gets both clicks at once here, sorts, and must not select the
# file that is now in the place of the one clicked
r=1
pause 1
if xy=$(row_xy "$L" a-two.txt); then
    kill -STOP "$DOPUS_PID"
    name_title
    click "$xy"; sleep 0.3
    kill -CONT "$DOPUS_PID"
    wait_until "$(scaled 10)" names_are "$L" "sub b-one.txt a-two.txt " && pause 1 && ! selected "$L" b-one.txt && r=0
fi
step "a click on a file while DOpus sorts the list selects no other file" $r \
    "($(state "$L" | sed -n 's/^row //p' | tr '\n' '|'))"
name_title; wait_until "$(scaled 10)" names_are "$L" "sub a-two.txt b-one.txt "

# The menu of a row is a menu of the desktop; Escape closes it
menu_window() {
    local id
    for id in $(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null); do
        xprop -id "$id" _NET_WM_WINDOW_TYPE 2>/dev/null | grep -q 'POPUP_MENU' && { echo "$id"; return 0; }
    done
    return 1
}
no_menu_window() { ! menu_window > /dev/null; }
r=1
if xy=$(row_xy "$L" b-one.txt); then
    read -r mx my <<< "$xy"
    xd mousemove "$mx" "$my" click 3
    if wait_until "$(scaled 10)" menu_window > /dev/null; then
        selected "$L" b-one.txt && r=0
        xd key Escape
        wait_until "$(scaled 10)" no_menu_window || r=1
    fi
fi
pause 1
alive || r=1
step "the right button on a row selects it and opens its menu as a menu of the desktop" $r

# Delete asks in a dialog that belongs to the window of the list
r=1
bank_button 5
if wait_until "$(scaled 20)" new_dialog; then
    pause 1
    req=$(dialog_window)
    xprop -id "$req" WM_TRANSIENT_FOR 2>/dev/null | grep -qi "$(printf '0x%x' "$L")" && r=0
    xd windowfocus "$req"; xd key Escape
    wait_until "$(scaled 10)" no_dialog && [[ -f $G/src/b-one.txt ]] || r=1
fi
step "a requester of that lister is a dialog over the window of the list; cancelled, the file stays" $r

# A double click on a directory reads it
r=1
if xy=$(row_xy "$L" sub); then
    read -r mx my <<< "$xy"
    xd mousemove "$mx" "$my" click --repeat 2 --delay 120 1
    wait_until "$(scaled 20)" names_are "$L" "inner.txt " && line_is "$L" path "$G/src/sub/" && r=0
fi
step "a double click on a directory reads it" $r "($(state_names "$L" | tr '\n' ' ') $(state_line "$L" path))"

# BackSpace in the list is a key of DOpus: the parent directory
r=1
xd key BackSpace
wait_until "$(scaled 20)" line_is "$L" path "$G/src/" && names_are "$L" "sub a-two.txt b-one.txt " && r=0
step "BackSpace in the list reads the parent directory, as in a lister of DOpus" $r "($(state_line "$L" path))"

# The parent button of the status bar opens the menu of the parent and the
# history, as the button "<" of a lister of DOpus: its first entry that can
# be chosen (Back, after the double click) leads out of the directory
r=1
if xy=$(row_xy "$L" sub); then
    read -r mx my <<< "$xy"
    xd mousemove "$mx" "$my" click --repeat 2 --delay 120 1
    if wait_until "$(scaled 20)" names_are "$L" "inner.txt " && wait_until "$(scaled 20)" line_is "$L" busy 0 &&
        xy=$(part_xy "$L" parent) && click "$xy" && wait_until "$(scaled 10)" menu_window > /dev/null; then
        pause 0.5; xd key Down; pause 0.3; xd key Return
        wait_until "$(scaled 20)" line_is "$L" path "$G/src/" && r=0
    fi
fi
no_menu_window || xd key Escape
step "the parent button of the status bar opens the menu of the parent and the history" $r \
    "(path $(state_line "$L" path))"
wait_until "$(scaled 20)" line_is "$L" busy 0

# The Lister menu, when the configuration has one, is the button beside it
if xy=$(part_xy "$L" commands); then
    r=1
    click "$xy"
    if wait_until "$(scaled 10)" menu_window > /dev/null; then
        r=0; xd key Escape
        wait_until "$(scaled 10)" no_menu_window || r=1
    fi
    step "the button of the Lister menu opens it as a menu of the desktop" $r
fi

# A menu that cannot come up, as another program holds the pointer (here a
# button held down on the desktop), leaves the lister free: it reads the
# next directory
r=1
if focus_gtk_window "$L"; then
    xd mousemove 150 700; sleep 0.2; xd mousedown 1; sleep 0.3
    xd key Menu; pause 2
    ! menu_window > /dev/null && r=0
    xd mouseup 1; pause 0.5
    no_menu_window || { xd key Escape; r=1; }
fi
release_focus
gtk_goto left "$G/src/sub" && names_are "$L" "inner.txt " || r=1
step "a menu that cannot come up leaves the lister free for the next directory" $r "(path $(state_line "$L" path))"
gtk_goto left "$G/src"

# Copy Path is last in the menu of a row and in the path field. Read
# CLIPBOARD from another X11 client after each choice.
clipboard_is() { [[ $(timeout 3 "$CLIPBOARD_PEER" read) == "$1" ]]; }
copy_menu() {
    local x y
    read -r x y <<< "$1"
    xd mousemove "$x" "$y" click 3
    wait_until "$(scaled 5)" menu_window > /dev/null
}
copy_last() {
    xd key End Return
    wait_until "$(scaled 5)" no_menu_window && wait_until "$(scaled 5)" clipboard_is "$1"
}
field_xy() {
    local X Y WIDTH HEIGHT WINDOW
    eval "$(window_shell "$L")" || return 1
    if [[ $1 == arrow ]]; then
        echo "$((X + WIDTH - 18)) $((Y + HEIGHT - 16))"
    else
        echo "$((X + WIDTH / 2)) $((Y + HEIGHT - 16))"
    fi
}
r=1
xy=$(row_xy "$L" b-one.txt) && copy_menu "$xy" && copy_last "$G/src/b-one.txt" && r=0
step "Copy Path of a row copies the file named by the menu" $r
no_menu_window || xd key Escape
r=1
xy=$(field_xy text) && copy_menu "$xy" && copy_last "$G/src" && r=0
step "Copy Path in the path field copies the directory" $r
no_menu_window || xd key Escape

# An editor can move the file while its menu is open.
r=1
if gtk_goto left "$G/src/sub" && xy=$(row_xy "$L" inner.txt) && copy_menu "$xy"; then
    mv "$G/src/sub/inner.txt" "$G/away.txt" && copy_last "$G/src/sub/inner.txt" && r=0
    [[ ! -f $G/away.txt ]] || mv "$G/away.txt" "$G/src/sub/inner.txt"
fi
step "Copy Path still copies the path shown when the menu opened" $r
no_menu_window || xd key Escape
# DOpus reads the directory again, and a busy lister offers no Copy Path
wait_screen "$(scaled 10)" 2
wait_until "$(scaled 10)" line_is "$L" busy 0
r=1
xy=$(field_xy arrow) && copy_menu "$xy" && copy_last "$G/src/sub" && r=0
step "the right button on the history arrow offers Copy Path too" $r
no_menu_window || xd key Escape

# The left border of an Intuition lister is its Parent button.
r=1
if read -r _ lx ly lw lh <<< "$(gtk_lister left)"; then
    xd mousemove $((lx + 2)) $((ly + lh / 2)) click 1
    wait_until "$(scaled 8)" line_is "$L" path "$G/src/" && names_are "$L" "sub a-two.txt b-one.txt " && r=0
fi
step "a click on the left edge reads the parent directory" $r "(path $(state_line "$L" path))"

# Cancelling a click on the edge must leave the keys with the list.
r=1
if gtk_goto left "$G/src/sub" && click_name "$L" inner.txt &&
    read -r _ lx ly lw lh <<< "$(gtk_lister left)"; then
    xd mousemove $((lx + 2)) $((ly + lh / 2)) mousedown 1; pause 0.3
    xd mousemove $((lx + 60)) $((ly + lh / 2)) mouseup 1; pause 0.5
    if line_is "$L" path "$G/src/sub/"; then
        xd key BackSpace
        wait_until "$(scaled 8)" line_is "$L" path "$G/src/" && r=0
    fi
fi
step "BackSpace still works after a cancelled click on the left edge" $r "(path $(state_line "$L" path))"

# A file with a colour of its own (run-tests.sh gives zfile one) has it in the list
r=1
coloured() { state "$L" | grep -A1 '^ink [0-9]* 0000aa 100$' | grep -q '^row [0-9]* zfile$'; }
gtk_goto left "$TEST_WORK/gtk-colours" && wait_until "$(scaled 10)" coloured && r=0
step "a file with a colour of DOpus has that colour in the list" $r "($(state "$L" | grep '^ink' | tr '\n' ' '))"

# A long name breaks into rows, up to Name rows of the Environment (Alt+N
# on Lister Display)
heights() { read -r h0 h1 _ <<< "$(state_line "$L" heights)"; }
wrapped() { heights; line_is "$L" wrap "$1" && [[ -n ${h1:-} ]] && (($2)); }
r=1
gtk_goto left "$G/wrap" && wait_until "$(scaled 10)" wrapped 3 'h0 > h1' && r=0
step "a long name breaks into rows of the list" $r "(wrap $(state_line "$L" wrap), heights $(state_line "$L" heights))"
# Changing the Environment replaces the helper that sent the path.
owner=$(lister_pid "$L")
copied=1
xy=$(row_xy "$L" "$LONG") && copy_menu "$xy" && copy_last "$G/wrap/$LONG" && copied=0
no_menu_window || xd key Escape
r=1
env_use alt+n ctrl+a 1 alt+u && wait_until "$(scaled 20)" wrapped 1 'h0 == h1' && r=0
pause 2
[[ -n $owner && $(lister_pid "$L") != "$owner" ]] && clipboard_is "$G/wrap/$LONG" || copied=1
step "Copy Path of a long file name survives replacement of the GTK helper" $copied
env_use alt+n ctrl+a 3 alt+u && wait_until "$(scaled 20)" wrapped 3 'h0 > h1' || r=1
pause 2
step "Name rows 1 in the Environment keeps every name in one row, 3 breaks them again" $r \
    "(wrap $(state_line "$L" wrap), heights $(state_line "$L" heights))"

# F2 opens the name of the row with the cursor for editing; Return renames
# the file in DOpus. The middle button opens a name as well; Escape leaves it
NEW='zażółć nowa.txt'
r=1
renamed() { [[ $(cat "$G/edit/$NEW" 2>/dev/null) == old && ! -e $G/edit/old.txt ]]; }
if gtk_goto left "$G/edit" && click_name "$L" old.txt && focus_gtk_window "$L"; then
    xd key F2
    if wait_until "$(scaled 10)" line_is "$L" editing 1; then
        xd key ctrl+a; xd type --delay 40 "$NEW"; xd key Return
        wait_until "$(scaled 20)" renamed && wait_until "$(scaled 20)" names_are "$L" "keep.txt $NEW " &&
            line_is "$L" editing 0 && r=0
    fi
fi
release_focus
step "F2 edits the name of a row in the list, and DOpus renames the file" $r \
    "($(ls "$G/edit" | tr '\n' ' '), editing $(state_line "$L" editing))"
r=1
wait_until "$(scaled 20)" line_is "$L" busy 0
if xy=$(row_xy "$L" keep.txt); then
    read -r mx my <<< "$xy"
    xd mousemove "$mx" "$my" click 2
    if wait_until "$(scaled 10)" line_is "$L" editing 1; then
        focus_gtk_window "$L"; xd type --delay 40 "x"; xd key Escape
        wait_until "$(scaled 10)" line_is "$L" editing 0 && pause 1 && [[ -f $G/edit/keep.txt ]] && r=0
    fi
fi
release_focus
step "the middle button edits a name as well; Escape leaves the name as it was" $r \
    "($(ls "$G/edit" | tr '\n' ' '))"

# The preview beside the list shows the selected files: its button in the
# status bar opens it in a narrow window
r=1
preview_is() { [[ $(state_line "$L" preview) == $1 ]]; }
# A loaded picture can still be inside a hidden widget. Check the pixels
# beside the rows, clear of the toolbar, scrollbar and path field.
preview_pixels() {
    local X Y WIDTH HEIGHT WINDOW shot=$TEST_WORK/gtk-preview.xwd
    eval "$(window_shell "$L")" && xwd -silent -id "$L" > "$shot" || return 1
    "$XWDLINES" "$shot" $((WIDTH - 230)) 100 210 $((HEIGHT - 150)) "$@"
}
picture_visible() { preview_pixels hist | awk '$1 == "20c820" && $2 >= 4000 { found = 1 } END { exit !found }'; }
folder_visible() { (($(preview_pixels all) >= 5)); }
if gtk_goto left "$G/view"; then
    preview_is '1 *' || { xy=$(part_xy "$L" preview) && click "$xy"; }
    wait_until "$(scaled 10)" preview_is '1 0 0*' && click_name "$L" folder &&
        wait_until "$(scaled 10)" preview_is '1 1 0*' && wait_until "$(scaled 5)" folder_visible && r=0
fi
step "the preview shows the details of a selected folder" $r
if selected "$L" folder; then click_name "$L" folder; fi
r=1
if wait_until "$(scaled 10)" preview_is '1 0 0*' && click_name "$L" lake.ppm &&
    wait_until "$(scaled 20)" preview_is '1 1 1 image/*' && wait_until "$(scaled 5)" picture_visible; then
    click_name "$L" notes.txt && wait_until "$(scaled 20)" preview_is '1 2 1 image/*' && r=0
fi
step "the preview beside the list shows the picture of a selected file and a section for each" $r \
    "(preview $(state_line "$L" preview))"

windows_preview() (
    local dir=$G/windows wine=${TEST_WORK%/files}/bin/wine
    local file=01-installer-of-the-application-for-windows-2026-setup.exe
    local X Y WIDTH HEIGHT WINDOW px py shot=$TEST_WORK/gtk-preview.xwd
    mkdir -p "$dir" && preview_exe "$dir/$file" png && preview_exe "$dir/02-other.EXE" dib &&
        preview_exe "$dir/library.dll" dll &&
        preview_wine "$wine" || exit 1
    trap 'rm -f "$wine"' EXIT
    gtk_goto left "$dir" || exit 1
    read -r px py _ <<< "$(state_line "$L" place)"
    wait_until "$(scaled 10)" exe_rows "$L" "$px" "$py" 26 && click_name "$L" "$file" &&
        wait_until "$(scaled 10)" preview_is '1 1 1 application/*' || exit 1
    # The larger icon is pink, the smaller one green.
    preview_pixels hist | awk '$1 == "ec3080" && $2 >= 4000 {found=1} END {exit !found}' || exit 1
    click_name "$L" "$file" && wait_until "$(scaled 8)" preview_is '1 0 0*' &&
        click_name "$L" library.dll && wait_until "$(scaled 8)" preview_is '1 1 0 application/*' || exit 1
    pause 0.5
    eval "$(window_shell "$L")"
    xwd -silent -id "$L" > "$shot" && wrapped_type "$shot" $((WIDTH - 249)) 115 $((HEIGHT - 165)) &&
        [[ ! -e $TEST_WORK/preview-wine.log ]]
)
windows_preview
step "Preview chooses the larger PNG icon of an EXE, skips DLLs and wraps Type. The list shows both EXE icons" $?
r=1
xy=$(part_xy "$L" preview) && click "$xy" && wait_until "$(scaled 10)" preview_is '0 0 0*' && r=0
step "its button closes the preview" $r "(preview $(state_line "$L" preview))"
# Preview selected files of the Environment (Alt+V on Lister Display) off:
# the list has no preview and no button for it
r=1
no_preview_button() { ! part_xy "$L" preview > /dev/null; }
env_use alt+v alt+u && wait_until "$(scaled 20)" no_preview_button && r=0
pause 2
has_preview_button() { part_xy "$L" preview > /dev/null; }
env_use alt+v alt+u && wait_until "$(scaled 20)" has_preview_button || r=1
pause 2
step "Preview selected files turned off in the Environment takes the preview and its button away" $r
bank_button 1; pause 1

# The Trash view has its two buttons above the list; Restore Selected Items
# puts a selected item back (with room on the disk: a full disk empties the
# Trash at once)
bar_buttons() { state "$L" | grep -c '^button '; }
bar_shown() { (($(bar_buttons) == $1)); }
bar_xy() {
    local X Y WIDTH HEIGHT WINDOW bx by
    eval "$(window_shell "$L")" || return 1
    read -r bx by _ <<< "$(state "$L" | sed -n 's/^button //p' | sed -n "$(($1 + 1))p")"
    [[ -n $by ]] && echo "$((X + bx)) $((Y + by))"
}
mkdir -p "$TRASH/files" "$TRASH/info"
echo back > "$TRASH/files/gtk-back.txt"
printf '[Trash Info]\nPath=%s/gtk-back.txt\nDeletionDate=%s\n' "$G" "$(date -d '-1 days' +%Y-%m-%dT%H:%M:%S)" \
    > "$TRASH/info/gtk-back.txt.trashinfo"
r=1
# Refresh the Trash: assign if this test created the home trash.
dopus_cmd "+DeviceList"
wait_until "$(scaled 10)" line_is "$L" single 1 &&
    gtk_path "$L" "Trash:" && wait_until "$(scaled 20)" bar_shown 2 && r=0
step "the Trash view has its buttons above the list" $r "($(state "$L" | sed -n 's/^button [0-9]* [0-9]* //p' | tr '\n' '|'))"
if trash_keeps; then
    r=1
    back() { [[ $(cat "$G/gtk-back.txt" 2>/dev/null) == back && ! -e $TRASH/files/gtk-back.txt ]]; }
    wait_until "$(scaled 20)" line_is "$L" busy 0
    if click_name "$L" gtk-back.txt && wait_until "$(scaled 10)" selected "$L" gtk-back.txt && xy=$(bar_xy 0); then
        click "$xy"
        wait_until "$(scaled 20)" back && r=0
    fi
    step "Restore Selected Items of the list puts the selected item back" $r "($(state_names "$L" | tr '\n' '|'))"
else
    echo "SKIP Restore Selected Items in the list: less than 21% free on $HOME"
fi
rm -f "$TRASH/files/gtk-back.txt" "$TRASH/info/gtk-back.txt.trashinfo"
r=1
gtk_goto left "$G/src" && wait_until "$(scaled 10)" bar_shown 0 && r=0
step "a directory has no such buttons" $r "($(bar_buttons) buttons)"

# The path field lists the directories that start as the name typed: "ds"
# gives dst, which Down and Return choose and read
r=1
path_type() {
    local X Y WIDTH HEIGHT WINDOW
    eval "$(window_shell "$1")" || return 1
    # the list of names opens only under a field that has the keyboard
    focus_gtk_window "$1" || return 1
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 16)) click 1; pause 0.4
    xd key ctrl+a; xd type --delay 60 "$2"; pause 0.5
}
names_listed() { (($(state_line "$L" names) == $1)); }
if path_type "$L" "$G/ds" &&
    wait_until "$(scaled 10)" names_listed "$(find "$G" -mindepth 1 -maxdepth 1 -type d | wc -l)"; then
    pause 1
    xd key Down; pause 0.3; xd key Return
    wait_until "$(scaled 20)" line_is "$L" path "$G/dst/" && wait_until "$(scaled 20)" line_is "$L" rows 0 && r=0
fi
release_focus
step "the path field completes the typed start of a name to its directory" $r \
    "($(state_line "$L" names) names, path $(state_line "$L" path))"

# The arrow of the path field lists the directories shown before
r=1
history_menu() {
    local xy
    xy=$(field_xy arrow) && click "$xy"
}
first_history_path() {
    history_menu && wait_until "$(scaled 10)" menu_window > /dev/null || return 1
    xd key Down Return
    wait_until "$(scaled 10)" line_is "$L" path "$1/" && wait_until "$(scaled 10)" line_is "$L" busy 0
}
(($(state_line "$L" history) >= 2)) && first_history_path "$G/src" && r=0
no_menu_window || xd key Escape
step "the arrow of the path field offers the directories shown before, and reads the one chosen" $r \
    "($(state_line "$L" history) directories, path $(state_line "$L" path))"

# Use fresh paths so that a repeated visit at the wrong end of the history
# leaves B, not A, as the first choice after visiting C.
mkdir -p "$G/history"/{A,B,C}
visit() { gtk_goto left "$G/history/$1" && line_is "$L" path "$G/history/$1/"; }
r=1
visit A && visit B && visit A && visit C && first_history_path "$G/history/A" && r=0
no_menu_window || xd key Escape
step "after A, B, A, C the first history entry opens A" $r "(path $(state_line "$L" path))"

# The device list: disks and assigns apart, whole lines without marks of
# their columns, and one click opens a place
flags_of() { state "$L" | awk -v name="$1" '$1 == "row" && $3 == name { print $2; exit }'; }
r=1
dopus_cmd "+DeviceList"
if wait_until "$(scaled 20)" line_is "$L" single 1; then
    pause 1
    disk=$(flags_of RAM); home=$(flags_of HOME:)
    (((disk & 16) && (home & 32))) && ! state "$L" | grep -q '\\b\|\\010' && [[ $(columns "$L") == 'Name|||'* ]] && r=0
fi
step "the device list tells disks from assigns and shows their lines in columns of its own" $r \
    "(RAM Disk ${disk:-?}, HOME: ${home:-?}, columns $(columns "$L"))"
r=1
ram_shown() { [[ $(state_line "$L" path) == RAM* ]] && line_is "$L" single 0; }
if xy=$(row_xy "$L" "RAM Disk"); then
    click "$xy"
    wait_until "$(scaled 20)" ram_shown && r=0
fi
step "one click on a disk of the device list reads it" $r "(path $(state_line "$L" path))"

# A file dragged to another list goes there
r=1
# open_right: a second lister, from a double click on the desktop; the first
# click there takes the keyboard from the list
open_right() {
    gtk_lister right > /dev/null && return 0
    xd mousemove 1100 600 click 1; sleep 2.5
    xd click --repeat 2 --delay 200 1
    wait_until "$(scaled 20)" gtk_lister right > /dev/null
}
if open_right; then
    pause 2
    if gtk_goto right "$G/dst" && gtk_goto left "$G/src" && from=$(row_xy "$L" a-two.txt); then
        read -r fx fy <<< "$from"
        read -r _ tx ty tw th <<< "$(gtk_lister right)"
        # the row its menu selected earlier would go along: every selected file does
        if selected "$L" b-one.txt; then
            click_name "$L" b-one.txt; wait_until "$(scaled 10)" line_is "$L" selected 0
        fi
        # in its row to the side out of the list, where the drag starts, then on
        read -r _ lx _ lw _ <<< "$(gtk_lister left)"
        xd mousemove "$fx" "$fy"; sleep 0.3; xd mousedown 1; sleep 0.2
        for i in 1 2 3 4; do
            xd mousemove $((fx + (lx + lw + 30 - fx) * i / 4)) "$fy"; sleep 0.15
        done
        for i in 1 2 3 4 5 6 7 8 9 10; do
            xd mousemove $((lx + lw + 30 + (tx + tw / 2 - lx - lw - 30) * i / 10)) $((fy + (ty + th / 2 - fy) * i / 10))
            sleep 0.15
        done
        sleep 0.5; xd mouseup 1
        arrived() { [[ $(cat "$G/dst/a-two.txt" 2>/dev/null) == two ]]; }
        wait_until "$(scaled 20)" arrived && wait_until "$(scaled 10)" names_are "$(gtk_id right)" "a-two.txt " && r=0
    fi
fi
step "a file dragged to the side out of its list and to another goes to that directory, by the drag and drop action of DOpus" $r
no_dialog || { xd windowfocus "$(dialog_window)"; xd key Escape; wait_until "$(scaled 5)" no_dialog; }

# The first destination under Copy is the clipboard. The file menu has
# four enabled items above Cut, then Copy, Paste (when available), Rename.
clip=$G/clip
mkdir -p "$clip/in/sub" "$clip/out"
echo keep > "$clip/out/target.txt"
echo copied > "$clip/in/a.txt"
echo moved > "$clip/in/sub/data"
clip_row_menu() {
    local xy
    focus_gtk_window "$1" && xy=$(row_xy "$1" "$2") && copy_menu "$xy"
}
clip_menu_height() { window_shell "$(menu_window)" | sed -n 's/^HEIGHT=//p'; }
clip_uri() { [[ $(timeout 3 "$CLIPBOARD_PEER" read text/uri-list) == "file://$1"$'\r' ]]; }
clip_cut() { (($(state_flags "$L" sub) & 64)); }
clip_icon() {
    local X Y WIDTH HEIGHT WINDOW x y
    eval "$(window_shell "$L")" || return 1
    read -r x y <<< "$(row_xy "$L" sub)" || return 1
    xwd -silent -id "$L" > "$TEST_WORK/clip.xwd" || return 1
    "$XWDLINES" "$TEST_WORK/clip.xwd" $((x - X - 51)) $((y - Y - 7)) 16 14 hist | awk 'NR == 1 {print $1}'
    "$XWDLINES" "$TEST_WORK/clip.xwd" $((x - X - 59)) $((y - Y - 6)) 5 12 hist | awk 'NR == 1 {print $1}'
}
r=1
if R=$(gtk_id right) && gtk_goto right "$clip/out" && gtk_goto left "$clip/in" &&
    clip_row_menu "$L" a.txt; then
    empty_height=$(clip_menu_height)
    xd key Home Down Down Down Down Down Right
    pause 0.5
    xd key Home Return
    if wait_until "$(scaled 8)" clip_uri "$clip/in/a.txt" && focus_gtk_window "$R" && click_name "$R" target.txt; then
        xd key ctrl+v
        wait_until "$(scaled 12)" cmp -s "$clip/in/a.txt" "$clip/out/a.txt" &&
            clip_uri "$clip/in/a.txt" && r=0
    fi
fi
no_menu_window || xd key Escape
step "Copy > to paste and Ctrl+V copy a file and leave it available for another paste" $r

r=1
if clip_row_menu "$L" sub; then
    xd key Escape
    wait_until "$(scaled 5)" no_menu_window
    pause 0.5
    read -r solid bg <<< "$(clip_icon | xargs)"
    if clip_row_menu "$L" sub; then
        xd key Home Down Down Down Down Return
        if wait_until "$(scaled 8)" clip_cut && clip_uri "$clip/in/sub"; then
            pause 0.5
            read -r faded _ <<< "$(clip_icon | xargs)"
            half_ink "$solid" "$bg" "$faded" && r=0
        fi
    fi
fi
no_menu_window || xd key Escape
step "Cut in the row menu draws the selected directory icon at half opacity" $r \
    "(icon ${solid:-?}, ${faded:-?} over ${bg:-?})"
r=1
pasted_directory() { [[ ! -e $clip/in/sub && $(cat "$clip/out/sub/data" 2>/dev/null) == moved ]]; }
if clip_row_menu "$R" target.txt; then
    full_height=$(clip_menu_height)
    xd key Home Down Down Down Down Down Down Return
    # The row of a.txt moves up once the lister has seen the directory go
    if wait_until "$(scaled 12)" pasted_directory && wait_until "$(scaled 8)" line_is "$R" busy 0 &&
        wait_until "$(scaled 8)" names_are "$L" "a.txt " && clip_row_menu "$L" a.txt; then
        after_height=$(clip_menu_height)
        [[ -n $empty_height && $empty_height == "$after_height" ]] && ((full_height > empty_height)) && r=0
    fi
fi
no_menu_window || xd key Escape
release_focus
step "Paste follows Copy in a file menu, moves the directory and disappears again" $r \
    "(menu heights ${empty_height:-?} ${full_height:-?} ${after_height:-?})"

# View by icon is a window of DOpus in the frame of the desktop; Name comes
# back as a list
r=1
make_gtk_source() {
    # WINDOW comes from window_shell
    # shellcheck disable=SC2034
    local X Y WIDTH HEIGHT WINDOW
    eval "$(window_shell "$1")" || return 1
    xd mousemove $((X + 80)) $((Y + 18)) click 1; pause 0.8
}
# near <a> <b>: within two pixels
near() { (($1 - $2 <= 2 && $2 - $1 <= 2)); }
xd windowmove "$L" 230 80; pause 1.5
if make_gtk_source "$L" && wait_until "$(scaled 10)" line_has "$L" status SRCE; then
    remote_cmd "Set MODE icon"
    gone_gtk_left() { [[ -z $(gtk_lister left) ]]; }
    icon_window() { read -r _ ix iy _ _ <<< "$(lister_window left)" && [[ -n $iy ]]; }
    wait_until "$(scaled 20)" gone_gtk_left && wait_until "$(scaled 20)" icon_window &&
        near "$ix" 230 && near "$iy" 80 && r=0
fi
step "View As Icon shows the lister in a window of DOpus, where the list was moved to" $r "(at ${ix:-} ${iy:-})"
r=1
# a click in the window of icons makes it the lister the command means
read -r _ ix iy iw ih <<< "$(lister_window left)" || true
[[ -n ${iw:-} ]] && { xd mousemove $((ix + iw / 2)) $((iy + ih / 2)) click 1; pause 0.8; }
remote_cmd "Set MODE name"
wait_until "$(scaled 20)" gtk_lister left > /dev/null && [[ -z $(lister_window left) ]] && r=0
step "and Name as a list of GTK widgets again" $r
L=$(gtk_id left)
pause 1

# Without its helper a lister goes on in a window of DOpus
r=1
if open_right && R=$(gtk_id right); then
    xkill -id "$R" > /dev/null 2>&1
    gone_gtk_right() { [[ -z $(gtk_lister right) ]]; }
    wait_until "$(scaled 20)" gone_gtk_right && wait_until "$(scaled 20)" lister_window right > /dev/null && alive && r=0
fi
step "a lister whose list lost its helper opens in a window of DOpus" $r

# A file that another program writes all the time (a disk image): its row
# changes in place, the rows around it are not read anew, and the list goes
# on taking clicks
mkdir -p "$G/grow"; (cd "$G/grow" && seq -f 'file%04g' 1 1500 | xargs touch); : > "$G/grow/a-big"
grow() {
    local end=$((SECONDS + $1))
    while ((SECONDS < end)); do truncate -s +1M "$G/grow/a-big"; sleep 0.02; done
}
stop_grower() {
    [[ -n ${grower:-} ]] || return 0
    kill "$grower" 2> /dev/null
    wait "$grower" 2> /dev/null
    grower=
}
r=1
counts() { fills=$(state_line "$L" fills); updates=$(state_line "$L" updates); }
if gtk_goto left "$G/grow"; then
    grow 45 &
    grower=$!
    pause 3; counts; fills0=$fills; updates0=$updates; info0=$(state_line "$L" info)
    pause 5; counts
    ((fills == fills0 && updates > updates0)) && [[ $(state_line "$L" info) != "$info0" ]] &&
        click_name "$L" file0002 && wait_until "$(scaled 5)" selected "$L" file0002 && r=0
fi
step "while a file grows its row changes in place and the list takes clicks" $r \
    "(fills ${fills0:-?} -> ${fills:-?}, updates ${updates0:-?} -> ${updates:-?}, $(state_line "$L" info))"

# Closed from the window manager the lister ends, also while that file grows
if wmctrl -m > /dev/null 2>&1; then
    copied=1
    xy=$(field_xy text) && copy_menu "$xy" && copy_last "$G/grow" && copied=0
    no_menu_window || xd key Escape
    r=1
    wmctrl -i -c "$L"
    gone_gtk_left() { [[ -z $(gtk_lister left) ]]; }
    wait_until "$(scaled 20)" gone_gtk_left && pause 1 && [[ -z $(lister_window left) ]] && alive && r=0
    step "a list closed from the window manager closes its lister; DOpus runs on" $r
    ((r == 0)) && clipboard_is "$G/grow" || copied=1
    step "Copy Path of the path field survives closing the GTK lister" $copied
    stop_grower
    # new_left: a lister on the left again
    new_left() {
        xd mousemove 300 500 click 1; sleep 2.5
        xd click --repeat 2 --delay 200 1
        wait_until "$(scaled 20)" gtk_lister left > /dev/null && pause 2 && L=$(gtk_id left)
    }
    # a lister on the left again, for the tests after this one
    new_left
fi

stop_grower
rm -rf "$G/grow"

# The look Mixed: the window of DOpus in the frame of the window manager
r=1
look Home Down && wait_until "$(scaled 30)" lister_window left > /dev/null && no_gtk_lister && var_is 1 && r=0
step "Look of listers Mixed: the listers are windows of DOpus, dopus/LinuxFrames 1" $r \
    "(variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2

# The look Amiga: the frames of Intuition
r=1
look Home && wait_until "$(scaled 30)" lister_window left > /dev/null && wait_until "$(scaled 5)" var_is 0 &&
    no_gtk_lister && r=0
step "Look of listers Amiga: the listers in the frames of Intuition, dopus/LinuxFrames 0" $r \
    "(variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2
goto_dir left "$TEST_WORK"

# A window of DOpus gets a click as soon as it comes, not at the next of 50
# vertical blanks a second
r=1
answer=
if read -r -a gw <<< "$(lister_window left)" && [[ -n ${gw[4]:-} ]]; then
    # the first row: a window manager may have placed the lister elsewhere
    xd mousemove $((gw[1] + 31)) $((gw[2] + 97))
    answer=$("$CLICK_LATENCY" "${gw[0]}" 0 0 "${gw[3]}" "${gw[4]}" 10 700) && ((answer <= $(scaled 6))) && r=0
fi
step "a lister of DOpus answers a click on a row within 6 ms" $r "(median ${answer:-?} ms)"

finish gui-gtk
