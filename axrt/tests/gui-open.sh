#!/usr/bin/env bash
# gui-open.sh: a double-click on a file that no DOpus filetype claims opens
# it the way a Linux file manager does. A Linux program and a #! script with
# the execute bit run as Linux processes in the file's drawer, without the
# variables that only DOpus needs (DOPUS_HOST_*, a preloaded sanitizer); a
# text file, a PNG picture and a script without the execute bit go to
# xdg-open. For a file of a type that the desktop has no program for, DOpus
# asks as it does about a file it cannot identify; a file that the user may
# not read gives an error requester. Open With lists the applications of the
# Linux desktop and starts the chosen one through gio launch. run-tests.sh
# makes the desktop application (for plain text and PNG pictures) and puts a
# recording xdg-open and gio first in PATH; they write "<working
# directory>|<arguments>" to $TEST_WORK/xdg-open.log and gio.log. The
# programs leave their marks in the parent drawer, so the lister rows stay
# in place.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/open
OPENED=$TEST_WORK/xdg-open.log
GIO=$TEST_WORK/gio.log
APPS=$XDG_DATA_HOME/applications

rm -rf "$M" "$OPENED" "$GIO" "$TEST_WORK"/*.ran
mkdir -p "$M"
echo "a text file" > "$M/a-doc.txt"
python3 "$(dirname "${BASH_SOURCE[0]}")/theme.py" png "$M/b-pic.png"
cat > "$M/c-prog.c" << 'EOF'
#include <stdio.h>
#include <unistd.h>
int main(void)
{
    char dir[4096];
    FILE *f = fopen("../c-prog.ran", "w");
    if (!f || !getcwd(dir, sizeof(dir)))
        return 1;
    fprintf(f, "%s\n", dir);
    return fclose(f) != 0;
}
EOF
gcc -O2 -o "$M/c-prog" "$M/c-prog.c" && rm "$M/c-prog.c"
cat > "$M/d-script.sh" << 'EOF'
#!/bin/sh
{ pwd; echo "preload=${LD_PRELOAD:-}"; env | grep -c '^DOPUS_HOST_'; } > ../d-script.ran
EOF
chmod +x "$M/d-script.sh"
printf '#!/bin/sh\ntouch ../e-noexec.ran\n' > "$M/e-noexec.sh"
chmod -x "$M/e-noexec.sh"
binary_file "$M/f-data.bin" 300
echo "not for reading" > "$M/g-noread"
chmod 200 "$M/g-noread"

setpath left "$(aros_path "$M")/"
wait_until "$(scaled 30)" showing left ..open
wait_screen "$(scaled 20)" 1
# rows: a-doc.txt, b-pic.png, c-prog, d-script.sh, e-noexec.sh
for y in "$ROW1" "$ROW2" "$ROW3" "$ROW4" $((ROW4 + ROW_STEP)); do
    xd mousemove "$LIST_X" "$y" click --repeat 2 --delay 120 1
    pause 1.5
done

opened() { grep -qxF "$M|$M/$1" "$OPENED"; }
for f in a-doc.txt b-pic.png e-noexec.sh; do
    r=1; wait_until "$(scaled 10)" opened "$f" && r=0
    step "xdg-open gets $f in its drawer" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"
done

ran() { [[ -s $TEST_WORK/$1.ran ]]; }
r=1; wait_until "$(scaled 10)" ran c-prog && [[ $(cat "$TEST_WORK/c-prog.ran") == "$M" ]] && r=0
step "Linux program runs in its drawer" $r
r=1
if wait_until "$(scaled 10)" ran d-script; then
    mapfile -t out < "$TEST_WORK/d-script.ran"
    [[ ${out[0]} == "$M" && ${out[1]} == "preload=" && ${out[2]} == 0 ]] && r=0
fi
step "script runs in its drawer without DOpus variables" $r "$(tr '\n' ' ' 2>/dev/null < "$TEST_WORK/d-script.ran")"
[[ ! -e $TEST_WORK/e-noexec.ran ]]; step "script without execute bit does not run" $?
n=$(grep -c . "$OPENED" 2>/dev/null)
[[ $n == 3 ]]; step "only the documents go to xdg-open" $? "($n)"

named() {
    local window
    window=$(xd search --onlyvisible --name "$1" 2>/dev/null | head -n 1)
    [[ -n $window ]] && printf '%s\n' "$window"
}
# The list of applications is a dialog of the desktop (Library/
# selection_list.c): OK is its default button (it has the keyboard while no
# application is chosen), Return on the chosen row and a double-click on a
# row take that row, Escape cancels
openwith_list() { named_dialog '^Select Application To Open'; }
gone() { [[ -z $(named "$1") ]]; }
# list_key <key>: that key in the list of applications
list_key() {
    local lw
    wait_until "$(scaled 10)" openwith_list || return 1
    pause 1
    lw=$(openwith_list)
    xd windowfocus "$lw"; pause 0.5
    xd key "$1"
}
# list_double_first: a double-click on the first row of the list
list_double_first() {
    local lw X Y WIDTH HEIGHT WINDOW
    wait_until "$(scaled 10)" openwith_list || return 1
    pause 1
    lw=$(openwith_list)
    eval "$(window_shell "$lw")"
    [[ -n $WINDOW ]] || return 1
    xd mousemove $((X + WIDTH / 2)) $((Y + 32)) click --repeat 2 --delay 100 1
}

# A failed menu action can leave a selector in front of the lister. Close
# just this test's selectors before using the lister again.
dismiss_openwith_lists() {
    local lw
    for _ in 1 2 3; do
        lw=$(openwith_list) || return 0
        xd windowfocus "$lw"; pause 0.5; xd key Escape
        wait_until "$(scaled 10)" gone '^Select Application To Open' || return 1
    done
    ! openwith_list
}

ROW6=$((ROW4 + 2 * ROW_STEP)) ROW7=$((ROW4 + 3 * ROW_STEP))

# The binary file: the desktop has no program for its type, and DOpus asks
# as it does about a file it cannot identify, in a dialog of the desktop. The
# environment of a fresh run directory enables the Filetype Sniffer, so the
# buttons are Sniff! (s), Open With... (o), Read (r) and Cancel (c); ask
# <key> double-clicks the file and answers with that key.
ask() {
    xd mousemove "$LIST_X" "$ROW6" click --repeat 2 --delay 120 1
    answer_dialog "$1"
}
r=1; ask s && wait_until "$(scaled 10)" named '^Filetype Finder$' && r=0
f=$(named '^Filetype Finder$')
# The finder is a GTK window of the dialog helper; Escape is its Cancel
if [[ -n $f ]]; then
    xprop -id "$f" WM_CLASS | grep -q '"dopus-dialog"' || r=1
    wait_screen "$(scaled 10)" 1
    xd windowfocus "$f"; pause 0.5; xd key Escape
    wait_until "$(scaled 10)" gone '^Filetype Finder$' || r=1
fi
step "Sniff! opens the Filetype Finder of the desktop" $r
viewer() { named '^f-data\.bin '; }
r=1; ask r && wait_until "$(scaled 10)" viewer && r=0
f=$(viewer)
[[ -n $f ]] && xprop -id "$f" WM_CLASS | grep -q '"dopus-dialog"' || r=1
close_reader '^f-data\.bin ' || r=1
step "Read shows the binary file in the GTK reader" $r
r=1; ask o && wait_until "$(scaled 10)" openwith_list && r=0
step "Open With... lists the applications" $r
# OK with nothing chosen closes the list
[[ -n $(openwith_list) ]] && list_key Return && wait_until "$(scaled 10)" gone '^Select Application To Open'

r=1
ask c && pause 2 && no_dialog && gone '^f-data\.bin ' && gone '^Filetype Finder$' && [[ -z $(openwith_list) ]] && r=0
step "Cancel opens nothing" $r
n=$(grep -c . "$OPENED" 2>/dev/null)
r=1; [[ $n == 3 && ! -s $GIO ]] && r=0
step "none of it goes to xdg-open or gio" $r "($n, $(tr '\n' ' ' 2>/dev/null < "$GIO"))"

# A file that the user may not read (mode 0200): DOpus identifies only the
# files it may read, and says why nothing opens, in a dialog of the desktop;
# Abort (the last button: Escape) closes it
xd mousemove "$LIST_X" "$ROW7" click --repeat 2 --delay 120 1
r=1; wait_until "$(scaled 10)" new_dialog && r=0
step "a file the user may not read gives an error dialog" $r
answer_dialog Escape
r=1; wait_until "$(scaled 10)" no_dialog && [[ $(grep -c . "$OPENED") == 3 ]] && r=0
step "Abort closes it, nothing opens" $r

# Open With (right button, second item of the pop-up menu). A binary file
# has no application for its type: the list of all applications that open
# files comes, with nothing selected (OK alone starts nothing); a double-click
# starts one. The application then joins the pop-up menu (an Open With
# submenu): its entry starts it on the text file, Other... lists the
# applications for plain text with the default one selected.
launched() { grep -qxF "$M|launch $APPS/dopus-test-viewer.desktop $M/$1" "$GIO"; }
popup_shown_after() { [[ -n $(new_windows "$1") ]]; }

# popup <row y>: holds the right button on a row of the left lister, waits
# for the popup menu (a window of its own), then moves to Open With. The menu
# opens at the pointer, so moving early can anchor it at the wrong location.
popup() {
    popup_before=$(windows_now)
    xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
    wait_until "$(scaled 5)" popup_shown_after "$popup_before" || return 1
    popup_parent=$(new_windows "$popup_before" | head -n 1)
    pause 0.5
    xd mousemove $((LIST_X + 52)) $(($1 + 22)); pause 0.8
}

popup "$ROW6"; xd mouseup 3
r=1; wait_until "$(scaled 10)" openwith_list && r=0
step "Open With lists all applications for a file of no known type" $r
list_key Return; pause 2
r=1; [[ -z $(openwith_list) && ! -s $GIO ]] && r=0
step "OK without a choice starts nothing" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
popup "$ROW6"; xd mouseup 3
list_double_first
r=1; wait_until "$(scaled 10)" launched f-data.bin && r=0
step "a double-click starts the application on the file in its drawer" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
# failed <name>: the windows and the screen, for the log
failed() {
    local w
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        echo "  window $w [$(xd getwindowname "$w" 2>/dev/null)] $(window_shell "$w" | tr '\n' ' ')"
    done
    xwd -root -silent > "$TEST_WORK/gui-open-$1.xwd" 2>/dev/null
}
binary_launch=$r
[[ $binary_launch == 0 ]] || failed launch

# The Open With submenu opens after the popup timer expires. Wait for its
# own X window, then use its bounds to reach the first or last item.
submenu_window() { new_windows "$popup_before" | awk -v parent="$popup_parent" '$0 != parent { print; exit }'; }
submenu_shown() { [[ -n $(submenu_window) ]]; }
submenu_item() {
    local X Y WIDTH HEIGHT WINDOW x y submenu
    wait_until "$(scaled 10)" submenu_shown || return 1
    submenu=$(submenu_window)
    eval "$(window_shell "$submenu")"
    [[ -n $WINDOW ]] || return 1
    x=$((X + WIDTH / 2))
    y=$(( $1 == 1 ? Y + 6 : Y + HEIGHT - 10 ))
    xd mousemove "$x" "$y"; pause 0.5
    xd mousemove $((x + 2)) "$y"; pause 0.5
}

check_openwith_submenu() {
    local r
    popup "$ROW1" && submenu_item 1
    # Save the menu before release. The failure screenshot comes later.
    xwd -root -silent > "$TEST_WORK/gui-open-submenu.xwd" 2>/dev/null; xd mouseup 3
    r=1; wait_until "$(scaled 10)" launched a-doc.txt && r=0
    [[ $r == 0 || -z ${SHOT_DIR:-} ]] || { mkdir -p "$SHOT_DIR" &&
        xwdtopnm < "$TEST_WORK/gui-open-submenu.xwd" 2>/dev/null | pnmtopng > "$SHOT_DIR/gui-open-submenu.png" 2>/dev/null; }
    step "its entry in the Open With menu starts it again" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
    if ! dismiss_openwith_lists; then
        step "test setup closes the previous application selector" 1
        return
    fi

    : > "$GIO"
    popup "$ROW1" && submenu_item 2
    xd mouseup 3
    r=1; wait_until "$(scaled 10)" openwith_list && r=0
    step "Other... lists the applications for plain text" $r
    if ((r != 0)); then
        echo "SKIP OK starts the default application: the selector did not open"
        return
    fi

    # Wait for the default selection before clicking OK.
    wait_screen "$(scaled 20)" 3
    list_key Return
    r=1; wait_until "$(scaled 10)" launched a-doc.txt && r=0
    step "OK starts the default application for the type" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
    [[ $r == 0 ]] || failed default
}

if ((binary_launch == 0)); then
    check_openwith_submenu
else
    echo "SKIP Open With submenu: the previous step did not launch and add the application"
fi
if ! dismiss_openwith_lists; then
    step "test setup clears the application selectors before clipboard checks" 1
    finish gui-open
    exit 1
fi

# Copy Path is the final item of the right-button menu on a file or drawer.
C=$TEST_WORK/clipboard-path
mkdir -p "$C/a drawer"; echo text > "$C/b ścieżka.txt"
get_clipboard() { timeout 3 "$CLIPBOARD_PEER" read; }
clip_is() { [[ $(get_clipboard) == "$1" ]]; }
copy_path() {
    local before menu
    before=$(windows_now)
    xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
    if wait_until "$(scaled 8)" popup_shown_after "$before"; then
        menu=$(new_windows "$before" | head -n 1)
        eval "$(window_shell "$menu")"
        xd mousemove $((X + 28)) $((Y + HEIGHT - 10)); pause 0.5
        xd mouseup 3
        return 0
    fi
    xd mouseup 3
    return 1
}
r=1
if goto_dir left "$C" && wait_screen "$(scaled 10)" 1 && copy_path "$ROW1"; then
    wait_until "$(scaled 12)" clip_is "$C/a drawer" && r=0
fi
step "Copy Path puts a drawer's absolute path in the Linux clipboard" $r "($(get_clipboard))"
r=1; copy_path "$ROW2" && wait_until "$(scaled 12)" clip_is "$C/b ścieżka.txt" && r=0
step "Copy Path puts a file's full UTF-8 path in the Linux clipboard" $r "($(get_clipboard))"

# Select text in the lister's path field with the mouse, from end to start.
read -r _ cx cy _ ch <<< "$(lister_window left)"
path_y=$((cy + ch - 35))
xd mousemove $((cx + 196)) "$path_y" click 1; pause 0.4
xd key ctrl+x; xd type --delay 40 "copy-me"
xd mousemove $((cx + 196)) "$path_y" mousedown 1; pause 0.3
xd mousemove $((cx + 9)) "$path_y"; pause 0.4; xd mouseup 1
xd key ctrl+c
r=1; wait_until "$(scaled 12)" clip_is copy-me && r=0
step "dragging across text and Ctrl+C copies the selected text" $r "($(get_clipboard))"

xd key ctrl+x; xd type --delay 40 "prefix-"
xd mousemove $((cx + 196)) "$path_y" click 2
xd key ctrl+a ctrl+c
r=1; wait_until "$(scaled 12)" clip_is prefix-copy-me && r=0
step "middle-click pastes the mouse selection into an Opus text field" $r "($(get_clipboard))"

ready=$TEST_WORK/clipboard-owner
timeout 60 "$CLIPBOARD_PEER" write "$(aros_path "$C/a drawer")" > "$ready" &
owner=$!
r=1
if wait_until "$(scaled 10)" test -s "$ready"; then
    pause 2
    xd key ctrl+a ctrl+v Return
    wait_until "$(scaled 15)" showing left 'a drawer' && r=0
fi
kill "$owner" 2>/dev/null || true
wait "$owner" 2>/dev/null || true
step "Ctrl+A and Ctrl+V replace the field with text from the Linux clipboard" $r

# The factory Play button opens videos through xdg-open and keeps sound in
# the Play module. Record both launch paths without needing a media player.
P=$TEST_WORK/play
mkdir -p "$P"
printf '\x00\x00\x00\x18ftypmp42\x00\x00\x00\x00mp42isom' > "$P/my clip.mp4"
python3 - "$P/tone.wav" <<'PY'
import sys
import wave

with wave.open(sys.argv[1], "wb") as wav:
    wav.setparams((1, 1, 8000, 0, "NONE", "not compressed"))
    wav.writeframes(b"\x80" * 800)
PY
audio_player=${TEST_WORK%/files}/bin/pw-play
cat > "$audio_player" <<'EOF'
#!/bin/sh
printf '%s\n' "$1" >> "$TEST_WORK/pw-play.log"
EOF
chmod +x "$audio_player"
play_video_opened() { grep -Fxq "$P|$P/my clip.mp4" "$OPENED"; }
play_sound_opened() { grep -Fxq "$P/tone.wav" "$TEST_WORK/pw-play.log"; }
press_play() {
    local bank
    read -r bank _ <<< "$(bank_window "754 320")"
    [[ -n $bank ]] || return 1
    # Another lister can overlap the bank after the clipboard tests.
    timeout 3 "$XDOTOOL" windowactivate --sync "$bank" 2>/dev/null || xd windowraise "$bank"
    click "754 320"
}
r=1
if goto_dir left "$P"; then
    click_row "$ROW1"
    press_play && wait_until "$(scaled 10)" play_video_opened && r=0
fi
step "Play sends the selected MP4 to its Linux desktop player" $r
r=1
if showing left play; then
    wait_screen "$(scaled 10)" 1
    click "$BUTTON_NONE"; click_row "$ROW2"
    press_play && wait_until "$(scaled 10)" play_sound_opened && r=0
fi
step "Play still sends the selected WAV through the sound module" $r
rm -f "$audio_player"

finish gui-open
