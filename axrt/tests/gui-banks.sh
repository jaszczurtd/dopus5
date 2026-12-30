#!/usr/bin/env bash
# gui-banks.sh: the GTK editors of banks and file types (Settings).
# Restore in the editor of a button bank (User Menus) goes back to the bank
# the editor opened with, also when an environment load has freed the bank
# of the GUI meanwhile (Modules/configopus/config_bank_native.c keeps a copy
# from the start; before, Restore copied the bank of the GUI at the click,
# freed memory that memcheck reports). File Types refuses a second new type
# of the same name and gives the edit back (config_filetypes_native.c;
# before, the check compared the names of the list, which hold the ID too,
# and never matched: the second type replaced the first one when saved);
# its Save writes a new type to disk.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

find_title() {
    local id
    id=$(xd search --onlyvisible --name "^$1\$" 2>/dev/null | head -n 1)
    [[ -n $id ]] && echo "$id"
}
# focused <title>: that window is up and has the keyboard (looked up again on
# each try: the helper renames its window for each form)
focus_title() { focus_gtk_window "$(find_title "$1")"; }
focused() {
    wait_until "$(scaled 15)" find_title "$1" > /dev/null || return 1
    wait_until "$(scaled 5)" focus_title "$1"
}
named_key() {
    local title=$1
    shift
    focused "$title" && xd key "$@"
}
# field_text <window> <field number> <text>: the text in that field of a form
field_text() {
    local id
    focused "$1" || return 1
    id=$(find_title "$1")
    xd mousemove --window "$id" 215 $((34 + ($2 - 1) * 42)) click 1
    xd key ctrl+a BackSpace
    xd type --delay 25 "$3"
}

B=$TEST_WORK/banks
rm -rf "$B"; mkdir -p "$B"
saved=$B/restored-menu
entry="Restore fixture entry"

# The helper shows each form in the same X window, under the form's title;
# keys go in once the form is up
r=1 stage="the editor"
screen_menu 158 186 130
if focused "User Menus" && pause 2 && stage="Add" && named_key "User Menus" alt+a &&
    stage="the entry form" && focused "New Entry" && pause 1 && field_text "New Entry" 1 "$entry"; then
    xd key alt+a
    # a new entry goes on to its instructions; Done (Escape) leaves them
    stage="the instructions"
    if focused "Instructions" && pause 1; then
        xd key Escape
        stage="back to the list"
        focused "User Menus" && pause 1 && r=0
    fi
fi
step "the User Menus editor adds an entry" $r "(stopped at: $stage)"

# A new environment while the editor is open: the bank of the GUI goes and
# the menu is read again
dopus_cmd "+LoadEnvironment DOpus5:Environment/default"
r=1 stage="the editor after the load"
if focused "User Menus" && pause 1 && stage="Restore" && named_key "User Menus" alt+t && pause 1 &&
    focused "User Menus" && pause 1 && stage="Save As" && named_key "User Menus" alt+v &&
    stage="the file form" && focused "Save Bank As" && pause 1 && field_text "Save Bank As" 1 "$saved"; then
    xd key Return
    stage="the saved bank"
    if wait_until "$(scaled 15)" test -s "$saved" && [[ $(head -c 4 "$saved") == FORM ]]; then
        stage="the entry added before Restore is in the bank"
        grep -aFq "$entry" "$saved" || r=0
    fi
fi
step "Restore after an environment load goes back to the bank the editor opened with" $r "(stopped at: $stage)"
no_menus() { [[ -z $(find_title "User Menus") ]]; }
wait_until "$(scaled 10)" no_menus

# The message about the name has the title of the list, "File Types": Escape
# closes the message and brings back "Edit File Type", while on the list it
# ends the editor
r=1 stage="the editor"
screen_menu 158 186 114
if focused "File Types" && pause 2 && stage="the first Add" && named_key "File Types" alt+a &&
    focused "Edit File Type" && pause 1; then
    xd key alt+a
    stage="the second Add"
    if focused "File Types" && pause 1 && named_key "File Types" alt+a &&
        focused "Edit File Type" && pause 1; then
        xd key alt+a
        stage="the message about the name"
        if focused "File Types" && pause 1; then
            xd key Escape
            stage="the edit given back"
            focused "Edit File Type" && r=0
        fi
    fi
fi
step "File Types refuses a second new type of the same name and gives the edit back" $r "(stopped at: $stage)"
# Out without saving: Cancel of the edit, then of the list
no_types() { [[ -z $(find_title "File Types") && -z $(find_title "Edit File Type") ]]; }
for _ in 1 2 3; do
    no_types && break
    xd key Escape; pause 1
done
wait_until "$(scaled 10)" no_types

# Save (Alt+S) on the list writes a new type to DOpus5:Filetypes, in a file
# of its own (before, the button said Use, which in Opus leaves the disk
# alone, and saved all the same). Alt+S presses Save: Store has a key of its
# own, and dopus-dialog takes a key from a later button that an earlier one
# has (GTK would only move the focus between the two)
FT_DIR=$(realpath -m "$TEST_WORK/../run/DOpus5/Filetypes")
types_before=$(ls "$FT_DIR" 2> /dev/null)
new_type() { comm -13 <(printf '%s\n' "$types_before") <(ls "$FT_DIR" 2> /dev/null) | head -n 1; }
saved_type() { [[ -n $(new_type) ]]; }
r=1 stage="the editor"
screen_menu 158 186 114
if focused "File Types" && pause 2 && stage="Add" && named_key "File Types" alt+a &&
    focused "Edit File Type" && pause 1; then
    xd key alt+a
    stage="Save"
    if focused "File Types" && pause 1 && named_key "File Types" alt+s; then
        stage="the file of the new type"
        wait_until "$(scaled 15)" saved_type && r=0
    fi
fi
step "Save in File Types writes the new type to disk" $r "(stopped at: $stage; new: $(new_type))"
for _ in 1 2 3; do
    no_types && break
    xd key Escape; pause 1
done
wait_until "$(scaled 10)" no_types
name=$(new_type)
r=1
if [[ -n $name ]] && dopus_cmd "+EditFiletype DOpus5:Filetypes/$name" &&
    focused "Edit File Type"; then
    r=0
    xd key Escape
    named_key "File Types" Escape
fi
step "EditFiletype opens the GTK editor directly for the supplied path" $r
wait_until "$(scaled 10)" no_types
r=1
if [[ -n $name ]] && cp -- "$FT_DIR/$name" "$B/$name" &&
    dopus_cmd "+EditFiletype $(aros_path "$B/$name")" && focused "File Types" &&
    [[ -z $(find_title "Edit File Type") ]]; then
    r=0
fi
step "an import with an occupied filename leaves the installed type alone" $r
if focus_title "Edit File Type"; then xd key Escape; fi
named_key "File Types" Escape
wait_until "$(scaled 10)" no_types
r=1
part=$(printf '%070d' 0)
deep=$B/$part/$part/import
import=ReviewImport$(printf '%090d' 0)
# The Execute requester takes 255 bytes. Resolve the filename from the
# source lister, as when running the command on a selected file.
if [[ -n $name ]] && mkdir -p "$deep" && cp -- "$FT_DIR/$name" "$deep/$import" &&
    goto_dir left "$deep" && dopus_cmd "+EditFiletype $import" && focused "Edit File Type"; then
    named_key "Edit File Type" alt+a && named_key "File Types" alt+s &&
        wait_until "$(scaled 10)" test -s "$FT_DIR/$import" && r=0
fi
step "a file type from a deep source directory saves under its installation name" $r
if focus_title "Edit File Type"; then xd key Escape; fi
if focus_title "File Types"; then xd key Escape; fi
wait_until "$(scaled 10)" no_types
rm -f -- "$FT_DIR/$import"

# Store the imported definition before its first Save. A directory in the
# icon's place forces an error after the previous stored file was set aside.
storage=$FT_DIR/../Storage/Filetypes
store_name=ReviewStore
store=$storage/$store_name
failed_store=1 retried_store=1
if [[ -n $name ]] && cp -- "$FT_DIR/$name" "$B/$store_name" &&
    printf 'previous version\n' > "$store" && mkdir "$store.info" &&
    dopus_cmd "+EditFiletype $(aros_path "$B/$store_name")" &&
    field_text "Edit File Type" 1 "000 Review Store" && named_key "Edit File Type" alt+a &&
    named_key "File Types" Home alt+t && pause 1 && named_key "File Types" alt+s; then
    store_error() { no_types && has_dialog; }
    if wait_until "$(scaled 10)" store_error && grep -Fxq 'previous version' "$store" &&
        [[ ! -e $FT_DIR/$store_name && -d $store.info ]] && rmdir "$store.info"; then
        failed_store=0
        answer_dialog r
        stored_type() { [[ $(head -c 4 "$store") == FORM ]] && grep -aq '000 Review Store' "$store"; }
        wait_until "$(scaled 10)" stored_type && [[ ! -e $FT_DIR/$store_name ]] && retried_store=0
    fi
fi
step "a failed Store preserves the previous file and leaves the import pending" $failed_store
step "Retry stores the imported type without installing an active copy" $retried_store
if ((failed_store || retried_store)); then
    if has_dialog; then xd key Escape; pause 1; fi
    if focus_title "File Types"; then xd key Escape; fi
fi
rmdir -- "$store.info" 2>/dev/null || true
rm -f -- "$store" "$store.info"
[[ -n $name ]] && rm -f "$FT_DIR/$name"

# A list the helper does not show in time (a slow start) gets two more tries
# before the editor gives up its edits. Here the list after a cancelled entry
# form gets a helper that only sleeps; once it runs, the real helper is back,
# and the list comes with the next try, after the five seconds of the first
# the directory resolved, not the helper: in the run directory of a system
# installation (run-dopus) the helper is a link into the installation
HELPER=$(realpath -m "$TEST_WORK/../run/DOpus5")/dopus-dialog
SLEEPER=$TEST_WORK/banks-sleeper.pid
helper_back() { [[ -e $HELPER.real ]] && { rm -f "$HELPER"; mv "$HELPER.real" "$HELPER"; }; }
# slow_list <list title> <entry form title> <menu y>: prints how many seconds
# the list took, nothing when it did not come back
slow_list() {
    local started
    screen_menu 158 186 "$3"
    focused "$1" && pause 2 && named_key "$1" alt+a && focused "$2" && pause 1 || return 1
    mv "$HELPER" "$HELPER.real" || return 1
    printf '#!/bin/sh\necho $$ > "%s"\nexec sleep 600\n' "$SLEEPER" > "$HELPER"
    chmod +x "$HELPER"
    rm -f "$SLEEPER"
    xd key Escape
    wait_until "$(scaled 10)" test -s "$SLEEPER"
    started=$SECONDS
    helper_back
    wait_until "$(scaled 20)" find_title "$1" > /dev/null && echo $((SECONDS - started))
}
no_list() { [[ -z $(find_title "$1") ]]; }
for list in "User Menus|New Entry|130" "File Types|Edit File Type|114"; do
    IFS='|' read -r title form y <<< "$list"
    waited=$(slow_list "$title" "$form" "$y")
    helper_back
    [[ -s $SLEEPER ]] && kill "$(cat "$SLEEPER")" 2> /dev/null
    rm -f "$SLEEPER"
    r=1; [[ -n $waited ]] && ((waited >= 3)) && r=0
    step "$title: a list that does not show in time comes with the next try" $r "(after ${waited:-?} s)"
    # out without saving
    for _ in 1 2 3; do
        no_list "$title" && no_list "$form" && break
        focus_title "$title" || focus_title "$form"
        xd key Escape; pause 1
    done
    wait_until "$(scaled 10)" no_list "$title"
done

listers=$(lister_ids)
native_bank=$B/native-bank
destination=$B/native-bank-destination
mkdir -p "$destination"
frames_value=$(cat "$RUN_DIR/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames" 2>/dev/null || echo 0)
linux_frames 1
r=1 stage="create a two-column bank with one empty cell"
swatches=$B/swatches
right_click=$B/right-click
rm -f "$right_click"
if gcc -O2 -Wall -o "$B/root-pixel" "$(dirname "${BASH_SOURCE[0]}")/root-pixel.c" -lX11 &&
    python3 "$(dirname "${BASH_SOURCE[0]}")/bank.py" "$RUN_DIR/DOpus5/Buttons/Vertical" "$swatches" \
    "Bank colours" 1000 60 140 'A|0|0|All' 'B|0|0|All' "C|0|1|printf C > '$right_click'" &&
    python3 - "$swatches" "$B/flat-bank" <<'PY'
import struct
import sys
from pathlib import Path

path = Path(sys.argv[1])
data = bytearray(path.read_bytes())
pos = 12
pens = iter((6, 8, 10))
while pos + 8 < len(data):
    kind, length = struct.unpack_from(">4sI", data, pos)
    if kind == b"BTNW":
        window = pos + 8
        struct.pack_into(">h", data, window + 38, 100)
        struct.pack_into(">HH", data, pos + 8 + 124, 2, 2)
    elif kind == b"BUTN":
        pen = next(pens)
        data[pos + 8 + 1] = pen
    elif kind == b"FUNC" and pen == 10:
        struct.pack_into(">H", data, pos + 8 + 16, 1)  # right-button function only
    pos += 8 + length + (length & 1)
path.write_bytes(data)
data[window:window + 32] = b"Flat bank".ljust(32, b"\0")
struct.pack_into(">h", data, window + 34, 245)
flags = struct.unpack_from(">I", data, window + 128)[0]
struct.pack_into(">I", data, window + 128, flags | (1 << 4))  # BTNWF_BORDERLESS
Path(sys.argv[2]).write_bytes(data)
PY
then
    stage="GTK bank"
    backdrop=$("$B/root-pixel" 1122 135)
    dopus_cmd "+LoadButtons $(aros_path "$swatches")"
    if wait_until "$(scaled 12)" test_bank_window "Bank colours" > /dev/null; then
        eval "$(test_bank_window "Bank colours")"
        xd mousemove 1250 120
        pause 0.5
        top_left=$("$B/root-pixel" "$((X + WIDTH / 8))" "$((Y + HEIGHT * 2 / 5))")
        top_right=$("$B/root-pixel" "$((X + WIDTH * 5 / 8))" "$((Y + HEIGHT * 2 / 5))")
        bottom_left=$("$B/root-pixel" "$((X + WIDTH / 8))" "$((Y + HEIGHT * 3 / 4))")
        empty=$("$B/root-pixel" "$((X + WIDTH * 7 / 8))" "$((Y + HEIGHT * 3 / 4))")
        stage="pens $top_left $top_right $bottom_left, empty $empty, desktop $backdrop"
        if [[ $top_left && $top_right && $bottom_left && $backdrop &&
              $top_left != "$top_right" && $top_left != "$bottom_left" &&
              $top_right != "$bottom_left" && $empty == "$backdrop" ]] &&
            xprop -id "$WINDOW" WM_WINDOW_ROLE | grep -q 'dopus-button-bank'; then
            r=0
        fi
    fi
fi
step "the GTK bank keeps three button colours and the empty cell shows the desktop" $r "($stage)"
r=1
if test_bank_window "Bank colours" > /dev/null; then
    eval "$(test_bank_window "Bank colours")"
    xd mousemove "$((X + WIDTH / 4))" "$((Y + HEIGHT * 3 / 4))" click 3
    wait_until "$(scaled 10)" grep -qx C "$right_click" && r=0
fi
step "a bank cell with only a right-button function receives a right click" $r

gtk_bank() {
    local id
    id=$(named_dialog "^$1$") && xprop -id "$id" WM_WINDOW_ROLE | grep -q 'dopus-button-bank' &&
        echo "$id"
}
flat_window= flat_pid=
if [[ -f $B/flat-bank ]] && dopus_cmd "+LoadButtons $(aros_path "$B/flat-bank")" &&
    wait_until "$(scaled 10)" gtk_bank "Flat bank"; then
    flat_window=$(gtk_bank "Flat bank")
    flat_pid=$(dialog_pid "$flat_window")
fi

# The lower left button meets the window edges and the empty cell. Find its
# top in the rendered grid so the test also works with a different GTK font.
bank_pixel() { "$B/root-pixel" "$((X + $1))" "$((Y + $2))"; }
cell_edges() {
    local left right top bottom inside
    left=$(bank_pixel 0 "$cell_y")
    right=$(bank_pixel "$cell_right" "$cell_y")
    top=$(bank_pixel 8 "$cell_top")
    bottom=$(bank_pixel 8 "$((HEIGHT - 1))")
    inside=$(bank_pixel 8 "$cell_y")
    [[ $left && $right && $inside && $left == "$top" && $right == "$bottom" &&
        $(bank_pixel 1 "$cell_y") == "$inside" && $(bank_pixel "$((cell_right - 1))" "$cell_y") == "$inside" &&
        $(bank_pixel 8 "$((cell_top + 1))") == "$inside" && $(bank_pixel 8 "$((HEIGHT - 2))") == "$inside" ]] || return 1
    if [[ $1 == flat ]]; then
        [[ $left == "$inside" && $right == "$inside" ]]
    elif [[ $1 == raised ]]; then
        ((16#$left > 16#$right))
    else
        ((16#$left < 16#$right))
    fi
}
raised=1 pressed=1 moved=1 actions=1 edited=1 other_open=1 button_edit=1 chosen=1 renamed=1 restored=1
if test_bank_window "Bank colours" > /dev/null; then
    eval "$(test_bank_window "Bank colours")"
    xd mousemove 1250 120
    pause 0.4
    cell_y=$((HEIGHT * 3 / 4))
    cell_right=$(((WIDTH + 1) / 2 - 1))
    fill=$(bank_pixel 8 "$cell_y")
    for ((cell_top = cell_y - 1; cell_top >= HEIGHT / 2; --cell_top)); do
        [[ $(bank_pixel 8 "$cell_top") != "$fill" ]] && break
    done
    cell_edges raised && raised=0
    xd mousemove "$((X + WIDTH / 4))" "$((Y + cell_y))" mousedown 1
    pause 0.5
    cell_edges pressed && pressed=0
    xd mouseup 1

    start_x=$X start_y=$Y
    xd mousemove "$((X + 30))" "$((Y + 8))" mousedown 1
    pause 0.3
    xd mousemove "$((X + 40))" "$((Y + 18))"
    pause 0.3
    xd mousemove "$((X + 90))" "$((Y + 48))"
    pause 0.3
    xd mouseup 1
    bank_moved() {
        eval "$(window_shell "$WINDOW")"
        ((X == start_x + 60 && Y == start_y + 40))
    }
    wait_until "$(scaled 5)" bank_moved && moved=0

    # Save through the Actions menu. Only the chosen bank should write the
    # fixture, so the timestamp is also evidence that the menu handled the key.
    touch -t 200001010000 "$swatches"
    touch "$B/before-menu-save"
    xd mousemove "$((X + 30))" "$((Y + 8))" click 3
    pause 0.5
    xd key s
    wait_until "$(scaled 8)" test "$swatches" -nt "$B/before-menu-save" && actions=0

    # The pencil edits the bank in GTK: the bank keeps its GTK window and the
    # Button Bank Editor and the Button Editor are GTK forms
    # (Modules/configopus/config_buttons_native.c; before, the bank turned
    # into an Intuition window, edited in the Intuition editors)
    bank_editor='Button Bank Editor: Bank colours'
    xd mousemove "$((X + WIDTH - 9))" "$((Y + 8))" click 1
    if wait_until "$(scaled 12)" named_dialog "^$bank_editor\$" > /dev/null; then
        if [[ $(gtk_bank "Bank colours") == "$WINDOW" && -z $(named_window '^Bank colours$') ]]; then
            edited=0
            [[ $flat_window && $flat_pid =~ ^[0-9]+$ && $(gtk_bank "Flat bank") == "$flat_window" &&
                $(dialog_pid "$flat_window") == "$flat_pid" ]] && other_open=0
        fi
        # Edit takes the button selected in the list (the first one)
        if named_key "$bank_editor" alt+e && focused 'Button Editor'; then
            xd key Escape
            wait_until "$(scaled 8)" no_list 'Button Editor' && button_edit=0
        fi
        # A button of the bank itself, chosen while the bank is edited
        if wait_until "$(scaled 8)" find_title "$bank_editor" > /dev/null; then
            xd mousemove "$((X + WIDTH * 5 / 8))" "$((Y + HEIGHT * 2 / 5))" click 1
            if focused 'Button Editor'; then
                xd key Escape
                wait_until "$(scaled 8)" no_list 'Button Editor' && chosen=0
            fi
        fi
        # A name from Bank Settings shows in the GTK bank at once
        if named_key "$bank_editor" alt+k && named_key 'Bank Settings: Bank colours' alt+n; then
            xd key ctrl+a BackSpace
            xd type --delay 25 'Bank renamed'
            xd key alt+p
            wait_until "$(scaled 10)" find_title 'Button Bank Editor: Bank renamed' > /dev/null &&
                wait_until "$(scaled 10)" gtk_bank 'Bank renamed' > /dev/null && renamed=0
        fi
        # Cancel gives the bank back as it was, in its GTK dock
        for title in 'Button Bank Editor: Bank renamed' "$bank_editor"; do
            focus_title "$title" && xd key Escape && break
        done
        if wait_until "$(scaled 8)" no_list 'Button Bank Editor: Bank renamed' &&
            wait_until "$(scaled 8)" no_list "$bank_editor" &&
            wait_until "$(scaled 10)" gtk_bank "Bank colours" > /dev/null && [[ -z $(named_window '^Bank colours$') ]]; then
            restored=0
        fi
    fi
fi
step "the four button edges form a one-pixel raised border" $raised
step "holding the primary button reverses the four edges" $pressed
step "dragging the top grip moves the filled bank without a modifier" $moved "(${start_x:-?},${start_y:-?} to ${X:-?},${Y:-?})"
step "right-clicking the grip opens the Actions menu and Save writes the bank" $actions
step "the pencil opens the GTK Button Bank Editor and Bank colours keeps its GTK window" $edited
step "the second bank keeps its GTK window while Bank colours is edited" $other_open
step "Edit in the Button Bank Editor opens the selected button in the GTK Button Editor" $button_edit
step "a button chosen in the GTK bank while it is edited opens in the Button Editor" $chosen
step "a name from Bank Settings shows in the GTK bank while it is edited" $renamed
step "Cancel gives Bank colours back its name in its GTK dock" $restored
close_bank "$swatches" "Bank colours"

r=1
if gtk_bank "Flat bank" > /dev/null; then
    eval "$(test_bank_window "Flat bank")"
    xd mousemove 1250 120
    pause 0.4
    cell_y=$((HEIGHT * 3 / 4))
    cell_right=$(((WIDTH + 1) / 2 - 1))
    [[ -n ${cell_top:-} ]] && cell_edges flat && r=0
    close_bank "$B/flat-bank" "Flat bank"
fi
step "the Borderless buttons setting keeps the edge pixels flat" $r

tall_bank=$B/tall-bank
last_button=$B/last-button
tall_buttons=()
for i in $(seq 1 26); do tall_buttons+=("Button $i|0|0|All"); done
tall_buttons+=("Last button|0|1|touch '$last_button'")
r=1
if load_bank "$tall_bank" "Tall GTK bank" "${tall_buttons[@]}"; then
    panel=$(gtk_window_named "Tall GTK bank")
    eval "$(window_shell "$panel")"
    if xprop -id "$panel" _NET_WM_STATE | grep -q '_NET_WM_STATE_SKIP_TASKBAR' &&
        (( HEIGHT <= 420 )); then
        xd mousemove --window "$panel" "$((WIDTH / 2))" "$((HEIGHT - HEIGHT / 54))" click 1
        wait_until "$(scaled 12)" test -e "$last_button" && r=0
    fi
fi
step "all 27 compact bank buttons are reachable without scrolling and the bank skips the taskbar" $r "${HEIGHT:-?} px"
close_bank "$tall_bank" "Tall GTK bank"

r=1
if load_bank "$native_bank" "Native bank" "Scan|0|0|ScanDir $(aros_path "$destination")/ NEW"; then
    panel=$(find_title 'Native bank')
    if xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-button-bank'; then
        eval "$(window_shell "$panel")"
        xd mousemove --window "$panel" "$((WIDTH / 2))" "$((HEIGHT - 12))" click 1
        wait_until "$(scaled 15)" xd search --onlyvisible --name 'native-bank-destination' && r=0
    fi
fi
step "the GTK button bank runs its saved DOpus action" $r
close_bank "$native_bank" "Native bank"

r=1 mixed=1 link=1
bank_drop=$B/native-bank-drop
bank_note=$B/native-bank-note.txt
printf 'file dropped on a button\n' > "$bank_note"
ln -sf "$bank_note" "$destination/drop-link"
if load_bank "$native_bank" "Native drop bank" "Receive|0|1|printf '%s' {f} > '$bank_drop'"; then
    panel=$(find_title 'Native drop bank')
    eval "$(window_shell "$panel")"
    if xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-button-bank' &&
        "$XDND_PEER" source $((X + WIDTH / 2)) $((Y + HEIGHT - 12)) "$bank_note" &&
        wait_until "$(scaled 12)" test -s "$bank_drop" && [[ $(cat "$bank_drop") == "$bank_note" ]]; then
        r=0
        rm -f "$bank_drop"
        "$XDND_PEER" source $((X + WIDTH / 2)) $((Y + HEIGHT - 12)) "$bank_note" "$destination/drop-link"
        [[ $? == 3 && ! -e $bank_drop ]] && mixed=0
        if "$XDND_PEER" source $((X + WIDTH / 2)) $((Y + HEIGHT - 12)) "$destination/drop-link" &&
            wait_until "$(scaled 12)" grep -Fxq "$destination/drop-link" "$bank_drop"; then
            link=0
        fi
    fi
fi
step "a file dropped on a GTK button reaches the saved function" $r
step "a GTK bank rejects a drop from different source directories" $mixed
step "a GTK bank passes the dropped link in its own directory" $link
close_bank "$native_bank" "Native drop bank"

r=1
if dopus_cmd "+Configure" && focused "List Format" &&
    xprop -id "$(find_title "List Format")" WM_CLASS | grep -q '"dopus-dialog"'; then
    xd key alt+u
    wait_until "$(scaled 10)" no_list "List Format" && r=0
fi
step "Configure opens the GTK lister format editor and accepts Use" $r

r=1 stage="new group requester"
# GUI and Memcheck share the Groups directory. Each drop must create a new shortcut.
group_name="Native icon group $$"
if new_group_menu && focused "Directory Opus Request"; then
    xd type "$group_name"
    xd key Return
    stage="GTK icon group"
    if focused "$group_name"; then
        panel=$(find_title "$group_name")
        if xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-icon-group'; then
            stage="drop a file"
            note=$B/native-group-note
            printf 'group fixture\n' > "$note"
            eval "$(window_shell "$panel")"
            if "$XDND_PEER" source $((X + WIDTH / 2)) $((Y + HEIGHT - 12)) "$note" &&
                wait_until "$(scaled 10)" test -s "$RUN_DIR/DOpus5/Groups/$group_name/${note##*/}"; then
                r=0
            fi
        fi
    fi
fi
step "the GTK icon group saves a dropped shortcut" $r "(stopped at: $stage)"
if focused "$group_name"; then
    xd key Escape
    wait_until "$(scaled 10)" no_list "$group_name"
fi

linux_frames "$frames_value"

# A group without the frames of the desktop is a window of DOpus with icons.
# Its shortcuts are files: GRP, the path and the position (none for the first
# two, far below the window for the last), read when the group opens.
group_name="Typed group $$"
shortcuts=$RUN_DIR/DOpus5/Groups/$group_name
group_window() { win=$(find_title "$group_name"); }
no_group_window() { ! group_window; }
group_opens() { wait_until "$(scaled 15)" group_window && eval "$(window_shell "$win")"; }
close_group() {
    xd mousemove $((X + 16)) $((Y + 10)) click 1
    wait_until "$(scaled 10)" no_group_window
}
# wheel <button>: ten notches over the icons
wheel() { xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click --repeat 10 --delay 60 "$1"; }
icon_drawer "$B/Amber" image-x-generic
icon_drawer "$B/Apple" application-x-executable
icon_drawer "$B/Zebra" drive-harddisk

r=1 stage="new group"
# the lister that a button of the bank opened lies over the icon
close_new_listers "$listers"
wait_screen "$(scaled 20)" 1
screen_part 0 0 700 50 > "$B/no-group.pnm"
if new_group_menu && wait_until "$(scaled 15)" new_dialog && focus_gtk_window "$(dialog_window)"; then
    xd type "$group_name"
    xd key Return
    stage="its window"
    if group_opens && close_group; then
        printf 'GRP\0%s\n' "$(aros_path "$B/Amber")" > "$shortcuts/Amber"
        printf 'GRP\0%s\n' "$(aros_path "$B/Apple")" > "$shortcuts/Apple"
        printf 'GRP\0%s\n\xd0\x07\x0a\0\0\0\0\0' "$(aros_path "$B/Zebra")" > "$shortcuts/Zebra"
        stage="its icon on the desktop"
        screen_part 0 0 700 50 > "$B/group.pnm"
        if read -r x y <<< "$(changed_centre "$B/group.pnm" "$B/no-group.pnm")" && [[ -n $y ]]; then
            xd mousemove "$x" "$y" click --repeat 2 --delay 120 1
            group_opens && xd windowfocus "$win" && r=0
        fi
    fi
fi
step "a group opens from its icon as a window of DOpus" $r "(stopped at: $stage)"
if [[ $r == 0 ]]; then
    name_keys a
    selects_icon image-x-generic "a letter selects the first icon of a group with that initial"
    name_keys a
    selects_icon application-x-executable "the same letter again selects the next one in the group"
    wheel 5
    r=1; wait_until "$(scaled 8)" selected_icon_is "" && r=0
    step "the wheel scrolls the icons of a group" $r
    wheel 4
    selects_icon application-x-executable "and back"
    name_keys z
    selects_icon drive-harddisk "an icon outside the window scrolls into it when selected by its name"
    xd key Return
    r=1; wait_until "$(scaled 10)" find_title '.*\.\.Zebra' > /dev/null && r=0
    step "Return opens the icon selected in the group" $r
    if [[ $r == 0 ]]; then
        eval "$(window_shell "$(find_title '.*\.\.Zebra')")"
        xd mousemove $((X + 16)) $((Y + 16)) click 1; pause 1
        eval "$(window_shell "$win")"
    fi
    close_group
    # Auto snapshot icon windows, on for this step. open_group: from its icon
    open_group() {
        xd mousemove "$x" "$y" click --repeat 2 --delay 120 1
        group_opens && wait_screen "$(scaled 10)" 1
    }
    r=1 from= there=
    auto_snapshot
    before=$(stamp "$shortcuts/Amber")
    shortcut_written() { [[ $(stamp "$shortcuts/Amber") != "$before" ]]; }
    if open_group && from=$(theme_centre image-x-generic) && [[ -n $from ]]; then
        drag_to "${from% *}" "${from#* }" $((${from% *} + 30)) $((${from#* } + 60))
        if wait_until "$(scaled 10)" shortcut_written && close_group && open_group; then
            there=$(theme_centre image-x-generic)
            [[ $there == "$((${from% *} + 30)) $((${from#* } + 60))" ]] && r=0
        fi
    fi
    step "an icon dragged in a group is there when the group opens again" $r "(from ${from:-?} to ${there:-?})"
    # DOpus remembers for the session where the window of a group was. The file
    # of its icon, which a drag writes, has an older place
    r=1 from= there=
    before=$(stamp "$shortcuts.info")
    icon_stored() { [[ $(stamp "$shortcuts.info") != "$before" ]]; }
    if group_window || open_group; then
        eval "$(window_shell "$win")"
        drag_to $((X + 100)) $((Y + 10)) $((X + 177)) $((Y + 60))
        eval "$(window_shell "$win")"
        from="$X $Y"
        if close_group; then
            drag_to "$x" "$y" $((x + 90)) "$y"
            x=$((x + 90))
            wait_until "$(scaled 10)" icon_stored && open_group && there="$X $Y" && [[ $there == "$from" ]] && r=0
        fi
    fi
    step "the window of a group stays where it was when its icon is dragged" $r "(at ${from:-?}, then ${there:-?})"
    if group_window; then close_group; fi
    auto_snapshot
fi
finish gui-banks
