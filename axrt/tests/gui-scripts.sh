#!/usr/bin/env bash
# The GTK Scripts editor edits the function for a runtime event. Save As
# writes a bank the existing dispatcher can run when a lister opens.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

script_window() { named_dialog "^$1$"; }
focus_script() { focus_gtk_window "$(script_window "$1")"; }
form_ready() {
    wait_until "$(scaled 12)" focus_script "$1" || return 1
    pause 0.6
}
open_scripts() {
    screen_menu 158 186 164
    form_ready "Scripts"
}
open_event() {
    # Search the actual list supplied by DOpus, including .scp extensions.
    xd key ctrl+f
    xd type --delay 40 "Open lister"
    pause 6
    xd key alt+e
    form_ready "Function Editor"
}
pick_value() {
    form_ready "$1" || return 1
    xd key ctrl+f
    xd type --delay 25 "$2"
    pause 6
    xd key alt+s
    form_ready "Instruction"
}
check_command_picker() {
    xd key alt+a
    form_ready "Instruction" || return 1
    xd key alt+h
    pick_value "Choose Command" "ScanDir" || return 1
    xd key alt+g
    pick_value "Choose Argument" "NEW" || return 1
    xd key ctrl+a ctrl+c
    pause 0.3
    local value
    value=$(timeout 3 "$CLIPBOARD_PEER" read)
    xd key Escape
    form_ready "Function Editor" && [[ $value == "ScanDir NEW" ]]
}
edit_shell() {
    xd key alt+a
    form_ready "Instruction" || return 1
    xd type --delay 12 "$1"
    xd mousemove --window "$(script_window Instruction)" 170 76 click 5; pause 0.4
    if [[ -n ${2:-} ]]; then
        xd key alt+h
        form_ready "Choose File" || return 1
        xd type --delay 15 "$2"
        xd key Return
        form_ready "Instruction" || return 1
    fi
    xd key alt+a
    form_ready "Function Editor"
}
export_command() {
    xd key alt+m
    form_ready "Export as Command" || return 1
    xd key ctrl+a
    xd type --delay 12 "$1"
    xd key Return
    form_ready "Function Editor" && [[ -s $1 ]]
}

put_instruction() {
    xd key alt+a
    form_ready "Instruction" || return 1
    [[ -z $1 ]] || xd type --delay 8 "$1"
    xd key alt+a
    form_ready "${2:-Function Editor}"
}
edit_empty_rows() {
    # Adding empty input leaves the function untouched. Clearing an existing
    # instruction removes it. Compare the command form including every row.
    export_command "$S/before-empty" && put_instruction "" && put_instruction "ScanDir RAM:" || return 1
    xd key alt+e
    form_ready "Instruction" || return 1
    xd key ctrl+a BackSpace alt+a
    form_ready "Function Editor" && export_command "$S/after-empty" && cmp -s "$S/before-empty" "$S/after-empty"
}
export_text() {
    xd key alt+x
    form_ready "Export as Text" || return 1
    xd type --delay 8 "$S/export.txt"
    xd key Return
    form_ready "Replace Text Export[?]" || return 1
    xd key "$1"
    form_ready "Function Editor"
}

S=$TEST_WORK/scripts
mkdir -p "$S"
marker=$S/opened
rejected=$S/cancelled
bank=$S/events
commandfile=$S/independent
filename="editor's shell command"
printf '#!/bin/sh\ntouch "%s"\n' "$marker" > "$AXRT_RAM_DIR/$filename"
r=1
open_scripts && open_event && check_command_picker && r=0
step "the command chooser supplies ScanDir and its NEW argument from the DOpus registry" $r

r=1
if form_ready "Function Editor" && edit_shell "touch '$rejected'"; then
    xd key Escape
    form_ready "Scripts" && open_event && edit_shell "sh" "RAM:$filename" && r=0
fi
step "Settings/Scripts accepts a shell command with an AxRT path containing spaces and a quote" $r

r=1; form_ready "Function Editor" && edit_empty_rows && r=0
step "empty new instructions are skipped and clearing an existing row removes it" $r

auto_marker=$S/shell-detected
r=1; form_ready "Function Editor" && put_instruction "touch '$auto_marker'" && r=0
step "an unrecognised internal command can be entered directly" $r

printf '%s\n' 'previous text export' > "$S/export.txt"
r=1
if form_ready "Function Editor" && export_text Escape && grep -Fxq 'previous text export' "$S/export.txt"; then
    export_text alt+r && ! grep -Fq 'previous text export' "$S/export.txt" &&
        grep -Fq "touch '$auto_marker'" "$S/export.txt" && r=0
fi
step "text export keeps the existing file on Cancel and replaces its contents on Replace" $r

r=1; form_ready "Function Editor" && export_command "$commandfile" && r=0
step "Function Editor exports the function as an editable DOpus command file" $r

r=1
if form_ready "Function Editor"; then
    xd key alt+u
    if form_ready "Scripts"; then
        xd key alt+v
        if form_ready "Save Scripts As"; then
            xd key ctrl+a
            xd type --delay 20 "$bank"
            xd key Return
            wait_until "$(scaled 10)" test -s "$bank" && grep -aFq "$AXRT_RAM_DIR/" "$bank" &&
                ! grep -aFq "touch '$rejected'" "$bank" && r=0
        fi
    fi
fi
step "Save As stores the assigned instruction and discards the cancelled function edit" $r

before=$(lister_ids)
dopus_cmd "+ScanDir RAM: NEW"
r=1; wait_until "$(scaled 15)" test -e "$marker" && wait_until "$(scaled 10)" test -e "$auto_marker" && [[ ! -e $rejected ]] && r=0
step "opening a lister runs both the explicit and automatically detected Linux shell commands" $r
close_new_listers "$before"

# EditCommand starts its own FunctionEditor task and waits for FUNCTIONEDIT_RETURN.
# The owner opens the command-description dialog only when it receives a function.
dopus_cmd "+EditCommand $(aros_path "$commandfile")"
r=1
if form_ready "Function Editor" && edit_shell "echo cancelled-standalone"; then
    xd key Escape
    wait_until "$(scaled 10)" no_dialog && ! grep -aFq cancelled-standalone "$commandfile" && r=0
fi
step "Cancel in a separately launched Function Editor preserves the command file" $r

dopus_cmd "+EditCommand $(aros_path "$commandfile")"
r=1
longline="echo $(printf '%01001d' 0) saved-standalone"
if form_ready "Function Editor" && edit_shell "$longline"; then
    ANSWERED_PID=$(dialog_pid "$(script_window "Function Editor")")
    xd key alt+s
    answer_dialog Return && wait_until "$(scaled 10)" grep -aFq "$longline" "$commandfile" && r=0
fi
step "Save returns the edited function to the calling command and updates its file" $r

# classic_editor <command...>: opens the command file in the classic editor,
# which DOpus takes when the helper of the GTK dialogs is missing, and runs
# the command once its window ("box") stands
classic_editor() (
    helper="$RUN_DIR/DOpus5/dopus-dialog"
    screen_menu 15 95 68
    wait_until "$(scaled 15)" execute_window || return 1
    focus_gtk_window "$(execute_window)" || return 1
    xd click 1 key ctrl+a BackSpace
    xd type --delay 15 "+EditCommand $(aros_path "$commandfile")"
    mv "$helper" "$helper.classic" || return 1
    trap '[[ ! -e $helper.classic ]] || mv "$helper.classic" "$helper"' EXIT
    xd key Return
    wait_until "$(scaled 15)" named_window '^Function Editor$' || return 1
    wait_screen "$(scaled 10)" 1
    read -r -a box <<< "$(named_window '^Function Editor$')"
    "$@"
)
restore_helper() { mv "$helper.classic" "$helper"; }

# The GTK-written command saved again: the two editors must support the same
# instruction length
classic_save() {
    local stamp
    restore_helper || return 1
    stamp=$(stat -c %y "$commandfile")
    xd mousemove $((box[1] + 45)) $((box[2] + box[4] - 13)) click 1
    answer_dialog Return || return 1
    saved() { [[ $(stat -c %y "$commandfile") != "$stamp" ]] && grep -aFq "$longline" "$commandfile"; }
    wait_until "$(scaled 12)" saved
}
r=1; classic_editor classic_save && r=0
step "the Intuition fallback keeps the entire long instruction written by GTK" $r

# LoadEnvironment closes the windows of DOpus and opens them again on its
# screen. The editor then gets the screen, not a window, as its parent
classic_reopened() {
    local before=${box[0]}
    restore_helper || return 1
    remote_cmd "LoadEnvironment DOpus5:Environment/default"
    reopened() {
        read -r -a box <<< "$(named_window '^Function Editor$')"
        [[ -n ${box[4]:-} && ${box[0]} != "$before" ]]
    }
    wait_until "$(scaled 20)" reopened && alive || return 1
    wait_screen "$(scaled 10)" 1
    reopened
    xd mousemove $((box[1] + box[3] - 45)) $((box[2] + box[4] - 13)) click 1
    no_editor() { [[ -z $(named_window '^Function Editor$') ]]; }
    wait_until "$(scaled 10)" no_editor
}
r=1; classic_editor classic_reopened && r=0
alive || r=1
step "the Intuition fallback opens again after an environment load" $r

# A command loaded from an older bank can contain a label even in an editor
# without the Label property. Start with the label selected.
labelled=$S/labelled
python3 - "$commandfile" "$labelled" <<'PYLABEL'
import struct
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
assert data[12:16] == b"FUNC"
size = int.from_bytes(data[16:20], "big")
payload = bytearray(data[20:20 + size])
struct.pack_into(">I", payload, 4, struct.unpack_from(">I", payload, 4)[0] | 8)
payload[22:22] = b"old-label\0" + struct.pack(">H", 5)
chunk = b"FUNC" + struct.pack(">I", len(payload)) + payload + bytes(len(payload) & 1)
Path(sys.argv[2]).write_bytes(b"FORM" + struct.pack(">I", len(chunk) + 4) + data[8:12] + chunk)
PYLABEL
dopus_cmd "+EditCommand $(aros_path "$labelled")"
r=1
if form_ready "Function Editor"; then
    xd key Home alt+e
    if form_ready "Instruction"; then
        label_win=$(script_window Instruction)
        xd key alt+h alt+g; pause 0.6
        if [[ $(script_window Instruction) == "$label_win" && -z $(script_window "Choose File") &&
              -z $(script_window "Choose Argument") ]]; then
            xd mousemove --window "$label_win" 170 76 click --repeat 5 4; pause 0.4
            xd key alt+h
            if form_ready "Choose Command"; then
                xd key Escape
                form_ready "Instruction" && r=0
            fi
        fi
        xd key Escape
    fi
fi
step "the Label type disables both pickers and choosing Command enables them again" $r
r=1
if form_ready "Function Editor"; then
    ANSWERED_PID=$(dialog_pid "$(script_window "Function Editor")")
    xd key alt+s
    clean_label() { ! grep -aFq old-label "$labelled" && grep -aFq "$longline" "$labelled"; }
    answer_dialog Return && wait_until "$(scaled 12)" clean_label && r=0
fi
step "an editor without a Label property removes stale labels when it returns the function" $r

bank_command_types() {
    local title=$1 path=$S/bank-$2
    screen_menu 158 186 "$2"
    form_ready "$title" || return 1
    xd key alt+a
    form_ready "New Entry" || return 1
    xd key ctrl+a
    xd type --delay 8 "Command types fixture"
    xd key alt+a
    form_ready "Instructions" && put_instruction "sCaNdIr RAM:" "Instructions" &&
        put_instruction "echo bank-command-test" "Instructions" || return 1
    xd key Escape
    form_ready "$title" || return 1
    xd key alt+v
    form_ready "Save Bank As" || return 1
    xd key ctrl+a
    xd type --delay 8 "$path"
    xd key Return
    wait_until "$(scaled 12)" test -s "$path" && python3 - "$path" <<'PYBANK'
import sys
from pathlib import Path
bank = Path(sys.argv[1]).read_bytes()
assert b"sCaNdIr RAM:\x00\x00\x00" in bank
assert b"echo bank-command-test\x00\x00\x01" in bank
PYBANK
}
r=1; bank_command_types "User Menus" 130 && r=0
step "User Menus keeps registered commands internal and converts unknown commands to Linux shell" $r
r=1; bank_command_types "Hotkeys" 146 && r=0
step "Hotkeys stores the correct instruction types using the live registry" $r

# Restore the normal bank for tests which run after this one.
dopus_cmd "+LoadEnvironment DOpus5:Environment/default"
finish gui-scripts
