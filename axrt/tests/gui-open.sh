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
for y in "$ROW1" "$ROW2" "$ROW3" "$ROW4" $((ROW4 + 8)); do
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
openwith_list() { named '^Select Application To Open'; }
gone() { [[ -z $(named "$1") ]]; }
# list_click <x offset> <y offset from the bottom, or top when negative> [repeat]:
# the list window may still be laid out, so it is looked up for the click
list_click() {
    local lw
    wait_until "$(scaled 10)" openwith_list || return 1
    # the X window can show before its gadgets are laid out, and a click
    # then may select an entry where the button will be
    wait_screen "$(scaled 10)" 1
    lw=$(openwith_list)
    [[ -n $lw ]] && eval "$(window_shell "$lw")" || return 1
    if (( $2 < 0 )); then
        xd mousemove $((X + $1)) $((Y - $2)) click --repeat "${3:-1}" --delay 100 1
    else
        xd mousemove $((X + $1)) $((Y + HEIGHT - $2)) click 1
    fi
}

ROW6=$((ROW4 + 16)) ROW7=$((ROW4 + 24))

# The binary file: the desktop has no program for its type, and DOpus asks
# as it does about a file it cannot identify. The environment of a fresh run
# directory enables the Filetype Sniffer, so the buttons are Sniff!, Open
# With..., Read and Cancel; ask <x> double-clicks the file and presses the
# button at x pixels from the left edge of the requester.
ask() {
    local x y w h req
    xd mousemove "$LIST_X" "$ROW6" click --repeat 2 --delay 120 1
    wait_until "$(scaled 10)" requester_window || return 1
    wait_screen "$(scaled 10)" 1
    req=$(requester_window) || return 1
    read -r _ x y w h <<< "$req"
    xd mousemove $((x + $1)) $((y + h - 20)) click 1
}
r=1; ask 31 && wait_until "$(scaled 10)" named '^Filetype Finder$' && r=0
f=$(named '^Filetype Finder$')
if [[ -n $f ]]; then
    wait_screen "$(scaled 10)" 1
    eval "$(window_shell "$f")"
    xd mousemove $((X + WIDTH - 43)) $((Y + HEIGHT - 19)) click 1   # its Cancel
    wait_until "$(scaled 10)" gone '^Filetype Finder$' || r=1
fi
step "Sniff! opens the Filetype Finder" $r
# the text viewer covers the screen; it takes keys once clicked, Q closes it.
# While it reads the file (this one turns to hex) the viewer shows its
# window more than once, under new ids, with moments of none: a single look
# for its window found nothing and took the viewer for closed, and the
# viewer then covered the next steps. It counts as closed after 3 seconds
# without its window; each try looks it up again
viewer() { named '^f-data\.bin '; }
viewer_gone() {
    local n
    for n in 1 2 3; do
        [[ -z $(viewer) ]] || return 1
        sleep "$(scaled 1)"
    done
}
closed() { ! windows_now | grep -qx "$1"; }
r=1; ask 192 && wait_until "$(scaled 10)" viewer && r=0
for _ in 1 2 3 4 5; do
    viewer_gone && break
    wait_screen "$(scaled 10)" 1
    f=$(viewer)
    [[ -n $f ]] || continue
    eval "$(window_shell "$f")"
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 1; pause 0.8
    guard && xd key q
    wait_until "$(scaled 5)" closed "$f"
done
viewer_gone || r=1
# still open: its close gadget, so that the next steps see the lister
f=$(viewer)
if [[ -n $f ]]; then
    eval "$(window_shell "$f")"
    xd mousemove $((X + 16)) $((Y + 14)) click 1
    wait_until "$(scaled 10)" viewer_gone
fi
step "Read shows the file in DOpus" $r
r=1; ask 112 && wait_until "$(scaled 10)" openwith_list && r=0
step "Open With... lists the applications" $r
# OK with nothing chosen closes the list
[[ -n $(openwith_list) ]] && list_click 40 39 && wait_until "$(scaled 10)" gone '^Select Application To Open'

r=1
ask 254 && pause 2 && no_requester && gone '^f-data\.bin ' && gone '^Filetype Finder$' && [[ -z $(openwith_list) ]] && r=0
step "Cancel opens nothing" $r
n=$(grep -c . "$OPENED" 2>/dev/null)
r=1; [[ $n == 3 && ! -s $GIO ]] && r=0
step "none of it goes to xdg-open or gio" $r "($n, $(tr '\n' ' ' 2>/dev/null < "$GIO"))"

# A file that the user may not read (mode 0200): DOpus identifies only the
# files it may read, and says why nothing opens; Abort (the last button)
# closes the requester
xd mousemove "$LIST_X" "$ROW7" click --repeat 2 --delay 120 1
r=1; wait_until "$(scaled 10)" requester_window && r=0
step "a file the user may not read gives an error requester" $r
if req=$(requester_window); then
    read -r _ x y w h <<< "$req"
    xd mousemove $((x + w - 30)) $((y + h - 20)) click 1
fi
r=1; wait_until "$(scaled 10)" no_requester && [[ $(grep -c . "$OPENED") == 3 ]] && r=0
step "Abort closes it, nothing opens" $r

# Open With (right button, second item of the pop-up menu). A binary file
# has no application for its type: the list of all applications that open
# files comes, with nothing selected (OK alone starts nothing); a double-click
# starts one. The application then joins the pop-up menu (an Open With
# submenu): its entry starts it on the text file, Other... lists the
# applications for plain text with the default one selected.
launched() { grep -qxF "$M|launch $APPS/dopus-test-viewer.desktop $M/$1" "$GIO"; }
# popup <row y>: holds the right button on a row of the left lister, waits
# for the popup menu (a window of its own), then moves to Open With. The menu
# opens at the pointer: moved before the menu shows (a slow DOpus late in a
# run), the pointer takes the menu with it, and the release hit another item
popup() {
    local before
    before=$(windows_now)
    menu_shown() { [[ -n $(new_windows "$before") ]]; }
    xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
    wait_until "$(scaled 5)" menu_shown; pause 0.5
    xd mousemove $((LIST_X + 52)) $(($1 + 22)); pause 0.8
}

popup "$ROW6"; xd mouseup 3
r=1; wait_until "$(scaled 10)" openwith_list && r=0
step "Open With lists all applications for a file of no known type" $r
list_click 40 39; pause 2
r=1; [[ -z $(openwith_list) && ! -s $GIO ]] && r=0
step "OK without a choice starts nothing" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
popup "$ROW6"; xd mouseup 3
list_click 60 -43 2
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
[[ $r == 0 ]] || failed launch

# the Open With submenu: the application's entry, then Other... A slow DOpus
# (sanitizers) may still show the parent item highlighted after one move
# into the submenu, and a release there starts nothing: a second small move
# over the entry before the release
submenu_item() { # submenu_item <y offset from the row>
    xd mousemove $((LIST_X + 164)) $((ROW1 + $1)); pause 0.5
    xd mousemove $((LIST_X + 170)) $((ROW1 + $1)); pause 0.5
}
popup "$ROW1"; submenu_item 25
# the screen with the submenu open, kept for a failure (the screenshot of a
# failing step comes seconds later)
xwd -root -silent > "$TEST_WORK/gui-open-submenu.xwd" 2>/dev/null; xd mouseup 3
r=1; wait_until "$(scaled 10)" launched a-doc.txt && r=0
[[ $r == 0 || -z ${SHOT_DIR:-} ]] || { mkdir -p "$SHOT_DIR" &&
    xwdtopnm < "$TEST_WORK/gui-open-submenu.xwd" 2>/dev/null | pnmtopng > "$SHOT_DIR/gui-open-submenu.png" 2>/dev/null; }
step "its entry in the Open With menu starts it again" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
: > "$GIO"
popup "$ROW1"; submenu_item 47; xd mouseup 3
r=1; wait_until "$(scaled 10)" openwith_list && r=0
step "Other... lists the applications for plain text" $r
# the list selects the default application once it has them all: OK before
# that closes it with nothing chosen
wait_screen "$(scaled 20)" 3
for _ in 1 2 3; do
    list_click 40 39
    wait_until "$(scaled 3)" launched a-doc.txt && break
done
r=1; wait_until "$(scaled 10)" launched a-doc.txt && r=0
step "OK starts the default application for the type" $r "$(tr '\n' ' ' 2>/dev/null < "$GIO")"
[[ $r == 0 ]] || failed default

finish gui-open
