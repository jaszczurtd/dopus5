#!/usr/bin/env bash
# gui-quit.sh: ASL requesters stay open for the SIGTERM that run-tests.sh
# sends next (as at a logout): a module asking for a file (the Desktop
# picture of the Environment editor), a function asking for its destination
# (Copy without a destination lister, its source lister busy) and a button
# bank asking which bank to load (Settings/Buttons/Load..., a requester
# process of the library; its requester covers the top of the lister, so it
# comes last). A process waiting in an ASL requester does not read its quit
# message, and DOpus waited for it forever (Program/linux_session.c).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

# opened <list>: a window opened since that list of windows_now
opened() { [[ -n $(new_windows "$1") ]]; }
editor() { xd search --onlyvisible --name '^Environment$' 2>/dev/null | head -n 1; }
settings_menu() { # settings_menu <x> <y> [<x> <y>]: an item, or one of a submenu
    xd mousemove 150 700 click 1; pause 0.4
    xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 158 16; sleep 0.3
    xd mousemove "$1" "$2"; sleep 0.5
    [[ -n ${3:-} ]] && { xd mousemove 300 "$2"; sleep 0.5; xd mousemove "$3" "$4"; sleep 0.5; }
    xd mouseup 3
}

# Settings/Environment..., the Backgrounds page (first in the list, scrolled
# to its top), the file button of the Desktop picture
settings_menu 186 128
r=1
if wait_until "$(scaled 20)" editor; then
    pause 2
    eval "$(xd getwindowgeometry --shell "$(editor)" 2>/dev/null)"
    for _ in 1 2 3 4 5 6 7 8 9 10; do xd mousemove $((X + 131)) $((Y + 270)) click 1; sleep 0.2; done
    xd mousemove $((X + 33)) $((Y + 42)) click 1; pause 1.5
    before=$(windows_now)
    xd mousemove $((X + 222)) $((Y + 73)) click 1
    wait_until "$(scaled 20)" opened "$before" && r=0
fi
step "the file requester of the Environment editor is open" $r
pause 1

# Copy of a file without a destination lister: the function asks for one
Q=$TEST_WORK/quit; rm -rf "$Q"; mkdir -p "$Q"; echo a > "$Q/a.txt"
r=1
if goto_dir left "$Q"; then
    click_row "$ROW1"
    before=$(windows_now)
    click "$BUTTON_COPY"
    wait_until "$(scaled 20)" opened "$before" && r=0
fi
step "Copy without a destination asks for one in a requester" $r
pause 1

# Settings/Buttons/Load...: a new bank whose process asks for the file
before=$(windows_now)
settings_menu 186 236 340 297
r=1; wait_until "$(scaled 20)" opened "$before" && r=0
step "the file requester of Settings/Buttons/Load... is open" $r
pause 2
finish gui-quit
