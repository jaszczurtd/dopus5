#!/usr/bin/env bash
# gui-dialog.sh: after gui-scenario.sh (two listers), with the window frames
# of the Linux desktop off, the requesters show as dialogs of the desktop
# (Library/linux_dialog.c, DOpus5/dopus-dialog):
# the confirmation of Delete (a requester of the function, SimpleRequest)
# over its lister, answered with Escape (the file stays) and with the key of
# Proceed (the file goes into the Trash, no other question); the replace
# requester (an
# AsyncRequest in a process of its own) answered with Skip and Replace; a
# long name that fits on the screen (Delete PERMANENT); Rename of a Linux
# name with a colon,
# taken unchanged. A helper that shows nothing in five seconds leaves the
# question to the requester of Intuition, the only place it shows.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/dialog

settled() { no_dialog && no_requester && pause 3 && no_dialog && no_requester; }

# drawer names of their own: goto_dir knows a drawer by its last name
rm -rf "$M"; mkdir -p "$M/dlg-del" "$M/dlg-src" "$M/dlg-dst"
echo keep > "$M/dlg-del/a.txt"

# Delete of a.txt: the dialog belongs to the left lister; Escape keeps it
goto_dir left "$M/dlg-del"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_DELETE"
r=1
if wait_until "$(scaled 20)" new_dialog; then
    id=$(dialog_window)
    ANSWERED_PID=$(dialog_pid "$id")
    transient=$(xprop -id "$id" WM_TRANSIENT_FOR 2>/dev/null | sed -n 's/.*# //p')
    read -r lister _ <<< "$(lister_window left)" || true
    pause 1
    xd windowfocus "$id"; pause 0.5
    xd key Escape
    wait_until "$(scaled 20)" settled && [[ -f $M/dlg-del/a.txt ]] && [[ $((transient)) == $((lister)) ]] && r=0
fi
alive || r=1
step "the Delete requester is a dialog over its lister; Escape keeps the file" $r

# Proceed (its key p): into the Trash, no other question (Escape left the
# file selected)
goto_dir left "$M/dlg-del"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_DELETE"
r=1
if answer_dialog p && wait_until "$(scaled 20)" settled; then
    trashed "$M/dlg-del/a.txt" && r=0
fi
alive || r=1
step "Proceed in the dialog moves the file into the Trash without another question" $r

# The replace requester: Skip on a.txt, Replace on b.txt
for f in a b; do echo "new $f" > "$M/dlg-src/$f.txt"; echo "old $f" > "$M/dlg-dst/$f.txt"; done
goto_dir right "$M/dlg-dst"
goto_dir left "$M/dlg-src"
click "$BUTTON_ALL"; pause 0.5
click "$BUTTON_COPY"
r=1
if answer_dialog s && answer_dialog r && wait_until "$(scaled 20)" settled; then
    [[ $(cat "$M/dlg-dst/a.txt") == "old a" && $(cat "$M/dlg-dst/b.txt") == "new b" ]] && r=0
fi
alive || r=1
step "the replace requester as a dialog: Skip, then Replace" $r

# A long name with no word break must leave the whole dialog on screen: the
# question of Delete PERMANENT that names the file
mkdir -p "$M/dlg-wrap"
long_name=$(printf '%255s' '' | tr ' ' W)
echo keep > "$M/dlg-wrap/$long_name"
goto_dir left "$M/dlg-wrap"
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
dopus_cmd "+Delete PERMANENT"
r=1
if answer_dialog p && wait_until "$(scaled 20)" new_dialog; then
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

# A Linux name with a colon (a:b.txt): Rename (the button under Makedir)
# asks for the new name in a dialog that refuses a path; OK without a change
# keeps the name as it is (before, the check refused the colon the name had)
BUTTON_RENAME="754 236"
answered_gone() { local id; id=$(dialog_window); [[ -z $id || $(dialog_pid "$id") != "$ANSWERED_PID" ]]; }
rm -rf "$M/dlg-colon"; mkdir -p "$M/dlg-colon"; echo keep > "$M/dlg-colon/a:b.txt"
r=1
if goto_dir left "$M/dlg-colon"; then
    click "$BUTTON_NONE"; pause 0.5
    click_row "$ROW1"
    click "$BUTTON_RENAME"
    answer_dialog Return && wait_until "$(scaled 10)" answered_gone && [[ -f $M/dlg-colon/a:b.txt ]] && r=0
fi
step "Rename takes an unchanged Linux name with a colon" $r
for _ in 1 2 3; do
    has_dialog || break
    xd windowfocus "$(dialog_window)"; xd key Escape; pause 1
done

# A helper that shows no window within five seconds (one that only sleeps,
# longer than the test waits: a helper that ends brings the requester at
# once) leaves the question to the requester of Intuition: the Delete
# confirmation, Escape keeps the file. The only test of that requester
# the directory resolved, not the helper: in the run directory of a system
# installation (run-dopus) the helper is a link into the installation
HELPER=$(realpath -m "$TEST_WORK/../run/DOpus5")/dopus-dialog
SLEEPER=$TEST_WORK/dialog-sleeper.pid
classic_request() { named_window "^$REQUESTER_NAME\$"; }
r=1 waited=
if [[ -x $HELPER ]] && mv "$HELPER" "$HELPER.real"; then
    printf '#!/bin/sh\necho $$ > "%s"\nexec sleep 600\n' "$SLEEPER" > "$HELPER"; chmod +x "$HELPER"
    rm -f "$SLEEPER"
    echo keep > "$M/dlg-del/b.txt"
    if goto_dir left "$M/dlg-del"; then
        click "$BUTTON_NONE"; pause 0.5
        click_row "$ROW1"
        click "$BUTTON_DELETE"
        started=$SECONDS
        if wait_until "$(scaled 20)" classic_request; then
            waited=$((SECONDS - started))
            pause 1
            xd windowfocus "$(classic_request | cut -d' ' -f1)"; pause 0.5; xd key Escape
            wait_until "$(scaled 10)" no_requester && [[ -f $M/dlg-del/b.txt ]] &&
                ((waited >= 4 && waited <= $(scaled 10))) && r=0
        fi
    fi
    rm -f "$HELPER"; mv "$HELPER.real" "$HELPER"
    # after a failure: the helper that still sleeps ends, so the requester
    # comes now and Escape closes it
    if ((r)) && [[ -s $SLEEPER ]] && kill "$(cat "$SLEEPER")" 2> /dev/null &&
        wait_until "$(scaled 10)" classic_request; then
        xd windowfocus "$(classic_request | cut -d' ' -f1)"; pause 0.5; xd key Escape
        wait_until "$(scaled 10)" no_requester
    fi
    rm -f "$SLEEPER"
fi
step "without a dialog in five seconds a requester of DOpus asks instead" $r "(after ${waited:-?} s)"

# after a failure: no dialog left open for the next tests
for _ in 1 2 3 4 5; do
    has_dialog || break
    xd windowfocus "$(dialog_window)"; xd key Escape; pause 1
done
finish gui-dialog
