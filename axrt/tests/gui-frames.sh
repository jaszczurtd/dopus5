#!/usr/bin/env bash
# gui-frames.sh: the window frames of the Linux desktop, under the window
# manager (run-tests.sh --wm). A requester of DOpus closed from the window
# manager (as the panel closes it) is cancelled: the file of a Delete stays.
# Frames of the Linux Desktop (Environment, Lister Display; AxRT
# WA_HostDecoration) turned on: the listers open again in the frame of the
# window manager (_NET_FRAME_EXTENTS with a top), and so does the
# Environment editor; maximised from the window manager and back, the left
# lister grows and returns to its place; a lister closes from the window
# manager; a requester is a dialog of the desktop over its lister, cancelled
# when closed from the window manager. Turned off, the listers are in the
# frames of Intuition again.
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

# bank_button <n>: clicks button n (from 0: All, None, Copy ... Delete is 5)
# of the Vertical bank. With the option on the bank is a GTK panel
# (Library/linux_dialog_panel.c): its 27 buttons share its height below the
# header, in rows of the same height
BANK_BUTTONS=27
bank_button() {
    local panel row X Y WIDTH HEIGHT WINDOW SCREEN
    panel=$(named_dialog '^Vertical$')
    if [[ -n $panel ]] && xprop -id "$panel" WM_WINDOW_ROLE | grep -q '"dopus-button-bank"'; then
        eval "$(window_shell "$panel")"
        row=$((HEIGHT / BANK_BUTTONS))
        xd mousemove "$((X + WIDTH / 2))" "$((Y + HEIGHT - (BANK_BUTTONS - $1) * row + row / 2))" click 1
    else
        click "754 $((68 + 12 * $1))"
    fi
}

# A Delete asks first, in a dialog of the desktop; closed from the window
# manager it cancels
F=$TEST_WORK/frames; rm -rf "$F"; mkdir -p "$F"; echo a > "$F/keep.txt"
r=1
if goto_dir left "$F"; then
    click_row "$ROW1"
    click "$BUTTON_DELETE"
    if wait_until "$(scaled 20)" new_dialog; then
        pause 1
        req=$(dialog_window)
        ANSWERED_PID=$(dialog_pid "$req")
        wmctrl -i -c "$req"
        wait_until "$(scaled 10)" no_dialog && pause 2 && [[ -f $F/keep.txt ]] && alive && r=0
    fi
fi
step "a requester closed from the window manager is cancelled (the file stays)" $r
if ! no_dialog; then
    xd windowfocus "$(dialog_window)"; xd key Escape
    wait_until "$(scaled 5)" no_dialog
fi

# The option on: the editor in the frames of Intuition (its height for the
# points inside it later), then the listers in the frame of the window
# manager
r=1
if open_env_editor; then
    plain_height=$HEIGHT
    env_page "$ENV_LISTER_PAGE"
    env_click "${ENV_LINUX_FRAMES[@]}"; pause 0.5
    env_click 239 "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 30)" left_framed &&
        wait_until "$(scaled 5)" var_is 1 && r=0
fi
step "Frames of the Linux Desktop on: the listers open in the frame of the window manager, dopus/LinuxFrames 1" \
    $r "(title bar $(top_extent "$(left_lister)"), variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2

r=1
goto_dir left "$F" && check_resize_title "$(left_lister)" frame && r=0
step "the window manager frame shows both live dimensions until release" $r

# Hold the second title-bar click. Marco maximises the window while the
# button is still down, which must keep the regular lister title.
maximize_keeps_title() (
    local target=$1 title top sample
    eval "$(window_shell "$target")"
    title=$(xd getwindowname "$target")
    top=$(top_extent "$target")
    xd mousemove $((X + WIDTH / 2)) $((Y - top / 2)) click 1 mousedown 1
    trap 'xd mouseup 1; wmctrl -i -r "$target" -b remove,maximized_vert,maximized_horz' EXIT
    pause .5
    xprop -id "$target" _NET_WM_STATE | grep -q '_NET_WM_STATE_MAXIMIZED_VERT' || return 1
    for sample in {1..5}; do
        resize_title_is "$target" "$title" || return 1
        pause .08
    done
)
r=1; maximize_keeps_title "$(left_lister)" && r=0
step "maximising by double-click keeps the directory title while the button is down" $r

# The palette stays above its editor when the blocked editor is clicked.
# Use changes the preview and Cancel leaves that colour in place.
palette_window() { xd search --onlyvisible --name '^Select Colours$' 2>/dev/null | head -n 1; }
no_palette_window() { [[ -z $(palette_window) ]]; }
open_palette() {
    env_click $((WIDTH * 3 / 4)) $((HEIGHT - 62 + ENV_DY))
    wait_until "$(scaled 10)" palette_window
}
colour_preview() {
    screen_part $((X + WIDTH * 3 / 4 - 50)) $((Y + HEIGHT / 2 - 22)) 100 44 | md5sum
}
palette_click() (
    eval "$(window_shell "$1")"
    xd mousemove $((X + $2)) $((Y + HEIGHT - $3)) click 1
)
check_palette() {
    local editor initial palette parent preview

    editor=$(env_editor)
    env_page 9 # Lister Colours
    env_click $((WIDTH / 3 + 6)) 103 # Directories
    pause 0.5
    initial=$(colour_preview)
    open_palette || return 1
    palette=$(palette_window)
    parent=$(xprop -id "$palette" WM_TRANSIENT_FOR 2>/dev/null | sed -n 's/.*# //p')
    [[ -n $parent ]] && (( parent == editor )) || return 1
    palette_click "$palette" 64 85 # saturated blue foreground
    env_click 70 79 # click the blocked editor, then Use in the palette
    pause 0.5
    palette_click "$palette" 45 16
    wait_until "$(scaled 10)" no_palette_window || return 1
    pause 0.3
    preview=$(colour_preview)
    [[ $preview != "$initial" ]] || return 1

    open_palette || return 1
    palette=$(palette_window)
    palette_click "$palette" 28 85 # a different foreground
    palette_click "$palette" 145 16
    wait_until "$(scaled 10)" no_palette_window || return 1
    pause 0.3
    [[ $(colour_preview) == "$preview" ]]
}

# The Environment editor in that frame: its top border is thinner, the
# points inside it are higher up by the difference; Cancel closes it.
r=1
if open_env_editor; then
    ENV_DY=$((plain_height - HEIGHT))
    framed "$(env_editor)" && ((ENV_DY > 0)) && r=0
    p=1; check_palette && p=0
    step "the directory colour palette stays over Environment and Use and Cancel update the preview correctly" $p
    if ! no_palette_window; then
        wmctrl -i -c "$(palette_window)"
        wait_until "$(scaled 10)" no_palette_window
    fi
    env_click 427 "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor || r=1
fi
step "the Environment editor opens in the frame of the window manager and closes with Cancel" $r \
    "(top border thinner by ${ENV_DY:-?})"

# Open Information from the popup of the ROOT disk icon.
r=1
before_info=$(windows_now)
xd mousemove 97 31; pause 0.3; xd mousedown 3
info_popup() { new_windows "$before_info" | head -n 1 | grep .; }
if wait_until "$(scaled 5)" info_popup; then
    eval "$(window_shell "$(info_popup)")"
    xd mousemove $((X + 45)) $((Y + 24)); pause 0.5
fi
xd mouseup 3
disk_info_window() { named_dialog '^Information: ROOT:$'; }
if wait_until "$(scaled 15)" disk_info_window; then
    iw=$(disk_info_window)
    framed "$iw" && r=0
    xwd -id "$iw" -silent | xwdtopnm 2>/dev/null | pnmtopng > "$TEST_WORK/disk-info.png"
    wmctrl -i -c "$iw"
    wait_until "$(scaled 10)" gone "$iw" || r=1
fi
step "the disk icon Information window opens in the frame of the window manager" $r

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

# Drag the bottom-right corner of the frame that Marco draws.
drag_frame_corner() (
    local dx=$1 dy=$2 moves=$3 right bottom rx ry i target
    eval "$(window_shell "$lw")"
    read -r right bottom <<< "$(xprop -id "$lw" _NET_FRAME_EXTENTS | awk -F '[ ,]+' '{print $(NF-2), $NF}')"
    ((right > 0 && bottom > 0)) || return 1
    rx=$((X + WIDTH + right / 2))
    ry=$((Y + HEIGHT + bottom / 2))
    target="$X $Y $((WIDTH + dx)) $((HEIGHT + dy))"
    xd mousemove "$rx" "$ry" mousedown 1
    sleep 0.25
    for ((i = 1; i <= moves; ++i)); do
        xd mousemove $((rx + dx * i / moves)) $((ry + dy * i / moves))
        sleep 0.008
    done
    xd mouseup 1
    wait_until "$(scaled 10)" resize_geometry_is "$target" && pause 1
)
resize_geometry_is() { [[ $(geometry) == "$1" ]]; }

capture_scrollbars() (
    eval "$(window_shell "$lw")"
    screen_part "$((X + WIDTH - 18))" "$Y" 18 "$HEIGHT" > "$TEST_WORK/$1-right.ppm" &&
        screen_part "$X" "$((Y + HEIGHT - 18))" "$WIDTH" 18 > "$TEST_WORK/$1-bottom.ppm"
)

# Shrinking towards this size leaves the arrows in formerly valid pixels.
# At the same size and scroll position, growing must produce the same bars.
check_resize_scrollbars() {
    local fixture=$TEST_WORK/resize i result=1
    local -a files=()
    mkdir -p "$fixture" || return 1
    for i in $(seq -w 1 1000); do
        files+=("$fixture/${i}_long_file_name_that_extends_well_beyond_the_width_of_the_lister.txt")
    done
    touch "${files[@]}" && goto_dir left "$fixture" || return 1
    xd windowactivate --sync "$lw"
    pause 1

    if drag_frame_corner 180 145 100 && drag_frame_corner -220 -185 100 &&
        capture_scrollbars smaller && drag_frame_corner -60 -60 40 &&
        drag_frame_corner 60 60 40 && capture_scrollbars larger &&
        cmp -s "$TEST_WORK/smaller-right.ppm" "$TEST_WORK/larger-right.ppm" &&
        cmp -s "$TEST_WORK/smaller-bottom.ppm" "$TEST_WORK/larger-bottom.ppm"; then
        result=0
    fi

    # Restore the geometry used by the rest of the tests.
    eval "$(window_shell "$lw")"
    drag_frame_corner "$((lwidth - WIDTH))" "$((lheight - HEIGHT))" 30 || result=1
    return "$result"
}
r=1
[[ -n $lw ]] && check_resize_scrollbars && r=0
step "dragging the frame smaller redraws both scrollbars at their new positions" $r

# A requester while the option is on: a dialog of the desktop (the GTK
# helper of the library, Library/linux_dialog.c), transient for its lister;
# closed from the window manager it cancels like the requester above
goto_dir left "$F"
bank_button 0; pause 0.5
bank_button 5
r=1; t=1; dlg=; parent=
if wait_until "$(scaled 20)" has_dialog; then
    pause 1
    dlg=$(dialog_window)
    parent=$(xprop -id "$dlg" WM_TRANSIENT_FOR 2>/dev/null | sed -n 's/.*# //p')
    [[ -n $parent && -n $lw ]] && (( parent == lw )) && t=0
    wmctrl -i -c "$dlg"
    wait_until "$(scaled 10)" no_dialog && pause 2 && [[ -f $F/keep.txt ]] && alive && r=0
fi
step "with the option on, a requester is a dialog of the desktop over its lister" $t "(transient for ${parent:-?}, lister $lw)"
step "the dialog closed from the window manager is cancelled (the file stays)" $r
has_dialog && { xd key Escape; wait_until "$(scaled 5)" no_dialog; }
bank_button 1; pause 0.5

# A second lister on the right (double click on the screen background,
# here: it would cover the editor), closed from the window manager
lister_window right > /dev/null || { xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2; }
read -r rw _ <<< "$(lister_window right)" || true
r=1; [[ -n ${rw:-} ]] && unrelated_resize "$lw" "$rw" && r=0
step "resizing a framed lister during a selection in another keeps its title" $r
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
    env_click 239 "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 30)" left_plain &&
        wait_until "$(scaled 5)" var_is 0 && r=0
fi
ENV_DY=0
step "Frames of the Linux Desktop off: the listers in the frames of Intuition, dopus/LinuxFrames 0" $r \
    "(title bar $(top_extent "$(left_lister)"), variable $(cat "$FRAMES_VAR" 2>/dev/null))"
pause 2

finish gui-frames
