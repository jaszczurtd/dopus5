#!/usr/bin/env bash
# Changing a file name with and without its companion .info file, and
# MakeLink with and without SOFT.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

BUTTON_RENAME="754 236"
rename_settled() { no_dialog && no_requester && pause 1 && no_dialog && no_requester; }

# Rename pairs a selected file with the .info known to its lister. Remove
# that companion while the name requester is up so the second rename sees
# the stale entry. Keep it through a second rename to check both files move.
rename_pair() {
    local folder=$1 remove_icon=$2
    local window
    mkdir -p "$folder"
    printf 'image\n' > "$folder/a.png"
    cp "$RUN_DIR/USERSYS/Prefs/Env-Archive/SYS/def_Drawer.info" "$folder/a.png.info"
    goto_dir left "$folder" || return 1
    click "$BUTTON_NONE"; pause 0.5
    click_row "$ROW1"
    click "$BUTTON_RENAME"
    wait_until "$(scaled 10)" new_dialog || return 1
    window=$(dialog_window)
    xd windowfocus "$window"
    if [[ $remove_icon == yes ]]; then
        rm -- "$folder/a.png.info"
    fi
    xd key ctrl+a BackSpace
    xd type 'b.png'
    xd key Return

    wait_until "$(scaled 10)" rename_settled && [[ -f $folder/b.png && ! -e $folder/a.png ]] || {
        if has_dialog; then
            xd windowfocus "$(dialog_window)"; xd key Escape
        fi
        return 1
    }
    if [[ $remove_icon == yes ]]; then
        [[ ! -e $folder/b.png.info ]]
    else
        [[ -f $folder/b.png.info && ! -e $folder/a.png.info ]]
    fi
}

rename_pair "$TEST_WORK/dlg-missing-info" yes
step "Rename succeeds when the paired .info disappears while the form is open" $?
rename_pair "$TEST_WORK/dlg-existing-info" no
step "Rename moves a real .info with its file" $?

# MakeLink SOFT makes a symbolic link to the host path of the file, MakeLink
# alone a hard link (the same inode)
L=$TEST_WORK/links
rm -rf "$L"; mkdir -p "$L/to"; echo target > "$L/target.txt"
dopus_cmd "+MakeLink $(aros_path "$L/target.txt") TO=$(aros_path "$L/to") SOFT"
soft_linked() { [[ -L $L/to/target.txt ]]; }
r=1
wait_until "$(scaled 10)" soft_linked && [[ $(readlink "$L/to/target.txt") == "$L/target.txt" &&
    $(cat "$L/to/target.txt") == target ]] && r=0
step "MakeLink SOFT makes a symbolic link to the host path of the file" $r "($(readlink "$L/to/target.txt" 2>/dev/null))"
rm -f "$L/to/target.txt"
dopus_cmd "+MakeLink $(aros_path "$L/target.txt") TO=$(aros_path "$L/to")"
hard_linked() { [[ -f $L/to/target.txt && ! -L $L/to/target.txt ]]; }
r=1
wait_until "$(scaled 10)" hard_linked && [[ $(stat -c %i "$L/to/target.txt") == "$(stat -c %i "$L/target.txt")" ]] && r=0
step "MakeLink without SOFT makes a hard link" $r "($(stat -c '%i %h' "$L/to/target.txt" 2>/dev/null))"
rm -rf "$L"
finish gui-rename
