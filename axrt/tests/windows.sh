# shellcheck shell=bash
# DOpus windows on the X display, for run-tests.sh and the GUI tests
# (lib.sh). All AxRT windows have the X class AxRT_Window; the window name
# is the Intuition title: requesters are "Directory Opus Request", listers
# show their title.

XDOTOOL=${XDOTOOL:-xdotool}
REQUESTER_NAME="Directory Opus Request"

xd() { "$XDOTOOL" "$@"; }

# window_shell <id>: WINDOW, X, Y (on the screen), WIDTH and HEIGHT of an X
# window as shell assignments, as from xdotool getwindowgeometry --shell.
# xdotool adds the place of the window inside the frame of the window
# manager once more: nothing for the frames of Intuition, but for the frame
# of the window manager (AxRT WA_HostDecoration) its title bar and borders;
# xwininfo tells where the window is on the screen. Without a window id
# xwininfo waits for a click on a window, so an empty id ends here
window_shell() {
    [[ $1 =~ ^(0x[0-9a-fA-F]+|[0-9]+)$ ]] || return 1
    xwininfo -id "$1" 2>/dev/null | awk -v id="$1" '
        /Absolute upper-left X:/ { x = $4 } /Absolute upper-left Y:/ { y = $4 }
        /^  Width:/ { w = $2 } /^  Height:/ { h = $2 }
        END { if (w != "") printf "WINDOW=%s\nX=%s\nY=%s\nWIDTH=%s\nHEIGHT=%s\n", id, x, y, w, h }'
}

# pl_layout: the X server took the pl layout of setxkbmap: AltGr with the
# key A types aogonek. Xvfb goes back to its first keymap when its last
# client leaves, so another client must stay connected meanwhile
pl_layout() { xkbcomp -xkb "$DISPLAY" - 2> /dev/null | grep -A2 'key <AC01>' | grep -q aogonek; }

# lister_ids: X windows of DOpus listers, sorted (see lister_window)
lister_ids() {
    # WINDOW comes from window_shell, SCREEN stays unused
    # shellcheck disable=SC2034
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        [[ $(xd getwindowname "$w" 2>/dev/null) == "$REQUESTER_NAME" ]] && continue
        eval "$(window_shell "$w")"
        [[ ${WIDTH:-0} -ge 400 && ${WIDTH:-0} -le 500 && ${HEIGHT:-0} -gt 300 ]] && echo "$w"
    done | sort
}

# close_new_listers <lister ids from before>: the listers opened since go,
# through the close gadget in their top left corner
close_new_listers() {
    # WINDOW comes from window_shell, SCREEN stays unused
    # shellcheck disable=SC2034
    local nw X Y WIDTH HEIGHT SCREEN WINDOW
    for nw in $(comm -13 <(echo "$1") <(lister_ids)); do
        eval "$(window_shell "$nw")"
        xd mousemove $((X + 16)) $((Y + 16)) click 1; pause 1
    done
}

# lister_window <left|right>: X window of a lister (400 to 500 pixels wide,
# higher than 300, not a requester; the start-up picture and the button bank
# are smaller), as "<id> <x> <y> <w> <h>": of the listers on that half of the
# screen the one furthest to that side (another lister, e.g. the device list
# of gui-devlist.sh, may lie between them, and windows opened again get new
# ids, so the first found is not always the one)
lister_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW best=
    local -i best_x=-1
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        [[ $(xd getwindowname "$w" 2>/dev/null) == "$REQUESTER_NAME" ]] && continue
        eval "$(window_shell "$w")"
        [[ ${WIDTH:-0} -ge 400 && ${WIDTH:-0} -le 500 && ${HEIGHT:-0} -gt 300 ]] || continue
        if [[ $1 == left ]]; then
            ((X < 640 && (best_x < 0 || X < best_x))) || continue
        else
            ((X >= 640 && (best_x < 0 || X > best_x))) || continue
        fi
        best="$w $X $Y $WIDTH $HEIGHT"
        best_x=$X
    done
    [[ -n $best ]] && echo "$best"
}

# bank_window <x y>: X window of the button bank around that point (narrower
# than 200 pixels), as "<id> <x> <y> <w> <h>"
bank_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW px py
    read -r px py <<< "$1"
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        eval "$(window_shell "$w")"
        (( ${WIDTH:-0} < 200 && X <= px && px < X + WIDTH && Y <= py && py < Y + HEIGHT )) || continue
        echo "$w $X $Y $WIDTH $HEIGHT"
        return 0
    done
    return 1
}

# named_window <pattern>: the first visible X window of DOpus whose name
# matches that regular expression, as "<id> <x> <y> <w> <h>"
named_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    # one pattern per search (--name and --class only say what it matches)
    w=$(comm -12 <(xd search --onlyvisible --name "$1" 2>/dev/null | sort) \
        <(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null | sort) | head -n 1)
    [[ -n $w ]] || return 1
    eval "$(window_shell "$w")"
    echo "$w $X $Y $WIDTH $HEIGHT"
}

# requester_window: an open DOpus requester, as "<id> <x> <y> <w> <h>";
# no_requester: none
requester_window() {
    # shellcheck disable=SC2034 # WINDOW comes from window_shell
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --name "^$REQUESTER_NAME\$" 2>/dev/null); do
        eval "$(window_shell "$w")"
        echo "$w $X $Y $WIDTH $HEIGHT"
        return 0
    done
    return 1
}
no_requester() { ! requester_window > /dev/null; }

# windows_now: the AxRT windows on the display, sorted; new_windows <list>:
# those that opened since windows_now gave that list
windows_now() { xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null | sort; }
new_windows() { comm -13 <(printf '%s\n' "$1") <(windows_now); }

# dialog_window: an open dialog of the desktop (dopus-dialog, the helper of
# Library/linux_dialog.c), as its X window id; no_dialog: none. The helper
# is a GTK program: its X class is dopus-dialog. Its progress windows are not
# dialogs, nor are the button banks and icon groups it shows with Frames of
# the Linux Desktop on (Library/linux_dialog_panel.c), nor its Checksums
# window
dialog_window() {
    local id
    for id in $(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null); do
        case $(xprop -id "$id" -notype WM_WINDOW_ROLE 2>/dev/null) in
            *'"dopus-progress"' | *'"dopus-button-bank"' | *'"dopus-icon-group"' | *'"dopus-checksum"' | \
                *'"dopus-lister"') ;;
            *) echo "$id"; return 0 ;;
        esac
    done
    return 1
}
no_dialog() { [[ -z $(dialog_window) ]]; }
# progress_window: the progress window of a lister (dopus-dialog, role
# dopus-progress), as its X window id
progress_window() {
    local id
    for id in $(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null); do
        if [[ $(xprop -id "$id" -notype WM_WINDOW_ROLE 2>/dev/null) == 'WM_WINDOW_ROLE = "dopus-progress"' ]]; then
            echo "$id"
            return 0
        fi
    done
    return 1
}
has_dialog() { ! no_dialog; }
# dialog_pid <window>: the process of a dialog (each dialog is a process of
# its own; the X server may give the next one the same window id)
dialog_pid() { xprop -id "$1" _NET_WM_PID 2>/dev/null | sed -n 's/.*= //p'; }
# named_dialog <name pattern>: an open dialog of the desktop with that title,
# as its X window id
named_dialog() {
    local id
    id=$(comm -12 <(xd search --onlyvisible --name "$1" 2>/dev/null | sort) \
        <(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null | sort) | head -n 1)
    [[ -n $id ]] && echo "$id"
}
# answer_dialog <key>: waits for a dialog of the desktop of another process
# than the one answered before (ANSWERED_PID), gives it the keyboard and
# presses the key (each button has the key of the requester of Intuition:
# the letter its label marks or its first free letter, y, n, Escape, Return);
# a requester of Intuition in its place does not count
ANSWERED_PID=
new_dialog() { local id; id=$(dialog_window) && [[ -n $id && $(dialog_pid "$id") != "$ANSWERED_PID" ]]; }
answer_dialog() {
    local id
    wait_until "$(scaled 20)" new_dialog || return 1
    pause 1
    id=$(dialog_window)
    ANSWERED_PID=$(dialog_pid "$id")
    xd windowfocus "$id"; pause 0.5
    xd key "$1"
}
# answer_dialog_text <text>: the same for a dialog with a text field (a name,
# a pattern): the text in its field in place of what is there, then Return
answer_dialog_text() {
    answer_dialog ctrl+a || return 1
    xd key BackSpace
    xd type --delay 40 "$1"
    xd key Return
}
