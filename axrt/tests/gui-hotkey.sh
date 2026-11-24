#!/usr/bin/env bash
# gui-hotkey.sh: a global DOpus hotkey works while a Linux program has the
# keyboard focus. run-tests.sh makes the first button of the default hotkey
# bank global (Shift+Alt+R, ScanDir NEW on RAM:); with the focus in xlogo the
# key opens a new lister and does not reach xlogo, while a key without
# Control, Alt or Amiga reaches xlogo (xev watches the keys of its window).
# The test closes the lister it opened, so that later tests find only their
# own listers.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

# lister_ids: X windows of DOpus listers, sorted (see lister_window)
lister_ids() {
    # SCREEN and WINDOW come from getwindowgeometry --shell
    # shellcheck disable=SC2034
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        [[ $(xd getwindowname "$w" 2>/dev/null) == "$REQUESTER_NAME" ]] && continue
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        [[ ${WIDTH:-0} -ge 400 && ${WIDTH:-0} -le 500 && ${HEIGHT:-0} -gt 300 ]] && echo "$w"
    done | sort
}
listers() { lister_ids | grep -c .; }

xlogo -geometry 200x150+540+620 &
logo=$!
# xlogo sets no _NET_WM_PID; its X class finds it. After gui-drag.sh the
# search of xdotool once came back empty for 10 s while the window tree of
# the X server listed the window: then the tree gives it, when it is viewable
logo_window() {
    local id
    id=$(xd search --onlyvisible --class '^xlogo$' 2>/dev/null | head -n 1)
    if [[ -z $id ]]; then
        id=$(xwininfo -root -tree 2>/dev/null | sed -n 's/^ *\(0x[0-9a-f]*\) "xlogo": ("xlogo" "XLogo").*/\1/p' | head -n 1)
        [[ -n $id ]] && xwininfo -id "$id" 2>/dev/null | grep -q 'Map State: IsViewable' || id=
    fi
    [[ -n $id ]] && echo "$id"
}
wait_until 10 logo_window
w=$(logo_window)
before=$(listers)
before_ids=$(lister_ids)
focused() { [[ -n $w && $(xd getwindowfocus 2>/dev/null) == "$w" ]]; }
# DOpus may still activate one of its windows after the previous test: set
# the focus until it stays
focus_logo() { xd windowfocus "$w" 2>/dev/null; sleep 0.5; focused; }
wait_screen "$(scaled 20)" 1
r=1; wait_until 10 focus_logo && r=0
# on a failure: the window that has the focus instead
holder=$(xd getwindowfocus 2>/dev/null)
step "xlogo has the keyboard focus" $r "(xlogo ${w:-none}, focus $holder $(xd getwindowname "$holder" 2>/dev/null))"

# keys that reach xlogo's window (KeyPress is no exclusive selection). The
# pointer goes off xlogo: over its inner widget, which takes key presses
# itself, a press would not come up to the window xev watches
xd mousemove 100 780
XEV_LOG=$TEST_WORK/hotkey-xev.log
stdbuf -oL xev -id "$w" -event keyboard > "$XEV_LOG" 2>&1 &
xevp=$!
sleep 1
# presses of R in the log (r: keysym 0x72, with Shift 0x52)
presses() { grep -c 'keysym 0x\(72\|52\), [rR])' "$XEV_LOG" 2> /dev/null; }

# a plain key goes to xlogo, not to DOpus
xd key r; pause 2
r=1; [[ $(presses) -ge 2 && $(listers) == "$before" ]] && r=0
step "a key without Control, Alt or Amiga stays with the program" $r "($(presses) press/release lines)"
seen=$(presses)

focus_logo > /dev/null
xd key shift+alt+r
more() { [[ $(listers) -gt $before ]]; }
r=1; wait_until "$(scaled 20)" more && r=0
pause 2
step "global hotkey with another program focused opens a lister" $r "($before -> $(listers))"
[[ $(presses) == "$seen" ]]; step "the global hotkey does not reach the focused program" $? "($seen -> $(presses))"

kill "$xevp" "$logo" 2>/dev/null
wait "$xevp" "$logo" 2>/dev/null

# close the new lister through its close gadget (top left corner)
for nw in $(comm -13 <(echo "$before_ids") <(lister_ids)); do
    eval "$(xd getwindowgeometry --shell "$nw" 2>/dev/null)"
    xd mousemove $((X + 16)) $((Y + 16)) click 1; pause 1
done
same() { [[ $(lister_ids) == "$before_ids" ]]; }
r=1; wait_until "$(scaled 20)" same && r=0
step "the lister opened by the hotkey closes" $r "($(listers) listers)"
finish gui-hotkey
