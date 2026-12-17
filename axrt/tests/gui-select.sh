#!/usr/bin/env bash
# gui-select.sh: Select by the size and the kind of a file (Select SIZEMIN,
# SIZEMAX, KIND, NOMATCHSIZE, NOMATCHKIND; the kind by the name, as the MIME
# database of the desktop types it), read back through Print (the lp of
# run-tests.sh records each file in $TEST_WORK/lp.log), and the words
# Yesterday, Today and Tomorrow in the date column of a lister, as PrintDir
# lists the drawer (the date format of the Environment substitutes them by
# default). Back and Forward of the lister: Alt+Left, Alt+Right and the
# popup of the parent button. After gui-hidden.sh.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
S=$TEST_WORK/select
rm -rf "$S"; mkdir -p "$S/g-dir"
made=0
for f in a-note.txt:10 b-photo.png:3145728 c-song.mp3:1572864 d-notes.txt:2097152 e-pack.tar.gz:5120 \
    f-paper.pdf:102400 h-later.txt:10; do
    truncate -s "${f#*:}" "$S/${f%%:*}" || made=1
done
touch -d "yesterday 12:00" "$S/a-note.txt" && touch -d "12:00" "$S/b-photo.png" &&
    touch -d "tomorrow 12:00" "$S/h-later.txt" && touch -d "2020-01-02 12:00" "$S/f-paper.pdf" || made=1
step "the files of the test" $made

r=1
goto_dir left "$S" && r=0
step "the lister shows the drawer" $r
wait_screen "$(scaled 20)" 2

# selected <count> <arguments of Select>: the names of the files Select
# picks in the left lister, as Print hands them to lp (waits for count)
printed_count() { [[ $(grep -c . "$TEST_WORK/lp.log") -ge $1 ]]; }
selected() {
    : > "$TEST_WORK/lp.log"
    activate_lister left
    click "$BUTTON_NONE"; pause 0.5
    dopus_cmd "+Select $2"
    dopus_cmd "+Print"
    wait_until "$(scaled 10)" printed_count "$1"
    pause 1
    sed -n 's/^[^|]*|-- //p' "$TEST_WORK/lp.log" | xargs -r -d '\n' -n 1 basename | sort | paste -sd, -
}

got=$(selected 1 "KIND=image")
r=1; [[ $got == "b-photo.png" ]] && r=0
step "Select KIND=image picks the image" $r "($got)"
got=$(selected 3 "SIZEMIN=1M")
r=1; [[ $got == "b-photo.png,c-song.mp3,d-notes.txt" ]] && r=0
step "Select SIZEMIN=1M picks the files of 1 MB and more, no folder" $r "($got)"
got=$(selected 1 "SIZEMIN=1.5MB SIZEMAX=2M KIND=text")
r=1; [[ $got == "d-notes.txt" ]] && r=0
step "a size range with both ends in it and a kind together" $r "($got)"
got=$(selected 1 "KIND=documents")
r=1; [[ $got == "f-paper.pdf" ]] && r=0
step "Select KIND=documents picks the PDF" $r "($got)"
got=$(selected 1 "SIZEMAX=10K KIND=text NOMATCHKIND FILESONLY")
r=1; [[ $got == "e-pack.tar.gz" ]] && r=0
step "NOMATCHKIND: the small files that are no text" $r "($got)"
click "$BUTTON_NONE"; pause 0.5

# line <name>: its row in a PrintDir listing of the drawer
listing_made() { [[ -s $TEST_WORK/lp.out ]]; }
: > "$TEST_WORK/lp.out"
activate_lister left
dopus_cmd "+PrintDir"
wait_until "$(scaled 10)" listing_made
line() { grep -m 1 -F "$1" "$TEST_WORK/lp.out"; }
r=1
[[ $(line a-note.txt) == *" Yesterday "* && $(line b-photo.png) == *" Today "* &&
    $(line h-later.txt) == *" Tomorrow "* ]] && r=0
step "the date column shows Yesterday, Today and Tomorrow" $r \
    "($(line a-note.txt | tr -s ' '); $(line b-photo.png | tr -s ' '); $(line h-later.txt | tr -s ' '))"
r=1
old=$(line f-paper.pdf)
[[ -n $old && $old != *day* && $old != *Tomorrow* && $old == *20* ]] && r=0
step "an older date stays a date" $r "($(tr -s ' ' <<< "$old"))"

# Back and Forward of a lister (Program/linux_lister_nav.c): Alt+Left
# shows the drawer shown before, Alt+Right the one after it again, and Back
# is the first item of the popup of the parent button (pressed, right of the
# lister menu button)
r=1
goto_dir left "$S/g-dir" && activate_lister left && xd key alt+Left &&
    wait_until "$(scaled 10)" showing left select && r=0
step "Alt+Left in a lister shows the drawer shown before" $r "($(lister_title left))"
r=1
activate_lister left && xd key alt+Right && wait_until "$(scaled 10)" showing left g-dir && r=0
step "and Alt+Right the one after it again" $r "($(lister_title left))"
read -r -a g <<< "$(lister_window left)"
before_popup=$(windows_now)
popup_shown() { [[ -n $(new_windows "$before_popup") ]]; }
xd mousemove $((g[1] + g[3] - 79)) $((g[2] + 38)); pause 0.3; xd mousedown 1
if wait_until "$(scaled 5)" popup_shown; then
    pause 0.5
    eval "$(window_shell "$(new_windows "$before_popup" | head -n 1)")"
    xd mousemove $((X + 30)) $((Y + 8)); pause 0.8
fi
xd mouseup 1
r=1; wait_until "$(scaled 10)" showing left select && r=0
step "Back, the first item of the popup of the parent button" $r "($(lister_title left))"

# away from the drawer before it goes
goto_dir left "$TEST_WORK"
rm -rf "$S"
finish gui-select
