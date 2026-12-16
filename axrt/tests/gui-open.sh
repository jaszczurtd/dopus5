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
# in place. The clipboard checks cover Copy Path and the path field: its text
# selection, the Linux clipboard and its own right-button menu; the field
# shows and takes Linux paths, and its history recalls them. A Windows
# program runs with Wine when a wine is in PATH (a recording one, made by the
# test). A pop-up menu stays in the work area of the desktop (_NET_WORKAREA).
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

# The right button over the path field opens a menu of its own: Select All,
# Copy (the selected text, so only while the field is edited) and Copy Path
# (the Linux path of the drawer). A right click while the field is edited
# leaves it active with its selection. The field shows the Linux path of its
# drawer (Program/linux_path_text_host.c).
field_text="$C/a drawer"
clip_is_field() { local t; t=$(get_clipboard); [[ $t == "$field_text" || $t == "$field_text/" ]]; }
field_menu() { path_menu $((cx + 196)) "$path_y" "$@"; }
r=1; wait_screen "$(scaled 10)" 1
field_menu 3 gui-open-pathmenu && wait_until "$(scaled 12)" clip_is "$C/a drawer" && r=0
[[ $r == 0 || -z ${SHOT_DIR:-} ]] || { mkdir -p "$SHOT_DIR" &&
    xwdtopnm < "$TEST_WORK/gui-open-pathmenu.xwd" 2>/dev/null | pnmtopng > "$SHOT_DIR/gui-open-pathmenu.png" 2>/dev/null; }
step "Copy Path of the path field menu puts the drawer's Linux path in the clipboard" $r "($(get_clipboard))"
r=1; field_menu 2 && pause 1.5 && clip_is "$C/a drawer" && r=0
step "Copy of the path field menu is off while the field is not edited" $r "($(get_clipboard))"
r=1; field_menu 1 && xd key ctrl+c && wait_until "$(scaled 12)" clip_is_field && r=0
step "Select All of the path field menu selects the whole path for editing" $r "($(get_clipboard))"
r=1
if field_menu 3 && wait_until "$(scaled 12)" clip_is "$C/a drawer"; then
    xd key ctrl+c; wait_until "$(scaled 12)" clip_is_field && r=0
fi
step "a right click while editing keeps the field active with its selection" $r "($(get_clipboard))"
r=1
if field_menu 3 && wait_until "$(scaled 12)" clip_is "$C/a drawer"; then
    field_menu 2 && wait_until "$(scaled 12)" clip_is_field && r=0
fi
step "Copy of the path field menu copies the selected text" $r "($(get_clipboard))"
xd key Return; wait_screen "$(scaled 10)" 1

# The path field takes Linux paths: "/" is the root of Linux, whose title
# names the volume ROOT (/), "~" the home directory, and repeated "/" and
# ".." clean up as in Linux; AmigaDOS paths (ROOT:...) still work, the
# other tests type them. Up in the field brings back a drawer of the
# lister's history as a Linux path.
root_title() { [[ $(lister_title left) == "ROOT (/),  "* ]]; }
r=1; setpath left / && wait_until "$(scaled 10)" root_title && r=0
step "a typed / opens the root of Linux, titled ROOT (/) with its space" $r "($(lister_title left))"
r=1; setpath left "~" && wait_until "$(scaled 10)" showing left "ROOT (/):..${HOME##*/}" && r=0
step "a typed ~ opens the home directory" $r "($(lister_title left))"
r=1; setpath left "$C//a drawer/../a drawer/." && wait_until "$(scaled 10)" showing left 'a drawer' && r=0
step "a typed Linux path with // and .. opens its drawer" $r "($(lister_title left))"
r=1 recalled=
xd mousemove $((cx + 196)) "$path_y" click 1; pause 0.4
if guard; then
    xd key ctrl+x Up; pause 0.3; xd key ctrl+a ctrl+c; pause 0.3
    recalled=$(get_clipboard)
    [[ $recalled == /* && -d $recalled ]] && r=0
    xd key Return; wait_screen "$(scaled 10)" 1
fi
step "Up in the path field recalls a drawer of the history as a Linux path" $r "($recalled)"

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
# The file comes last, after the volume option
cat > "$audio_player" <<'EOF'
#!/bin/sh
for arg; do file=$arg; done
printf '%s\n' "$file" >> "$TEST_WORK/pw-play.log"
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

# A Windows program (a PE executable, here without the execute bit) starts
# with Wine when a wine is in PATH: a recording one in the directory of the
# programs above, made and removed here (DOpus looks at each double-click).
# Without Wine it is a file of a type the desktop has no program for, and so
# is a Windows DLL also with Wine.
W=$TEST_WORK/windows
WINE=${TEST_WORK%/files}/bin/wine
WINE_LOG=$TEST_WORK/wine.log
rm -rf "$W" "$WINE_LOG" "$WINE"
mkdir -p "$W"
python3 - "$W" << 'PY'
import struct
import sys

def pe(name, flags):
    image = bytearray(0x40 + 4 + 20 + 240)
    image[0:2] = b"MZ"
    struct.pack_into("<I", image, 0x3C, 0x40)
    image[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", image, 0x44, 0x8664, 0, 0, 0, 0, 240, flags)
    struct.pack_into("<H", image, 0x58, 0x20B)
    struct.pack_into("<H", image, 0x58 + 68, 2)
    with open(sys.argv[1] + "/" + name, "wb") as out:
        out.write(image)

pe("a-setup.exe", 0x0022)
pe("b-library.dll", 0x2022)
PY
wine_ran() { grep -qxF "$W|$W/a-setup.exe" "$WINE_LOG" 2>/dev/null; }
# unknown <row y>: the double-click asks about a file of no known type;
# Cancel opens nothing
unknown() {
    xd mousemove "$LIST_X" "$1" click --repeat 2 --delay 120 1
    wait_until "$(scaled 10)" new_dialog || return 1
    answer_dialog c && wait_until "$(scaled 10)" no_dialog
}
goto_dir left "$W" && wait_screen "$(scaled 10)" 1
if command -v wine > /dev/null; then
    echo "SKIP a Windows program without Wine: wine is installed ($(command -v wine))"
else
    r=1; unknown "$ROW1" && [[ ! -e $WINE_LOG ]] && r=0
    step "without Wine a Windows program is a file of no known type" $r
fi
# shellcheck disable=SC2016 # $PWD and $* belong to the fake script
printf '#!/bin/sh\nprintf "%%s|%%s\\n" "$PWD" "$*" >> "$TEST_WORK/wine.log"\n' > "$WINE"
chmod +x "$WINE"
xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
r=1; wait_until "$(scaled 10)" wine_ran && no_dialog && r=0
step "with Wine a double-click runs the Windows program in its drawer" $r "($(tr '\n' ' ' 2>/dev/null < "$WINE_LOG"))"
r=1; unknown "$ROW2" && [[ $(grep -c . "$WINE_LOG") == 1 ]] && r=0
step "a Windows DLL does not go to Wine" $r "($(tr '\n' ' ' 2>/dev/null < "$WINE_LOG"))"
rm -f "$WINE"

# A pop-up menu stays in the work area of the desktop (_NET_WORKAREA of the
# root window: the screen without its panels), set here to end 180 pixels
# above the bottom of the screen as a panel there would. The menu of the
# lowest row of the left lister opens downwards: without the work area it
# reaches below that line, with it the whole window of the menu (its shadow
# too) stays above. The previous value of the property comes back after.
A=$TEST_WORK/workarea
mkdir -p "$A"
for i in $(seq -w 1 60); do : > "$A/file$i.bin"; done
read -r screen_w screen_h < <(xd getdisplaygeometry)
area_bottom=$((screen_h - 180))
area_before=$(xprop -root -notype _NET_WORKAREA 2>/dev/null | sed -n 's/^_NET_WORKAREA = //p')
# menu_span <row y>: "<top> <bottom>" of the window of the menu of that row;
# the button goes up over the first row, outside the menu
menu_span() {
    local before menu X Y WIDTH HEIGHT WINDOW
    before=$(windows_now)
    xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
    if ! wait_until "$(scaled 8)" popup_shown_after "$before"; then
        xd mouseup 3
        return 1
    fi
    pause 0.5
    menu=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$menu")"
    xd mousemove "$LIST_X" "$ROW1"; pause 0.3; xd mouseup 3
    wait_until "$(scaled 5)" window_closed "$menu"
    [[ -n $WINDOW ]] && echo "$Y $((Y + HEIGHT))"
}
r=1; low_row=
if goto_dir left "$A" && wait_screen "$(scaled 10)" 1 && read -r _ _ ly _ lh <<< "$(lister_window left)"; then
    low_row=$((ROW1 + (ly + lh - 60 - ROW1) / ROW_STEP * ROW_STEP))
    read -r top0 bottom0 <<< "$(menu_span "$low_row")"
    ((${bottom0:-0} > area_bottom)) && r=0
fi
step "test setup: the menu of the lowest row reaches below the line of the panel" $r "(menu ${top0:-?}-${bottom0:-?}, line $area_bottom)"
r=1
if [[ -n $low_row ]] && xprop -root -f _NET_WORKAREA 32c -set _NET_WORKAREA "0, 0, $screen_w, $area_bottom"; then
    read -r top1 bottom1 <<< "$(menu_span "$low_row")"
    [[ -n ${bottom1:-} ]] && ((top1 >= 0 && bottom1 <= area_bottom)) && r=0
fi
step "a pop-up menu stays above the panel of the desktop (_NET_WORKAREA)" $r "(menu ${top1:-?}-${bottom1:-?}, line $area_bottom)"
if [[ -n $area_before ]]; then
    xprop -root -f _NET_WORKAREA 32c -set _NET_WORKAREA "$area_before"
else
    xprop -root -remove _NET_WORKAREA
fi

finish gui-open
