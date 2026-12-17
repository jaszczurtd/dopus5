#!/usr/bin/env bash
# gui-drag.sh: drag and drop between listers and with Linux programs. A file
# dragged into the other lister goes there (a drop on an AppWindow; the
# default filetype "All" copies, or moves within one volume, as here). A
# file dragged onto the window of a Linux program goes to it as XDND
# text/uri-list, and a file that a Linux program drops on a lister goes into
# the lister's drawer the same way. The Linux side is xdnd-peer (XDND_PEER: the
# host program built by run-tests.sh), as a target window and as a source.
# A file dropped on a folder of its own lister moves into the folder. A
# drag that rests over a folder of the other lister opens it there.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
: "${XDND_PEER:?XDND_PEER is not set}"
M=$TEST_WORK/drag

rm -rf "$M"
mkdir -p "$M/src" "$M/dst" "$M/linux"
echo "dragged to a lister" > "$M/src/a one.txt"
echo "dragged to a Linux program" > "$M/src/b-two.txt"
echo "dropped by a Linux program" > "$M/linux/from linux.txt"

# drag <x1> <y1> <x2> <y2>: press on an entry of the left lister, leave the
# lister sideways in the same row (DOpus starts a drag only then; a vertical
# move selects more rows), go to x2,y2 in steps, release
drag() {
    local i g x
    read -r -a g <<< "$(lister_window left)" || true
    x=$((g[1] + g[3] + 20))
    xd mousemove "$1" "$2"; sleep 0.3
    xd mousedown 1; sleep 0.3
    for i in 1 2 3 4 5; do xd mousemove $(($1 + (x - $1) * i / 5)) "$2"; sleep 0.1; done
    for i in 1 2 3 4 5 6 7 8 9 10; do
        xd mousemove $((x + ($3 - x) * i / 10)) $(($2 + ($4 - $2) * i / 10)); sleep 0.1
    done
    sleep 0.4; xd mouseup 1
}

# a second lister on the right, if the scenario did not leave one
lister_window right > /dev/null || { xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2; }
setpath right "$(aros_path "$M/dst")/" && setpath left "$(aros_path "$M/src")/"
wait_screen "$(scaled 20)" 1
read -r _ rx ry rw rh <<< "$(lister_window right)" || true

# rows: "a one.txt", b-two.txt
drag "$LIST_X" "$ROW1" $((rx + rw / 2)) $((ry + rh / 2))
# arrived <file> <text>: the file is in the right lister's drawer
arrived() { [[ $(cat "$M/dst/$1" 2>/dev/null) == "$2" ]]; }
r=1; wait_until "$(scaled 20)" arrived "a one.txt" "dragged to a lister" && r=0
pause 2
step "drag a file into the other lister" $r

# a Linux program's window below the left lister, where no DOpus window is:
# under a window manager it is an ordinary framed window, which the click
# that starts the drag may put below the lister
"$XDND_PEER" preview 470 640 220 100 "$M/received" > "$M/peer.out" 2> "$M/peer.err" &
peer=$!
wait_until 10 grep -q ready "$M/peer.out"
# b-two.txt moved up a row if "a one.txt" left the drawer
row=$ROW2; [[ -e "$M/src/a one.txt" ]] || row=$ROW1
drag "$LIST_X" "$row" 590 730
r=1
if wait "$peer"; then
    [[ $(cat "$M/received") == $'file://'"$M"$'/src/b-two.txt\r' ]] && r=0
fi
step "drag a file onto a Linux program that previews the file list" $r "$(tr '\r\n' '  ' < "$M/received" 2>/dev/null)"
kill "$peer" 2>/dev/null
pause 1

# a Linux file manager drops a file on the right lister
r=1
"$XDND_PEER" source $((rx + rw / 2)) $((ry + rh / 2)) "$M/linux/from linux.txt" > /dev/null 2> "$M/source.err" &&
    wait_until "$(scaled 20)" arrived "from linux.txt" "dropped by a Linux program" && r=0
pause 2
step "file dropped by a Linux program goes into the lister" $r "$(cat "$M/source.err" 2>/dev/null)"

# A file dropped on a folder of its own lister goes into the folder, as in
# the file managers of Linux (Lister Options: drop into sub-directories,
# which the environment of the port turns on once; Program/environment.c)
rm -f "$M/src/"*.txt
mkdir -p "$M/src/inner"
echo "dropped on a folder" > "$M/src/c-three.txt"
setpath left "$(aros_path "$M/src")/"
wait_screen "$(scaled 20)" 1
# rows: inner, c-three.txt
drag "$LIST_X" "$ROW2" "$LIST_X" "$ROW1"
moved_in() { [[ $(cat "$M/src/inner/c-three.txt" 2>/dev/null) == "dropped on a folder" && ! -e $M/src/c-three.txt ]]; }
r=1; wait_until "$(scaled 20)" moved_in && r=0
pause 2
step "a file dropped on a folder of its lister moves into the folder" $r "$(ls -R "$M/src" 2>/dev/null | tr '\n' ' ')"

# Spring-loaded folders (Program/lister_drop.c): a drag that rests over a
# folder of the other lister for about 0.8 s opens it there, so one drag
# goes down two levels, lvl1 and then lvl2 in it, and drops into lvl2
mkdir -p "$M/spring/lvl1/lvl2"
echo "sprung" > "$M/src/d-four.txt"
setpath right "$(aros_path "$M/spring")/" && setpath left "$(aros_path "$M/src")/"
wait_screen "$(scaled 20)" 1
read -r _ lx ly lw _ <<< "$(lister_window left)" || true
read -r _ rx ry _ _ <<< "$(lister_window right)" || true
# the first row of the right lister, where lvl1 and then lvl2 are
sx=$((rx + LIST_X - lx)) sy=$((ry + ROW1 - ly)) x=$((lx + lw + 20))
# rows of the left lister: inner, d-four.txt
xd mousemove "$LIST_X" "$ROW2"; sleep 0.3
xd mousedown 1; sleep 0.3
for i in 1 2 3 4 5; do xd mousemove $((LIST_X + (x - LIST_X) * i / 5)) "$ROW2"; sleep 0.1; done
for i in 1 2 3 4 5 6 7 8 9 10; do xd mousemove $((x + (sx - x) * i / 10)) $((ROW2 + (sy - ROW2) * i / 10)); sleep 0.1; done
opened1=1; wait_until "$(scaled 10)" showing right lvl1 && opened1=0
xd mousemove $((sx + 10)) "$sy"
opened2=1; wait_until "$(scaled 10)" showing right lvl2 && opened2=0
xd mousemove $((sx + 10)) $((sy + 4 * ROW_STEP)); sleep 0.5
xd mouseup 1
sprung() { [[ $(cat "$M/spring/lvl1/lvl2/d-four.txt" 2>/dev/null) == sprung ]]; }
r=1; ((opened1 == 0 && opened2 == 0)) && wait_until "$(scaled 20)" sprung && r=0
pause 2
step "a drag that rests over folders of the other lister opens them, two levels in one drag" $r \
    "(lvl1 $opened1, lvl2 $opened2, title $(lister_title right); $(find "$M/spring" -name d-four.txt))"

# File managers advertise a list of URIs and whether they were copied or cut.
# The two paths in the copy have different parents.
if [[ -n ${CLIPBOARD_PEER:-} ]]; then
    P=$M/paste
    mkdir -p "$P/in-one" "$P/in-two/subfolder" "$P/context" "$P/menu"
    printf 'first\n' > "$P/in-one/spaced name.txt"
    printf 'second\n' > "$P/in-two/subfolder/nested.txt"
    printf 'third\n' > "$P/in-two/to move.txt"

    setpath left "$(aros_path "$P/context")/"
    wait_screen "$(scaled 15)" 1
    timeout 60 "$CLIPBOARD_PEER" write-type x-special/gnome-copied-files \
        "$(printf 'copy\nfile://%s/in-one/spaced%%20name.txt\nfile://%s/in-two/subfolder\n' "$P" "$P")" \
        > "$P/clipboard-owner" &
    owner=$!
    wait_until 10 grep -q ready "$P/clipboard-owner"
    copied() {
        cmp -s "$P/in-one/spaced name.txt" "$P/context/spaced name.txt" &&
        cmp -s "$P/in-two/subfolder/nested.txt" "$P/context/subfolder/nested.txt"
    }
    r=1; paste_last_item popup && wait_until "$(scaled 15)" copied && r=0
    step "the last lister popup item copies clipboard files into the current drawer" $r
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true

    setpath left "$(aros_path "$P/menu")/"
    wait_screen "$(scaled 15)" 1
    timeout 60 "$CLIPBOARD_PEER" write-type x-special/mate-copied-files \
        "$(printf 'cut\nfile://%s/in-two/to%%20move.txt\n' "$P")" > "$P/clipboard-owner" &
    owner=$!
    wait_until 10 grep -q ready "$P/clipboard-owner"
    moved() { [[ $(cat "$P/menu/to move.txt" 2>/dev/null) == third && ! -e "$P/in-two/to move.txt" ]]; }
    r=1; paste_last_item menu && wait_until "$(scaled 15)" moved && r=0
    step "the last User Menu item moves a cut clipboard file into the active lister" $r
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
fi

finish gui-drag
