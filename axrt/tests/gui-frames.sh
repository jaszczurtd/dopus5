#!/usr/bin/env bash
# gui-frames.sh: the window frames of the Linux desktop, under the window
# manager (run-tests.sh --wm). A requester of DOpus closed from the window
# manager (as the panel closes it) is cancelled: the file of a Delete stays.
# Frames of the Linux Desktop (Environment, Lister Display; AxRT
# WA_HostDecoration) turned on: the listers open again in the frame of the
# window manager (_NET_FRAME_EXTENTS with a top), and so does the
# Environment editor; maximised from the window manager and back, the left
# lister grows and returns to its place; a lister closes from the window
# manager. Turned off, the listers are in the frames of Intuition again.
# dopus/LinuxFrames follows the option.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
FRAMES_VAR=$(realpath -m "$TEST_WORK/../run/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames")
var_is() { [[ $(cat "$FRAMES_VAR" 2>/dev/null) == "$1" ]]; }

# top_extent <window>: the height of the title bar the window manager draws
# around the window (none: 0)
top_extent() {
    local t
    t=$(xprop -id "$1" _NET_FRAME_EXTENTS 2>/dev/null | sed -n 's/.*= [0-9]*, [0-9]*, \([0-9]*\), [0-9]*$/\1/p')
    echo "${t:-0}"
}
framed() { (($(top_extent "$1") > 0)); }
left_lister() { lister_window left | cut -d' ' -f1; }
left_framed() { local w; w=$(left_lister); [[ -n $w ]] && framed "$w"; }
left_plain() { local w; w=$(left_lister); [[ -n $w ]] && ! framed "$w"; }
gone() { ! windows_now | grep -qx "$1"; }

# A Delete asks first; the requester closed from the window manager cancels
F=$TEST_WORK/frames; rm -rf "$F"; mkdir -p "$F"; echo a > "$F/keep.txt"
r=1
if goto_dir left "$F"; then
    click_row "$ROW1"
    click "$BUTTON_DELETE"
    if wait_until "$(scaled 20)" requester_window; then
        pause 1
        read -r req _ <<< "$(requester_window)"
        wmctrl -i -c "$req"
        wait_until "$(scaled 10)" no_requester && pause 2 && [[ -f $F/keep.txt ]] && alive && r=0
    fi
fi
step "a requester closed from the window manager is cancelled (the file stays)" $r
if ! no_requester; then
    xd key Escape
    wait_until "$(scaled 5)" no_requester
fi

# The option on: the editor in the frames of Intuition (its height for the
# points inside it later), then the listers in the frame of the window
# manager
r=1
if open_env_editor; then
    plain_height=$HEIGHT
    env_page "$ENV_LISTER_PAGE"
    env_click "${ENV_LINUX_FRAMES[@]}"; pause 0.5
    env_click 239 305
    wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 30)" left_framed &&
        wait_until "$(scaled 5)" var_is 1 && r=0
fi
step "Frames of the Linux Desktop on: the listers open in the frame of the window manager, dopus/LinuxFrames 1" \
    $r "(title bar $(top_extent "$(left_lister)"), variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2

# The Environment editor in that frame: its top border is thinner, the
# points inside it are higher up by the difference; Cancel closes it
r=1
if open_env_editor; then
    ENV_DY=$((plain_height - HEIGHT))
    framed "$(env_editor)" && ((ENV_DY > 0)) && r=0
    env_click 427 305
    wait_until "$(scaled 20)" no_env_editor || r=1
fi
step "the Environment editor opens in the frame of the window manager and closes with Cancel" $r \
    "(top border thinner by ${ENV_DY:-?})"

# Maximised from the window manager, then back
read -r lw lx ly lwidth lheight <<< "$(lister_window left)"
# geometry: "x y width height" of the left lister
geometry() { window_shell "$lw" | awk -F= '/^X=/ {x = $2} /^Y=/ {y = $2} /^WIDTH=/ {w = $2} /^HEIGHT=/ {h = $2} END {print x, y, w, h}'; }
large() { local g; read -r -a g <<< "$(geometry)"; ((${g[2]:-0} > 1000 && ${g[3]:-0} > 600)); }
back() { [[ $(geometry) == "$lx $ly $lwidth $lheight" ]]; }
r=1
if [[ -n $lw ]]; then
    wmctrl -i -r "$lw" -b add,maximized_vert,maximized_horz
    wait_until "$(scaled 10)" large && pause 2 && alive && r=0
fi
step "the left lister maximised from the window manager" $r "($(geometry))"
r=1
if [[ -n $lw ]]; then
    wmctrl -i -r "$lw" -b remove,maximized_vert,maximized_horz
    wait_until "$(scaled 10)" back && pause 2 && alive && r=0
fi
step "and back to its place and size" $r "($(geometry), was $lx $ly $lwidth $lheight)"

# A second lister on the right (double click on the screen background,
# here: it would cover the editor), closed from the window manager
lister_window right > /dev/null || { xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2; }
read -r rw _ <<< "$(lister_window right)" || true
r=1
if [[ -n $rw ]] && framed "$rw"; then
    wmctrl -i -c "$rw"
    wait_until "$(scaled 10)" gone "$rw" && pause 1 && alive && r=0
fi
step "a lister in the frame of the window manager closes from it" $r

# The option off again, from the editor in the frame of the window manager
r=1
if open_env_editor; then
    env_page "$ENV_LISTER_PAGE"
    env_click "${ENV_LINUX_FRAMES[@]}"; pause 0.5
    env_click 239 305
    wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 30)" left_plain &&
        wait_until "$(scaled 5)" var_is 0 && r=0
fi
ENV_DY=0
step "Frames of the Linux Desktop off: the listers in the frames of Intuition, dopus/LinuxFrames 0" $r \
    "(title bar $(top_extent "$(left_lister)"), variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2

finish gui-frames
