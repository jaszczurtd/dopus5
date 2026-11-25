#!/usr/bin/env bash
# GUI scenario on a freshly started DOpus (see lib.sh): opens a second
# lister, copies a file and a drawer (dates kept), deletes a file and a
# drawer with Delete All, makes a drawer, extracts a tar archive with the
# xadopus module, opens the type-ahead field of a lister and closes it by
# activating the other lister, extracts an LHA archive with xadopus.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/scenario
FX=$TEST_WORK/fixtures

rm -rf "$M" "$FX"
mkdir -p "$M/src/nested" "$M/src/zdeldir" "$M/dst" "$M/xad" "$FX/source/nested"
echo "probe file" > "$M/src/probe.txt"; echo child > "$M/src/nested/child.txt"
echo a > "$M/src/zdeldir/a.txt"; echo b > "$M/src/zdel.txt"
touch -d "2026-11-20 23:38:50" "$M/src/probe.txt" "$M/src/nested/child.txt" "$M/src/nested"
echo "archived file" > "$FX/source/probe.txt"; echo "nested file" > "$FX/source/nested/child.txt"
tar -C "$FX/source" -cf "$FX/dot.tar" .

# a second lister on the right (double click on the screen background)
xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2
setpath right "$(aros_path "$M/dst")/" && setpath left "$(aros_path "$M/src")/"
# rows: nested, zdeldir, probe.txt, zdel.txt
click_row "$ROW1" "$ROW3"
click "$BUTTON_COPY"
copied() {
    cmp -s "$M/src/probe.txt" "$M/dst/probe.txt" && cmp -s "$M/src/nested/child.txt" "$M/dst/nested/child.txt" &&
        [[ $(stat -c %Y "$M/src/probe.txt") == $(stat -c %Y "$M/dst/probe.txt") ]]
}
r=1; wait_until "$(scaled 20)" copied && r=0
pause 2.5                                  # listers reread before the next clicks
step "copy file and drawer with date" $r

click_row "$ROW2" "$ROW4"
click "$BUTTON_DELETE"
wait_until "$(scaled 20)" requester_window; pause 1.2
read -r first _ <<< "$(requester_window)" || true
xd mousemove 350 414 click 1               # Delete in the requester
other_requester() { local id; read -r id _ <<< "$(requester_window)" && [[ $id != "$first" ]]; }
wait_until "$(scaled 20)" other_requester; pause 1.2
xd mousemove 405 385 click 1               # Delete All for the non-empty drawer
deleted() { [[ ! -e $M/src/zdel.txt && ! -e $M/src/zdeldir ]]; }
r=1; wait_until "$(scaled 20)" deleted && r=0
pause 1.5
step "delete with Delete All" $r

wait_until "$(scaled 20)" no_requester
click "$BUTTON_MAKEDIR"
wait_until "$(scaled 20)" requester_window; pause 1.2
xd mousemove 430 364 click 1; pause 0.3
if guard; then xd type --delay 40 "made"; xd mousemove 355 386 click 1; fi
made() { [[ -d $M/src/made ]]; }
r=1; wait_until "$(scaled 20)" made && r=0
pause 1.2
step "makedir" $r

setpath right "$(aros_path "$M/xad")/" && setpath left "$(aros_path "$FX")/"
# rows: source, dot.tar
click_row "$ROW2"
dopus_cmd "+XADExtract"
extracted() { diff -r "$FX/source" "$M/xad"; }
r=1; wait_until "$(scaled 20)" extracted && r=0
pause 2
step "xadopus extract tar" $r

# typing in a lister opens a field over its path field that jumps to the
# name typed; when the lister window goes inactive without a click (here the
# X focus moves to the other lister, as when a new window opens), DOpus ends
# the field while its gadget is still active and frees the gadget at once
click_row "$ROW1"
xd type --delay 80 "do"; pause 1
read -r other _ <<< "$(lister_window right)" || true
[[ -n $other ]] && xd windowfocus "$other"
pause 2
alive; step "type-ahead field closed by another window" $?

# an LHA archive (User Menu: View archive and Extract archive go to XAD;
# tests/lha.py writes it, as Linux systems seldom have an LHA packer)
L=$M/lha
rm -rf "$L" "$M/xadlha"; mkdir -p "$L/files" "$M/xadlha"
printf 'archived file\n' > "$L/files/one.txt"; printf 'second file\n' > "$L/files/two words.txt"
binary_file "$L/files/blob.bin" 3000
python3 "$(dirname "${BASH_SOURCE[0]}")/lha.py" "$L/test.lha" "$L/files"/*
pause 1
setpath right "$(aros_path "$M/xadlha")/" && setpath left "$(aros_path "$L")/"
wait_screen "$(scaled 20)" 1
# rows: files, test.lha
click_row "$ROW2"
dopus_cmd "+XADExtract"
lha_extracted() { diff -r "$L/files" "$M/xadlha"; }
r=1; wait_until "$(scaled 20)" lha_extracted && r=0
pause 2
step "xadopus extract lha" $r

finish gui-scenario
