#!/usr/bin/env bash
# The image and file clipboard through the actual User Menu and lister popup,
# and Paste (from clipboard) as an entry of the User Menus editor.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

folder=$TEST_WORK/clipboard-drawer
# the desktop folder: the XDG desktop directory, as in gui-desktop.sh
desktop=$HOME/Desktop
fixture=$PICTURES/alpha.png
mkdir -p "$folder" "$desktop"

stop_peer() {
    if [[ -n ${peer:-} ]]; then
        kill "$peer" 2>/dev/null || true
        wait "$peer" 2>/dev/null || true
        peer=
    fi
}
trap stop_peer EXIT

own() {
    stop_peer
    "$CLIPBOARD_PEER" "$@" > "$TEST_WORK/clipboard-ready" &
    peer=$!
    wait_until "$(scaled 5)" grep -qx ready "$TEST_WORK/clipboard-ready"
}

# Read the actual file clipboard with a second X client. Cut a directory
# and a file together. Copy replaces the cut and restores the selected ink.
from=$TEST_WORK/clip-source
into=$TEST_WORK/clip-destination
mkdir -p "$from/sub" "$into"
echo data > "$from/sub/child"
echo file > "$from/a b:ż"
echo untouched > "$from/z"
file_offer() {
    local expected
    printf -v expected '%s\nfile://%s/sub\nfile://%s/a%%20b%%3A%%C5%%BC' "$1" "$from" "$from"
    [[ $(timeout 3 "$CLIPBOARD_PEER" read x-special/mate-copied-files) == "$expected" ]]
}
clip_ink() {
    xwd -root -silent > "$TEST_WORK/clip.xwd" &&
        "$XWDLINES" "$TEST_WORK/clip.xwd" $((left + 22)) $((ROW2 - 4)) 90 "$ROW_STEP" hist |
        awk 'NR <= 2 { print $1 }'
}
r=1
if right_lister && goto_dir right "$into" && goto_dir left "$from" &&
    read -r _ left _ <<< "$(lister_window left)"; then
    wait_screen "$(scaled 10)" 1
    click_row "$ROW1" "$ROW2"
    read -r paper ink_before <<< "$(clip_ink | xargs)"
    xd key ctrl+x
    if wait_until "$(scaled 5)" file_offer cut; then
        pause 0.6
        read -r _ ink_cut <<< "$(clip_ink | xargs)"
        xd key ctrl+c
        if wait_until "$(scaled 5)" file_offer copy; then
            pause 0.6
            read -r _ ink_after <<< "$(clip_ink | xargs)"
            [[ $ink_before == "$ink_after" ]] && half_ink "$ink_before" "$paper" "$ink_cut" && r=0
        fi
    fi
fi
step "Ctrl+X halves the opacity of selected text and Ctrl+C restores it and replaces the cut" $r \
    "(ink ${ink_before:-?}, ${ink_cut:-?}, ${ink_after:-?} over ${paper:-?})"

selected_ink() {
    local colour
    read -r _ colour <<< "$(clip_ink | xargs)"
    [[ -n $colour && $colour == "$1" ]]
}
r=1
xd key ctrl+x
if wait_until "$(scaled 5)" file_offer cut && wait_until "$(scaled 5)" selected_ink "$ink_cut" &&
    own write "plain text" && wait_until "$(scaled 5)" selected_ink "$ink_before"; then
    r=0
fi
stop_peer
step "another program taking the clipboard restores the cut rows" $r

clip_moved() {
    [[ ! -e $from/sub && ! -e $from/'a b:ż' && -e $from/z &&
        $(cat "$into/sub/child" 2>/dev/null) == data && $(cat "$into/a b:ż" 2>/dev/null) == file ]]
}
r=1
xd key ctrl+x
if wait_until "$(scaled 5)" file_offer cut && activate_lister right; then
    xd key ctrl+v
    wait_until "$(scaled 12)" clip_moved && ! file_offer cut && r=0
fi
step "Ctrl+V moves a cut directory and UTF-8 file and consumes the cut selection" $r

same_image() {
    local original=$1 saved=$2
    [[ -s $saved ]] &&
        pngtopnm "$saved" > "$TEST_WORK/clipboard-result.ppm" 2>/dev/null &&
        pngtopnm "$original" > "$TEST_WORK/clipboard-expected.ppm" 2>/dev/null &&
        cmp -s "$TEST_WORK/clipboard-expected.ppm" "$TEST_WORK/clipboard-result.ppm" &&
        pngtopnm -alpha "$saved" > "$TEST_WORK/clipboard-result.pgm" 2>/dev/null &&
        pngtopnm -alpha "$original" > "$TEST_WORK/clipboard-expected.pgm" 2>/dev/null &&
        cmp -s "$TEST_WORK/clipboard-expected.pgm" "$TEST_WORK/clipboard-result.pgm"
}

r=1
if goto_dir left "$folder" && own write-image "$fixture" && paste_clipboard_item popup; then
    wait_until "$(scaled 12)" same_image "$fixture" "$folder/Clipboard.png" && r=0
fi
step "the lister popup saves image pixels and alpha from the clipboard" $r

r=1
if paste_clipboard_item menu && wait_until "$(scaled 12)" same_image "$fixture" "$folder/Clipboard-2.png" &&
    same_image "$fixture" "$folder/Clipboard.png"; then
    r=0
fi
step "the User Menu saves a second image without replacing an existing file" $r

r=1
wait_screen "$(scaled 8)" 1
if popup_item "$ROW1" 150 && wait_until "$(scaled 12)" same_image "$fixture" "$folder/Clipboard-3.png"; then
    r=0
fi
step "Paste between Copy and Rename on a file saves the clipboard image with its alpha" $r

r=1
mkdir -p "$TEST_WORK/clipboard-source"
printf 'file clipboard\n' > "$TEST_WORK/clipboard-source/from-clipboard.txt"
if own write-type x-special/mate-copied-files "$(printf 'copy\nfile://%s/clipboard-source/from-clipboard.txt' "$TEST_WORK")" &&
    paste_clipboard_item menu && wait_until "$(scaled 12)" cmp -s "$TEST_WORK/clipboard-source/from-clipboard.txt" "$folder/from-clipboard.txt"; then
    r=0
fi
step "the editable User Menu still pastes a copied file" $r

# If the owner exits between SelectionRequest and SelectionNotify, the
# next Copy Path must still reach a different X11 client.
copied_folder() { [[ $(timeout 3 "$CLIPBOARD_PEER" read) == "$folder" ]]; }
r=1
if own drop && wait_until "$(scaled 8)" grep -qx requested "$TEST_WORK/clipboard-ready" &&
    wait "$peer"; then
    peer=
    if read -r _ x y _ height < <(lister_window left) &&
        path_menu "$((x + 196))" "$((y + height - 35))" 3 &&
        wait_until "$(scaled 12)" copied_folder; then
        r=0
    fi
fi
step "Copy Path recovers when the clipboard owner exits during a read" $r

r=1
screen_menu 70 80 116
gone_all() { [[ -z $(lister_window left) && -z $(lister_window right) ]]; }
if wait_until "$(scaled 15)" gone_all && own write-image "$fixture" && paste_clipboard_item menu; then
    wait_until "$(scaled 12)" same_image "$fixture" "$desktop/Clipboard.png" && r=0
fi
step "the User Menu saves the image to the desktop with all listers closed" $r

# The User Menus editor holds the entry, after a separator: its Save As
# writes the bank it edits (and then uses it, as Use does)
focus_named() { focus_gtk_window "$(gtk_window_named "$1")"; }
gtk_focused() {
    wait_until "$(scaled 15)" gtk_window_named "$1" > /dev/null &&
        wait_until "$(scaled 5)" focus_named "$1"
}
# labels of the buttons of a bank file, one per line
bank_labels() { strings -n 3 "$1" | awk 'previous == "BUTN" { print } { previous = $0 }'; }
saved=$TEST_WORK/clipboard-user-menu
rm -f "$saved"
r=1 stage="the editor"
screen_menu 158 186 130
if gtk_focused "User Menus" && pause 2 && stage="Save As" && xd key alt+v &&
    stage="the file form" && gtk_focused "Save Bank As" && pause 1; then
    xd mousemove --window "$(gtk_window_named "Save Bank As")" 215 34 click 1
    xd key ctrl+a BackSpace
    xd type --delay 25 "$saved"
    xd key Return
    stage="the saved bank"
    if wait_until "$(scaled 15)" test -s "$saved"; then
        stage="the last labels: $(bank_labels "$saved" | tail -n 2 | paste -sd '|')"
        [[ $(bank_labels "$saved" | tail -n 2 | paste -sd '|') == '---|Paste (from clipboard)' ]] &&
            strings -n 3 "$saved" | grep -qx PasteClipboard && r=0
    fi
fi
step "the User Menus editor lists Paste (from clipboard) after a separator" $r "(stopped at: $stage)"
no_menus() { [[ -z $(gtk_window_named "User Menus") && -z $(gtk_window_named "Save Bank As") ]]; }
for _ in 1 2 3; do
    wait_until "$(scaled 5)" no_menus && break
    xd key Escape; pause 1
done

rm -f "$desktop/Clipboard.png"
if gone_all; then
    dopus_cmd "+ScanDir $(aros_path "$folder") NEW"
fi
finish gui-clipboard
