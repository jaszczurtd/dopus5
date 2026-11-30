#!/usr/bin/env bash
# gui-dual.sh: runs last (it closes the listers of the other tests). Without
# a lister, Lister/Dual Lister of the menu of the screen opens a new dual
# lister; both its panels show the device list, the right one from the start
# without a directory of its own (Program/lister_dual.c gives an empty panel
# the device list of the other). A path typed into that panel opens the
# directory; DOpus once dereferenced the missing directory to return to
# (check_special_buffer()) and died.
# Menu items and separators are about 16 pixels high, from y 52.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/dual-panel

rm -rf "$M"; mkdir -p "$M"; echo x > "$M/a.txt"

# Lister/Close All, then Lister/Dual Lister
screen_menu 70 80 116
gone_all() { [[ -z $(lister_window left) && -z $(lister_window right) ]]; }
wait_until "$(scaled 20)" gone_all
before=$(windows_now)
screen_menu 70 80 196
opened() { [[ -n $(new_windows "$before") ]]; }
r=1
if wait_until "$(scaled 20)" opened; then
    pause 3
    dual=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$dual")"
    # the path field of the right panel, at the bottom of its half
    xd mousemove $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "$(aros_path "$M")"; xd key Return
        pause 3
        shows() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *dual-panel ]]; }
        alive && wait_until "$(scaled 10)" shows && r=0
    fi
fi
step "a path typed into the right panel of a new dual lister on the device list" $r

finish gui-dual
