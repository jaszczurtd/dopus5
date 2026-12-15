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

# The startup progress window gains rows after mapping. Measure the outside
# of the frame, since centering the GTK client alone misses the title bar.
progress_centered() {
    local WINDOW X Y WIDTH HEIGHT display_width display_height left right top bottom dx dy
    [[ -n $window ]] && eval "$(window_shell "$window")" && [[ -n ${HEIGHT:-} ]] || return 1
    read -r display_width display_height <<< "$(xd getdisplaygeometry)"
    read -r left right top bottom <<< "$(xprop -id "$window" -notype _NET_FRAME_EXTENTS 2>/dev/null |
        sed -n 's/^.*= \([0-9]*\), \([0-9]*\), \([0-9]*\), \([0-9]*\)$/\1 \2 \3 \4/p')"
    dx=$((2 * X + WIDTH - ${left:-0} + ${right:-0} - display_width))
    dy=$((2 * Y + HEIGHT - ${top:-0} + ${bottom:-0} - display_height))
    ((HEIGHT > $1 && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1))
}

r=1
if open_helper 'Startup Progress' <<'PROGRESS'
title Startup Progress
progress 1
progress-center 1
show
PROGRESS
then
    if wait_until 5 progress_centered 0; then
        read -r initial_height <<< "$(xwininfo -id "$window" | awk '/^  Height:/ {print $2}')"
        printf 'progress-state -1 40 537461727475702050726f6772657373 4c6f6164696e67   \n' >&8
        wait_until 5 progress_centered "$initial_height" && r=0
    fi
fi
step "startup progress stays centered on the screen when its rows appear" $r
stop_helper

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
stop_helper

# A font field (DIALOG_FIELD_FONT): Space on its button opens the font
# chooser of GTK; another size makes an outline font of AxRT in the font
# directory of the form (Library/linux_font_writer.c), answered as
# "<name>.font/<YSize>"; a form with that value shows the same size again,
# so choosing it changes and writes nothing
fonts=$work/fonts
to_hex() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n'; }
font_form() {
    printf 'title Font check\nokay 1\ncancel-response 0\nbutton Cancel\nbutton Apply\nfont-dir %s\n%spage\nlabel Font\nvalue %s\nfield 12 0 83 0 0\nshow\n' \
        "$(to_hex "$fonts")" "$2" "$(to_hex "$1")"
}
font_chooser() { gtk_window_named Font; }
no_font_chooser() { [[ -z $(font_chooser) ]]; }
# choose_size <points>: in the chooser of the focused font button, the size
# (after the search, the list, the preview and the slider), then Select
choose_size() {
    xd key space
    wait_until 5 font_chooser > /dev/null && focus_gtk_window "$(font_chooser)" || return 1
    xd key Tab Tab Tab Tab; pause 0.3
    xd key ctrl+a; xd type "$1"; xd key Tab; pause 0.3
    xd key alt+s
    wait_until 5 no_font_chooser
}
r=1 value=
if open_helper 'Font check' < <(font_form 'Linux Desktop.font/13' ''); then
    if choose_size 14; then
        printf 'accept-form\n' >&8
        wait_until 5 reply_is 'button 1'
    fi
    value=$(sed -n 's/^field 0 //p' "$work/replies" | perl -ne 'chomp; print pack("H*", $_)')
    name=${value%/*}
    [[ $value =~ ^[^/]+\.font/[0-9]+$ && $(od -An -tx1 "$fonts/$name" 2>/dev/null | tr -d ' \n') == 0f030000 &&
        -s $fonts/${name%.font}.otag ]] && r=0
fi
step "A font field makes another size chosen in GTK an outline font in the font directory of its form" $r "($value)"
stop_helper
r=1
otag=$fonts/${name%.font}.otag
inode=$(stat -c %i "$otag" 2>/dev/null)
if [[ -n $inode ]] && open_helper 'Font check' < <(font_form "$value" $'changes-only 1\n'); then
    if choose_size 14; then
        printf 'accept-form\n' >&8
        wait_until 5 reply_is 'button 1' && ! grep -q '^field ' "$work/replies" &&
            [[ $(stat -c %i "$otag") == "$inode" ]] && r=0
    fi
fi
step "A font field shows the size of its font again: the same size changes and writes nothing" $r
stop_helper

ppmmake '#ff00ff' 1600 900 > "$work/zoom.ppm"
viewer_request() {
    printf 'title Viewer check\nviewer %d 0 -1 -1 480 320\nviewer-path %s\nshow\n' \
        "$1" "$(printf %s "$2" | od -An -v -tx1 | tr -d ' \n')"
}
colour_pixels() {
    xwd -id "$window" -silent 2>/dev/null | xwdtopnm 2>/dev/null | pamdepth 255 2>/dev/null |
        LC_ALL=C RGB="$1" perl -0777 -ne 'BEGIN { $rgb = pack("H*", $ENV{RGB}) } print scalar(() = /\Q$rgb\E/g)'
}
r=1 selected=1
if open_helper 'Viewer check' < <(viewer_request 5 "$work/zoom.ppm"); then
    drawn() { before=$(colour_pixels ff00ff); (( before > 10000 )); }
    if wait_until 5 drawn; then
        xd key alt+o
        shrunk() { local n; n=$(colour_pixels ff00ff); (( n > before / 2 && n < before * 4 / 5 )); }
        wait_until 5 shrunk && r=0
    fi
    xd key q
    wait_until 5 reply_is 'code 2' && selected=0
fi
step "Zoom out shrinks an image that was fitted to a smaller window" $r
step "Q keeps the current Show entry selected" $selected
stop_helper
r=1
if open_helper 'Viewer check' < <(viewer_request 5 "$work/zoom.ppm"); then
    xd key Delete
    wait_until 5 reply_is 'code 3' && r=0
fi
step "Delete marks the current Show entry for the caller" $r
stop_helper

printf '\23331mMMMMMMMM\2330m\n' > "$work/ansi"
r=1
if open_helper 'Viewer check' < <(viewer_request 4 "$work/ansi"); then
    red_text() { (( $(colour_pixels cf2a27) > 5 )); }
    wait_until 5 red_text && r=0
fi
step "SmartRead recognises single-byte Amiga CSI colour sequences" $r
stop_helper

printf '\001\002\003\004\005\006' > "$work/binary"
r=1
if open_helper 'Viewer check' < <(viewer_request 4 "$work/binary"); then
    copied_hex() {
        xd key ctrl+a ctrl+c
        [[ $(timeout 1 "$CLIPBOARD_PEER" read) == *'01 02 03 04 05 06'* ]]
    }
    wait_until 5 copied_hex && r=0
fi
step "SmartRead opens a binary file with no NUL bytes in hex" $r
finish gui-dialog-input
