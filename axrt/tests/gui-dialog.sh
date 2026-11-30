#!/usr/bin/env bash
# gui-dialog.sh: after gui-scenario.sh (two listers), with the window frames
# of the Linux desktop on as DOpus tells the library (linux_frames: the open
# windows keep their frames of Amiga), the requesters with buttons only show
# as dialogs of the desktop (Library/linux_dialog.c, DOpus5/dopus-dialog):
# the confirmation of Delete (a requester of the function, SimpleRequest)
# over its lister, answered with Escape (the file stays) and with the key of
# Delete All (the file goes, no other question); the replace requester (an
# AsyncRequest in a process of its own) answered with Skip and Replace.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/dialog

# answer <key>: waits for a dialog of another process than the one answered
# before (last_pid), activates it and presses the key
last_pid=
new_dialog() { local id; id=$(dialog_window) && [[ -n $id && $(dialog_pid "$id") != "$last_pid" ]]; }
answer() {
    local id
    wait_until "$(scaled 20)" new_dialog || return 1
    pause 1
    id=$(dialog_window)
    last_pid=$(dialog_pid "$id")
    xd windowfocus "$id"; pause 0.5
    xd key "$1"
}
settled() { no_dialog && no_requester && pause 3 && no_dialog && no_requester; }

# drawer names of their own: goto_dir knows a drawer by its last name
rm -rf "$M"; mkdir -p "$M/dlg-del" "$M/dlg-src" "$M/dlg-dst"
echo keep > "$M/dlg-del/a.txt"
linux_frames 1

# Delete of a.txt: the dialog belongs to the left lister; Escape keeps it
goto_dir left "$M/dlg-del"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_DELETE"
r=1
if wait_until "$(scaled 20)" new_dialog; then
    id=$(dialog_window)
    last_pid=$(dialog_pid "$id")
    transient=$(xprop -id "$id" WM_TRANSIENT_FOR 2>/dev/null | sed -n 's/.*# //p')
    read -r lister _ <<< "$(lister_window left)" || true
    pause 1
    xd windowfocus "$id"; pause 0.5
    xd key Escape
    wait_until "$(scaled 20)" settled && [[ -f $M/dlg-del/a.txt ]] && [[ $((transient)) == $((lister)) ]] && r=0
fi
alive || r=1
step "the Delete requester is a dialog over its lister; Escape keeps the file" $r

# Delete All (its key d): no other question (Escape left the file selected)
goto_dir left "$M/dlg-del"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_DELETE"
r=1
if answer d && wait_until "$(scaled 20)" settled; then
    [[ ! -e $M/dlg-del/a.txt ]] && r=0
fi
alive || r=1
step "Delete All in the dialog deletes without another question" $r

# The replace requester: Skip on a.txt, Replace on b.txt
for f in a b; do echo "new $f" > "$M/dlg-src/$f.txt"; echo "old $f" > "$M/dlg-dst/$f.txt"; done
goto_dir right "$M/dlg-dst"
goto_dir left "$M/dlg-src"
click "$BUTTON_ALL"; pause 0.5
click "$BUTTON_COPY"
r=1
if answer s && answer r && wait_until "$(scaled 20)" settled; then
    [[ $(cat "$M/dlg-dst/a.txt") == "old a" && $(cat "$M/dlg-dst/b.txt") == "new b" ]] && r=0
fi
alive || r=1
step "the replace requester as a dialog: Skip, then Replace" $r

# A long name with no word break must leave the whole dialog on screen.
mkdir -p "$M/dlg-wrap"
long_name=$(printf '%255s' '' | tr ' ' W)
echo keep > "$M/dlg-wrap/$long_name"
goto_dir left "$M/dlg-wrap"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_DELETE"
r=1
if answer p && wait_until "$(scaled 20)" new_dialog; then
    id=$(dialog_window)
    read -r screen_width _ <<< "$(xd getdisplaygeometry)"
    read -r dialog_x dialog_width <<< "$(xwininfo -id "$id" | awk '/Absolute upper-left X:/ {x=$NF} /Width:/ {print x, $NF; exit}')"
    if [[ -n $dialog_x && -n $dialog_width ]] && ((dialog_x >= 0 && dialog_x + dialog_width <= screen_width)); then
        r=0
    fi
    xd windowfocus "$id"; xd key Escape
    wait_until "$(scaled 20)" settled && [[ -f $M/dlg-wrap/$long_name ]] || r=1
fi
step "a Delete dialog with a 255-byte name fits on screen" $r "(${dialog_width:-?} px)"

# after a failure: no dialog left open for the next tests
for _ in 1 2 3 4 5; do
    has_dialog || break
    xd windowfocus "$(dialog_window)"; xd key Escape; pause 1
done
linux_frames 0
finish gui-dialog
