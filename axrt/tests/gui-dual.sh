#!/usr/bin/env bash
# gui-dual.sh: runs last (it closes the listers of the other tests). Without
# a lister, Lister/Dual Lister of the menu of the screen opens a new dual
# lister; both its panels show the device list, the right one from the start
# without a directory of its own (Program/lister_dual.c gives an empty panel
# the device list of the other). A path typed into that panel opens the
# directory; DOpus once dereferenced the missing directory to return to
# (check_special_buffer()) and died. The menu of the right button over the
# path field of a panel copies the Linux path of that panel's drawer.
# Menu items and separators are about 16 pixels high, from y 52.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/dual-panel

rm -rf "$M"; mkdir -p "$M/files-only"; echo x > "$M/files-only/a.txt"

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

# Repaint one folder by selecting it after a panel with only files was active.
folder_centre() {
    xwd -id "$dual" -silent > "$TEST_WORK/dual.xwd" &&
        python3 "$THEME_PY" count "$TEST_WORK/dual.xwd" |
        awk '$1 == "folder" && $2 > 0 { print $3, $4 }'
}
files_shown() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *files-only ]]; }
if (( r == 0 )); then
    r=1
    xd mousemove $((X + WIDTH / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "$(aros_path "$M/files-only")"; xd key Return
        if wait_until "$(scaled 10)" files_shown && wait_screen "$(scaled 10)" 1 &&
            read -r fx fy < <(folder_centre); then
            xd mousemove --window "$dual" "$fx" "$fy" click 1
            wait_until "$(scaled 10)" shows && wait_screen "$(scaled 10)" 1 &&
                [[ $(folder_centre) == "$fx $fy" ]] && r=0
        fi
    fi
fi
step "selecting a folder in the other panel keeps its name icon" $r

clipboard() { timeout 3 "$CLIPBOARD_PEER" read; }
clip_is() { [[ $(clipboard) == "$1" ]]; }
if (( r == 0 )); then
    r=1
    path_menu $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) 3 && wait_until "$(scaled 12)" clip_is "$M" &&
        path_menu $((X + WIDTH / 4)) $((Y + HEIGHT - 35)) 3 &&
        wait_until "$(scaled 12)" clip_is "$M/files-only" && r=0
    step "Copy Path of the path field menu of each panel copies its drawer" $r "($(clipboard))"
else
    echo "SKIP Copy Path of the panels: the panels do not show their drawers"
fi

finish gui-dual
