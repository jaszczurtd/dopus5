#!/usr/bin/env bash
# The Linux file chooser from the Environment module and from file commands.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

chooser() {
    local id
    id=$(dialog_window)
    [[ -n $id && ( -z ${1:-} || $(xd getwindowname "$id") == "$1" ) ]] || return 1
    printf '%s\n' "$id"
}
no_chooser() { [[ -z $(chooser) ]]; }
focus_chooser() {
    wait_until "$(scaled 20)" chooser "$@" || return 1
    xd windowfocus "$(chooser "$@")" || return 1
    pause 1
}
chooser_location() {
    xd key ctrl+l; pause 0.4
    xd key ctrl+a
    xd type --delay 0 "$1"; pause 0.5
    xd key Return
}
cancel_chooser() {
    if chooser >/dev/null; then
        xd windowfocus "$(chooser)" key Escape
        wait_until "$(scaled 5)" no_chooser
    fi
}

P=$TEST_WORK/filereq
rm -rf "$P"; mkdir -p "$P/source"

BANK=$P/chooser.bank
mkdir -p "$P/pick with spaces"
printf 'chosen\n' > "$P/pick with spaces/open sample.txt"
printf 'colon\n' > "$P/pick with spaces/a:colon.txt"
eval_bank() {
    eval "$(test_bank_window "Chooser test")"
    bx=$((X + WIDTH * 3 / 4))
    row_height=$((HEIGHT / 3))
    by=$((Y + row_height / 2))
}
press() {
    activate_lister left
    xd mousemove "$bx" $((by + row_height * $1)) click 1
}
got() { [[ -s $1 ]]; }
r=1
load_bank "$BANK" "Chooser test" \
    "Open|0|1|cat {RfPick a file} > $P/open.txt" \
    "Save|0|1|printf 'saved' > {RFPick a filename:ROOT:${P#/}/pick with spaces/}" \
    "Folder|0|1|printf '%s' {RdPick a folder} > $P/folder.txt" && r=0
step "the test bank opens" $r
bank_open=$r

# Browse... of the desktop picture (Backgrounds, the second tab of Desktop:
# Alt+D, then Tab to the button) opens the chooser of GTK over the
# Environment editor; Escape cancels it, Escape again the editor
picker() { named_dialog '^Choose a file$'; }
no_picker() { [[ -z $(picker) ]]; }
r=1
if gtk_env_page 3 1; then
    xd key alt+d Tab Return
    if wait_until "$(scaled 20)" picker && focus_gtk_window "$(picker)"; then
        xd key Escape
        wait_until "$(scaled 5)" no_picker && r=0
    fi
    focus_gtk_window "$(gtk_env_editor)" && xd key Escape
    wait_until "$(scaled 20)" no_env_editor || r=1
fi
step "Browse... of the desktop picture in the Environment editor opens the chooser and Escape cancels it" $r

window_gone() { ! windows_now | grep -qx "$1"; }
close_lister() {
    local id x y
    read -r id x y _ <<< "$1"
    xd windowraise "$id"; pause 0.2
    xd mousemove $((x + 16)) $((y + 13)) click 1
    wait_until "$(scaled 10)" window_gone "$id"
}
close_other_listers() {
    local window
    # Device lists from the preceding test can cover the destination's
    # close gadget. They can also appear in Copy's destination selection.
    while window=$(named_window '^Device List$'); do
        close_lister "$window" || return 1
    done
    if window=$(lister_window right); then
        close_lister "$window" || return 1
    fi
}

# No destination lister, so Copy asks the chooser for a folder. A relative
# path in GTK's location entry resolves from the initial folder (HOME:).
home=$(getent passwd "$(id -u)" | cut -d: -f6)
# AxRT takes HOME: from passwd, so give each run its own drawer there.
if [[ -z $home ]] || ! home_fixture=$(mktemp -d -- "$home/dopus-filereq.XXXXXXXX"); then
    echo "FAIL could not create the file requester fixture in HOME:"
    exit 1
fi
D=${home_fixture##*/}
trap 'rm -rf -- "$home_fixture"' EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
deep=$D
while ((${#deep} < 700)); do
    deep+=/$(printf '%0120d' 0)
done
mkdir -p "$home/$deep"
echo home > "$P/source/start.txt"
copied() { [[ -f $home/$deep/start.txt ]]; }
r=1
if goto_dir left "$P/source" && close_other_listers; then
    click_row "$ROW1"
    click "$BUTTON_COPY"
    if focus_chooser; then
        chooser_location "$deep"
        wait_until "$(scaled 15)" copied && r=0
    fi
fi
step "Copy accepts a path over 512 bytes relative to the home directory" $r
cancel_chooser

mkdir -p "$home/$deep/moved"
moved() { [[ -f $home/$deep/moved/start.txt && ! -e $P/source/start.txt ]]; }
r=1
if goto_dir left "$P/source"; then
    click "$BUTTON_ALL"
    dopus_cmd '+Move'
    if focus_chooser; then
        chooser_location "$home/$deep/moved"
        wait_until "$(scaled 15)" moved && r=0
    fi
fi
step "Move uses the full destination returned by the chooser" $r
cancel_chooser
rm -rf -- "$home_fixture"

if [[ $bank_open == 0 ]]; then
    eval_bank
    press 0
    r=1
    if focus_chooser 'Pick a file'; then
        chooser_location "$P/pick with spaces/open sample.txt"
        wait_until "$(scaled 15)" got "$P/open.txt" && [[ $(cat "$P/open.txt") == chosen ]] && r=0
        cancel_chooser
    fi
    step "Open returns the selected path with spaces" $r

    rm -f "$P/open.txt"
    press 0
    r=1
    if focus_chooser 'Pick a file'; then
        chooser_location "$P/pick with spaces/a:colon.txt"
        wait_until "$(scaled 15)" got "$P/open.txt" && [[ $(cat "$P/open.txt") == colon ]] && r=0
        cancel_chooser
    fi
    step "Open returns a selected file with ':' in its name" $r

    press 1
    r=1
    if focus_chooser 'Pick a filename'; then
        xd key ctrl+a
        xd type --delay 15 'save sample.txt'; pause 0.5
        xd key Return
        wait_until "$(scaled 15)" got "$P/pick with spaces/save sample.txt" &&
            [[ $(cat "$P/pick with spaces/save sample.txt") == saved ]] && r=0
        cancel_chooser
    fi
    step "Save returns a filename that did not exist" $r

    press 2
    r=1
    if focus_chooser 'Pick a folder'; then
        chooser_location "$P/pick with spaces"
        wait_until "$(scaled 15)" got "$P/folder.txt" &&
            [[ $(cat "$P/folder.txt") == "$P/pick with spaces/" ]] && r=0
        cancel_chooser
    fi
    step "a drawer-only request returns a folder with spaces" $r
    activate_lister left
    r=1; close_bank "$BANK" "Chooser test" && r=0
    step "the test bank closes" $r
fi

# Convert Theme starts with #?.theme. Applying an AmigaDOS alternation
# makes a .txt source eligible and leads to the destination chooser.
r=1
theme="$P/theme source.txt"
printf '[Theme]\n' > "$theme"
activate_lister left
click "$BUTTON_NONE"
dopus_cmd '+ConvertTheme'
if focus_chooser 'Select Theme To Convert'; then
    xd key alt+p ctrl+a
    xd type --delay 0 '#?.(theme|txt)'
    xd key Return; pause 0.5
    chooser_location "$theme"
    focus_chooser 'Enter Name of Theme File To Save' && r=0
fi
step "Convert Theme applies an edited DOS pattern and accepts a matching file" $r
cancel_chooser
finish gui-filereq
