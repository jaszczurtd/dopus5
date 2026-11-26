#!/usr/bin/env bash
# gui-filereq.sh: file requesters on Linux. The Volumes list shows the
# places, as the device list does (gui-devlist.sh): ROOT:, HOME:, RAM Disk:,
# the XDG user directories and the mounted media; the assigns of the runtime
# (C:, LIBS:, DEVS: ...) add rows. The requester is the one of the Desktop
# picture of the Environment editor; Cancel closes both. Counts the rows of
# the list (XWDLINES: the xwdlines tool; the assigns are white there). A
# requester without a drawer starts in the home directory, as DOpus works
# there (Program/main.c): Copy without a destination lister, a drawer name
# typed into its requester, and the copy lands in that drawer of the home
# directory (it used to be the run directory of DOpus, where no such drawer
# is). Earlier tests leave a destination lister on the right (gui-shell),
# which would take the copy without a requester; the test turns it off and
# leaves it so (the later tests do not use a destination). A requester left
# open is closed, so that the later tests find the lister free. {Rd} in a
# button asks for a drawer in a requester for drawers only
# (Program/function_parse.c): Return in its Drawer field reads the drawer
# typed there and the requester stays open; OK gives the drawer to the
# command (AxRT 068: that requester has no File field, and Return took an
# unset pointer for its text, which crashed DOpus).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

editor() { xd search --onlyvisible --name '^Environment$' 2>/dev/null | head -n 1; }
no_editor() { [[ -z $(editor) ]]; }
opened() { [[ -n $(new_windows "$1") ]]; }
# req_closed: the window $req is gone
req_closed() { ! windows_now | grep -qx "$req"; }
# close_req <x> <y>: Cancel or Abort at that point, then Escape (the
# requester of DOpus takes it), until $req is gone
close_req() {
    req_closed && return 0
    xd mousemove "$1" "$2" click 1
    wait_until "$(scaled 5)" req_closed || xd key Escape
    wait_until "$(scaled 5)" req_closed
}

# Settings/Environment..., the Backgrounds page (first in the list, scrolled
# to its top), the file button of the Desktop picture
xd mousemove 150 700 click 1; pause 0.4
xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 158 16; sleep 0.3
xd mousemove 186 128; sleep 0.3; xd mouseup 3
r=1 rows='?'
want=$(places_count)
if wait_until "$(scaled 20)" editor; then
    pause 2
    eval "$(xd getwindowgeometry --shell "$(editor)" 2>/dev/null)"
    ex=$X ey=$Y
    for _ in 1 2 3 4 5 6 7 8 9 10; do xd mousemove $((ex + 131)) $((ey + 270)) click 1; sleep 0.2; done
    xd mousemove $((ex + 33)) $((ey + 42)) click 1; pause 1.5
    before=$(windows_now)
    xd mousemove $((ex + 222)) $((ey + 73)) click 1
    if wait_until "$(scaled 20)" opened "$before"; then
        pause 1.5
        req=$(new_windows "$before" | head -n 1)
        eval "$(xd getwindowgeometry --shell "$req" 2>/dev/null)"
        rx=$X ry=$Y
        # Volumes, then the list: below the requester's top edge, above the
        # drawer field
        xd mousemove $((rx + 150)) $((ry + 459)) click 1
        shot=$TEST_WORK/filereq.xwd
        volume_rows() {
            xwd -root -silent > "$shot" &&
                rows=$("$XWDLINES" "$shot" $((rx + 12)) $((ry + 38)) 200 345 all 2>&1) &&
                [[ $rows == "$want" ]]
        }
        wait_until "$(scaled 10)" volume_rows && r=0
        # Cancel of the requester, then of the editor
        xd mousemove $((rx + 351)) $((ry + 459)) click 1; pause 1
    fi
    xd mousemove $((ex + 427)) $((ey + 305)) click 1
    wait_until "$(scaled 20)" no_editor
fi
step "file requester: Volumes lists only the places ($rows rows, expected $want)" $r
step "the editor and its requester closed" "$([[ -z $(editor) ]] && echo 0 || echo 1)"

# The drawer of the home directory (HOME: of AxRT comes from the passwd
# entry), a name no other run uses
home=$(getent passwd "$(id -u)" | cut -d: -f6)
D=dopus-filereq-$$-$RANDOM
F=$TEST_WORK/filereq; rm -rf "$F"; mkdir -p "$F" "$home/$D"; echo home > "$F/start.txt"
copied() { [[ -f $home/$D/start.txt ]]; }
# lister_off <side>: the popup menu of the lister's status area (SRCE or
# DEST, at the right end of its path bar), Turn Off (the third item, 38
# pixels below; the menu may be pushed left by the screen edge, so the
# release point stays near the click)
lister_off() {
    local g sx sy
    read -r -a g <<< "$(lister_window "$1")"
    [[ ${#g[@]} == 5 ]] || return 0
    sx=$((g[1] + g[3] - 48)) sy=$((g[2] + 39))
    xd mousemove "$sx" "$sy"; sleep 0.3; xd mousedown 1; pause 1
    xd mousemove $((sx + 15)) $((sy + 38)); sleep 0.5; xd mouseup 1; pause 1
}
r=1 size='no requester'
if goto_dir left "$F"; then
    lister_off right
    click_row "$ROW1"
    before=$(windows_now)
    click "$BUTTON_COPY"
    if wait_until "$(scaled 20)" opened "$before"; then
        pause 1.5
        req=$(new_windows "$before" | head -n 1)
        eval "$(xd getwindowgeometry --shell "$req" 2>/dev/null)"
        size="${WIDTH}x$HEIGHT"
        # "Select Destination" is the ASL requester (400x500) when no other
        # lister could be the destination; otherwise (after gui-shell) it is
        # the selection list of DOpus with the paths of those listers, a path
        # field, OK and Abort (250x241, Program/function_run.c). Measured
        # from the bottom edge of the X window, the
        # drawer or path field lies 59 to 72 pixels up in both, OK and
        # Cancel or Abort 32 to 50. A name typed into the field is relative
        # to the current directory of DOpus
        xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 65)) click 1; pause 0.4
        guard && xd key ctrl+x && xd type --delay 40 "$D"
        pause 0.5
        xd mousemove $((X + 40)) $((Y + HEIGHT - 41)) click 1
        wait_until "$(scaled 20)" copied && r=0
        # a requester still open keeps the lister busy for the later tests
        close_req $((X + WIDTH - 40)) $((Y + HEIGHT - 41))
    fi
fi
step "a requester without a drawer starts in the home directory (copy in ~/$D, requester $size)" $r
pause 1
rm -rf "${home:?}/$D"

# {Rd} in a button of a test bank (the left lister its source): the drawer
# typed into the Drawer field, Return, then OK (offsets as above: the
# requester for drawers only of the Copy destination)
P=$TEST_WORK/filereq-rd; rm -rf "$P"; mkdir -p "$P/pick"
BANK=$P/rd.bank
wrote() { [[ -s $P/out.txt ]]; }
r=1 size='no requester' kept=no
if load_bank "$BANK" "Rd test" "rd|0|1|printf '%s' {Rd} > $P/out.txt"; then
    # a bank of one button is wider than tall: its drag bar on the left
    # (28x12 for "rd"); three quarters across and down is the button with
    # the drag bar on the left or on top
    eval "$(test_bank_window "Rd test")"
    bx=$((X + WIDTH * 3 / 4)) by=$((Y + HEIGHT * 3 / 4))
    activate_lister left
    before=$(windows_now)
    xd mousemove "$bx" "$by" click 1
    if wait_until "$(scaled 20)" opened "$before"; then
        pause 1.5
        req=$(new_windows "$before" | head -n 1)
        eval "$(xd getwindowgeometry --shell "$req" 2>/dev/null)"
        size="${WIDTH}x$HEIGHT"
        xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - 65)) click 1; pause 0.4
        guard && xd key ctrl+x && xd type --delay 40 "$(aros_path "$P/pick")" && xd key Return
        pause 2
        alive && ! req_closed && kept=yes
        xd mousemove $((X + 40)) $((Y + HEIGHT - 41)) click 1
        wait_until "$(scaled 10)" wrote && [[ $kept == yes && $(cat "$P/out.txt") == *filereq-rd/pick* ]] && r=0
        close_req $((X + WIDTH - 40)) $((Y + HEIGHT - 41))
    fi
fi
step "Return in the Drawer field of a requester for drawers only reads that drawer (requester $size, open after Return: $kept)" $r \
    "($(cat "$P/out.txt" 2>/dev/null))"
# the other tests need the screen as it was
r=1; alive && close_bank "$BANK" "Rd test" && r=0
step "the test bank of {Rd} closes" $r
finish gui-filereq
