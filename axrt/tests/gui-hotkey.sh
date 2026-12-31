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
# presses of R in the log (r: keysym 0x72, with Shift 0x52)
presses() { grep -c 'keysym 0x\(72\|52\), [rR])' "$XEV_LOG" 2> /dev/null; }

# a plain key goes to xlogo, not to DOpus. Nothing tells when xev has
# started: the key again until its log has one
plain_key() { xd key r; sleep 1; (($(presses) >= 2)); }
r=1; wait_until "$(scaled 10)" plain_key && pause 2 && [[ $(listers) == "$before" ]] && r=0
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
close_new_listers "$before_ids"
same() { [[ $(lister_ids) == "$before_ids" ]]; }
r=1; wait_until "$(scaled 20)" same && r=0
step "the lister opened by the hotkey closes" $r "($(listers) listers)"
# The GTK Key Finder looks up a typed local shortcut and receives the
# broker's global shortcut while its window owns the keyboard.
finder() { named_dialog '^Key Finder$'; }
finder_closed() { [[ -z $(finder) ]]; }
finder_text() {
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 1 key ctrl+a ctrl+c
    pause 0.3
    timeout 3 "$CLIPBOARD_PEER" read
}
screen_menu 15 60 144
entry=""; extended=""; captured=""; local_description=""; global_description=""
if wait_until "$(scaled 10)" finder && wait_until "$(scaled 5)" focus_gtk_window "$(finder)"; then
    eval "$(window_shell "$(finder)")"
    xd key F11; pause 0.5
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 1 key alt+t
    pause 0.4; xd key ctrl+a ctrl+c; pause 0.3
    extended=$(timeout 3 "$CLIPBOARD_PEER" read)
    xd key alt+t shift+alt+w; pause 1
    captured=$(finder_text)
    xd key alt+t ctrl+a
    xd type 'lshift lalt s'
    xd key Return; pause 1
    local_description=$(finder_text)
    xd key alt+k shift+alt+r; pause 1
    xd key ctrl+a ctrl+c; pause 0.3
    entry=$(timeout 3 "$CLIPBOARD_PEER" read)
    global_description=$(finder_text)
    xd key Escape
fi
r=1; [[ $extended == f11 && $captured == *"ScanDir MODE=name Work:"* ]] && r=0
step "Key Finder names extended keys and shows the instruction of a pressed local shortcut" $r "($extended, $captured)"
r=1; [[ $local_description == *"ScanDir MODE=name Sys:"* ]] && r=0
step "Project/Key Finder looks up a typed shortcut in GTK and displays its instruction" $r "($local_description)"
r=1; [[ $entry == *r && $global_description == *"ScanDir NEW MODE=name Ram:"* ]] &&
    same && wait_until "$(scaled 10)" finder_closed && r=0
step "Key Finder displays the pressed global shortcut and its instruction without running it; Escape closes it" $r \
    "($entry, $global_description, $(listers) listers)"
finish gui-hotkey
