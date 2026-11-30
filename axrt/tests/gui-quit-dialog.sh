#!/usr/bin/env bash
# gui-quit-dialog.sh: with the window frames of the Linux desktop on as
# DOpus tells the library (linux_frames), the confirmation of Delete stays
# open as a dialog of the desktop (Library/linux_dialog.c) for the SIGTERM
# that run-tests.sh sends next: DOpus must quit, and the dialog with it.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
Q=$TEST_WORK/quit-dialog

rm -rf "$Q"; mkdir -p "$Q"; echo keep > "$Q/a.txt"
linux_frames 1
r=1
if goto_dir left "$Q"; then
    click_row "$ROW1"
    click "$BUTTON_DELETE"
    wait_until "$(scaled 20)" has_dialog && r=0
fi
step "the Delete requester is open as a dialog of the desktop" $r
pause 1
finish gui-quit-dialog
