#!/usr/bin/env bash
# Drive the installed GTK helper directly so the test can count raw-key
# messages and inspect the bytes that survive selection and editing.
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

helper=$1
work=$TEST_WORK/dialog-input
mkdir -p "$work"
fifo=$work/requests
mkfifo "$fifo"
exec 8<>"$fifo"
pid=
stop_helper() {
    if [[ -n $pid ]]; then
        kill "$pid" 2>/dev/null
        wait "$pid" 2>/dev/null
        pid=
    fi
}
trap 'stop_helper; exec 8>&-; rm -f "$fifo"' EXIT
open_helper() {
    : > "$work/replies"
    "$helper" < "$fifo" 8>&- > "$work/replies" &
    pid=$!
    cat >&8
    wait_until 8 grep -q '^shown' "$work/replies" || return 1
    window=$(gtk_window_named "$1")
    focus_gtk_window "$window"
}
reply_is() { grep -Fxq "$1" "$work/replies"; }

r=1
if open_helper 'Capture shortcuts' <<'FORM'
title Capture shortcuts
keyfinder _Key
text Found
show
FORM
then
    xd key ctrl+Return shift+Tab ctrl+Escape alt+t alt+k
    xd key Caps_Lock a Caps_Lock
    # Hold beyond X11's auto-repeat delay and then press the same key again.
    xd keydown F11; pause 2; xd keyup F11 key F11
    xd key Tab; pause 0.3; xd key space; pause 0.4
    xd key ctrl+a; xd type 'control a'; xd key Return Escape
    wait_until 5 reply_is 'code 0'
    expected=$(printf '%s\n' $((0x440008)) $((0x420001)) $((0x450008)) $((0x140010)) \
                            $((0x270010)) $((0x200000)) $((0x4b0000)) $((0x4b0000)))
    actual=$(sed -n 's/^rawkey //p' "$work/replies")
    [[ $actual == "$expected" ]] && reply_is 'lookup 636f6e74726f6c2061' && reply_is 'code 0' && r=0
fi
step "Key Finder captures modified navigation keys and mnemonics with Caps Lock or key repeat" $r "($actual)"
stop_helper

# Compare the actual GTK rendering of the Latin-2 and UTF-8 spellings.
# The same raw byte 0xb3 is a different character in Latin-1.
r=1
if open_helper 'Instruction rows' <<'FORM'
title Instruction rows
charset ISO-8859-2
okay 1
cancel-response 0
button Cancel
button Select
page
label Instructions
choice Empty
field 7 0 0 0 0
show
FORM
then
    row_pixels() { printf 'list-first %s\n' "$1" >&8; pause 0.4; xwd_sum -id "$window"; }
    raw=$(row_pixels $'Open \xb3.txt')
    utf=$(row_pixels 'Open ł.txt')
    other=$(row_pixels 'Open ³.txt')
    printf 'list-append Open \xb3.txt\n' >&8
    pause 0.4; xd key End Return
    wait_until 5 reply_is 'button 1' && reply_is 'field 0 31' &&
        [[ -n $raw && $raw == "$utf" && $raw != "$other" ]] && r=0
fi
step "Function Editor lists show incoming Latin-2 and UTF-8 names identically and return the appended row" $r
stop_helper

r=1
if open_helper 'Edit raw name' <<'FORM'
title Edit raw name
charset ISO-8859-2
okay 1
cancel-response 0
button Cancel
button Apply
page
label Instruction
value 4f70656e20b32e747874
field 3 0 255 0 0
show
FORM
then
    printf 'accept-form\n' >&8
    wait_until 5 reply_is 'button 1' && reply_is 'field 0 4f70656e20b32e747874' && r=0
fi
step "Applying an unchanged instruction preserves the original Linux filename bytes" $r
stop_helper

r=1
if open_helper 'Enter an integer' <<'FORM'
title Enter an integer
okay 1
cancel-response 0
button Cancel
button Apply
page
label Number
value 30
field 3 0 11 0 256
show
FORM
then
    xd key ctrl+a BackSpace
    xd type text
    xd key Return
    pause 0.4
    if ! reply_is 'button 1'; then
        xd key ctrl+a BackSpace minus 2 3 Return
        wait_until 5 reply_is 'button 1' && reply_is 'field 0 2d3233' && r=0
    fi
fi
step "A numeric requester rejects text and accepts a signed integer" $r
finish gui-dialog-input
