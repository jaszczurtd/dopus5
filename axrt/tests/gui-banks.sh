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

native_bank=$B/native-bank
destination=$B/native-bank-destination
mkdir -p "$destination"
frames_value=$(cat "$RUN_DIR/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames" 2>/dev/null || echo 0)
linux_frames 1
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

r=1
bank_drop=$B/native-bank-drop
bank_note=$B/native-bank-note.txt
printf 'file dropped on a button\n' > "$bank_note"
if load_bank "$native_bank" "Native drop bank" "Receive|0|1|printf '%s' {f} > '$bank_drop'"; then
    panel=$(find_title 'Native drop bank')
    eval "$(window_shell "$panel")"
    if xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-button-bank' &&
        "$XDND_PEER" source $((X + WIDTH / 2)) $((Y + HEIGHT - 12)) "$bank_note" &&
        wait_until "$(scaled 12)" test -s "$bank_drop" && [[ $(cat "$bank_drop") == "$bank_note" ]]; then
        r=0
    fi
fi
step "a file dropped on a GTK button reaches the saved function" $r
close_bank "$native_bank" "Native drop bank"

r=1
if dopus_cmd "+Configure" && focused "List Format" &&
    xprop -id "$(find_title "List Format")" WM_CLASS | grep -q '"dopus-dialog"'; then
    xd key alt+u
    wait_until "$(scaled 10)" no_list "List Format" && r=0
fi
step "Configure opens the GTK lister format editor and accepts Use" $r

new_group_menu() (
    local before parent child WINDOW X Y WIDTH HEIGHT
    before=$(windows_now)
    screen_menu 111
    trap 'xd mouseup 3' EXIT
    for parent in $(new_windows "$before"); do
        eval "$(window_shell "$parent")"
        ((HEIGHT > 200)) && break
    done
    [[ -n $parent ]] && ((HEIGHT > 200)) || return 1
    before=$(windows_now)
    xd mousemove $((X + WIDTH / 2)) $((Y + 10))
    child_menu() { [[ -n $(new_windows "$before") ]]; }
    wait_until "$(scaled 8)" child_menu || return 1
    child=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$child")"
    xd mousemove $((X + WIDTH / 2)) $((Y + 10 + 2 * 18)); pause 0.4
)

r=1 stage="new group requester"
group_name="Native icon group"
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
finish gui-banks
