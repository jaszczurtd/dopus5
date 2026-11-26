# shellcheck shell=bash
# DOpus windows on the X display, for run-tests.sh and the GUI tests
# (lib.sh). All AxRT windows have the X class AxRT_Window; the window name
# is the Intuition title: requesters are "Directory Opus Request", listers
# show their title.

XDOTOOL=${XDOTOOL:-xdotool}
REQUESTER_NAME="Directory Opus Request"

xd() { "$XDOTOOL" "$@"; }

# lister_window <left|right>: X window of a lister (400 to 500 pixels wide,
# higher than 300, not a requester; the start-up picture and the button bank
# are smaller), as "<id> <x> <y> <w> <h>"
lister_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        [[ $(xd getwindowname "$w" 2>/dev/null) == "$REQUESTER_NAME" ]] && continue
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        [[ ${WIDTH:-0} -ge 400 && ${WIDTH:-0} -le 500 && ${HEIGHT:-0} -gt 300 ]] || continue
        if [[ $1 == left && $X -lt 640 || $1 == right && $X -ge 640 ]]; then
            echo "$w $X $Y $WIDTH $HEIGHT"
            return 0
        fi
    done
    return 1
}

# bank_window <x y>: X window of the button bank around that point (narrower
# than 200 pixels), as "<id> <x> <y> <w> <h>"
bank_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW px py
    read -r px py <<< "$1"
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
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
    eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
    echo "$w $X $Y $WIDTH $HEIGHT"
}

# requester_window: an open DOpus requester, as "<id> <x> <y> <w> <h>";
# no_requester: none
requester_window() {
    # shellcheck disable=SC2034 # SCREEN and WINDOW come from getwindowgeometry
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --name "^$REQUESTER_NAME\$" 2>/dev/null); do
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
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
