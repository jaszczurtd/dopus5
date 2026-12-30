#!/usr/bin/env bash
# gui-access.sh: the Linux permissions of the Access column, after
# gui-info.sh. An in-place edit (middle button) of the column of a file:
# Shift+Left goes to its first letter, digits set owner, group and others
# as in chmod, s and t the set-ID and sticky bits, Return sets them on the
# host (Program/lister_edit.c, Program/linux_mode_host.c), Escape keeps the
# file as it was, Backspace gives a drawer rwxr-xr-x. PrintDir then prints
# the new letters. Protect on the selected file opens the GTK window of
# Linux permissions (Library/linux_dialog_mode.h): on the page Special,
# Set user ID set and OK add it; on All users, Write set for all adds it for
# owner, group and others, and the set-ID bit stays. DateStamp sets the date
# of the file from a line longer than its parser has room for.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
A=$TEST_WORK/access
mkdir -p "$A/file" "$A/drawer/Drawer" || exit 1
printf 'text\n' > "$A/file/Plain"
chmod 0644 "$A/file/Plain" && chmod 0700 "$A/drawer/Drawer" || exit 1

mode_is() { [[ $(stat -c %a "$1") == "$2" ]]; }
# shows <name> <letters>: PrintDir of the left lister lists the entry with
# those letters. The lister rereads after a change and ignores a middle
# click until then.
shows() { local rows; rows=$(listing) && grep -Eq "^$1 +.*$2\$" <<< "$rows"; }
# changed <path> <mode> <letters>: the file has the mode, the lister shows it
changed() {
    wait_until "$(scaled 10)" mode_is "$1" "$2" &&
        wait_until "$(scaled 10)" shows "$(basename "$1")" "$3"
}

# edit_access <keys...>: an in-place edit of the Access column of the first
# row of the left lister, from its first letter
edit_access() {
    local w X Y WIDTH HEIGHT WINDOW
    read -r w _ <<< "$(lister_window left)"
    eval "$(window_shell "$w")"
    xd mousemove $((X + WIDTH - 150)) "$ROW1" click 2; pause 1
    xd key shift+Left; pause 0.3
    for key in "$@"; do
        xd key "$key"; pause 0.2
    done
}

goto_dir left "$A/file" || exit 1
edit_access 7 5 0 Return
changed "$A/file/Plain" 750 'rwxr-x---'
step "digits in the Access column set the permissions of the file" $? "($(stat -c %a "$A/file/Plain"))"

edit_access s Right Right Right s t Return
changed "$A/file/Plain" 7750 'rwsr-s--T'
step "s and t set the set-ID and sticky bits, which PrintDir shows" $? \
    "($(stat -c %a "$A/file/Plain"): $(listing | grep '^Plain'))"

edit_access 0 0 0 Escape
pause 2
mode_is "$A/file/Plain" 7750 && shows Plain 'rwsr-s--T'
step "Escape leaves the permissions as they were" $? "($(stat -c %a "$A/file/Plain"))"

goto_dir left "$A/drawer" || exit 1
edit_access BackSpace Return
changed "$A/drawer/Drawer" 755 'rwxr-xr-x'
step "Backspace gives a drawer rwxr-xr-x" $? "($(stat -c %a "$A/drawer/Drawer"))"

# protect_page <page> <field key> <choice>: Protect on the first file of
# the left lister, the page (from 0) in the list at the left of the window,
# the choice (from 0) of the field with that key, and OK
protect_page() {
    local window i WINDOW X Y WIDTH HEIGHT
    click "$BUTTON_NONE"; pause 0.5
    click_row "$ROW1"
    remote_cmd Protect
    wait_until "$(scaled 20)" new_dialog || return 1
    window=$(dialog_window)
    ANSWERED_PID=$(dialog_pid "$window")
    focus_gtk_window "$window" || return 1
    eval "$(window_shell "$window")"
    # GTK themes give the sidebar rows different heights. Focus the
    # first row and navigate by page, as in the Environment editor.
    xd mousemove $((X + 50)) $((Y + 57)) click 1; pause 0.5
    xd key Home
    for ((i = 0; i < $1; i++)); do
        xd key Down; pause 0.3
    done
    pause 0.5
    xd key "alt+$2"; pause 0.3
    xd key Home; pause 0.2
    for ((i = 0; i < $3; i++)); do
        xd key Down; pause 0.2
    done
    xd key alt+o
    wait_until "$(scaled 10)" no_dialog
}

chmod 0640 "$A/file/Plain"
goto_dir left "$A/file" || exit 1
protect_page 3 u 1 && changed "$A/file/Plain" 4640 'rwSr-----'
step "Protect: Set user ID on the page Special sets it" $? "($(stat -c %a "$A/file/Plain"))"
protect_page 4 w 1 && changed "$A/file/Plain" 4662 'rwSrw--w-'
step "Protect: Write set for all users adds it for each, the set-ID bit stays" $? \
    "($(stat -c %a "$A/file/Plain"))"

has_dialog && focus_gtk_window "$(dialog_window)" && xd key Escape
click "$BUTTON_NONE"; pause 0.5

# DATE of DateStamp takes the rest of its line, however long that is
remote_cmd "DateStamp NAME $(aros_path "$A/file/Plain") DATE 01-Jan-01 12:34:56 $(printf '%0300d' 0)"
dated() { [[ $(date -r "$A/file/Plain" '+%F %T') == "2001-01-01 12:34:56" ]]; }
wait_until "$(scaled 10)" dated && alive
step "DateStamp takes a date followed by 300 more characters" $? "($(date -r "$A/file/Plain" '+%F %T'))"
finish gui-access
