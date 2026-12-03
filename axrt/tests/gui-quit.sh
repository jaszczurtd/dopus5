#!/usr/bin/env bash
# Leave the file choosers of the Environment editor, Copy and the
# button bank open, and the path field of the lister in an edit, for the
# SIGTERM run-tests.sh sends next.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

chooser_windows() { xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null | sort; }
new_chooser() { comm -13 <(printf '%s\n' "$1") <(chooser_windows) | head -n 1; }
opened() { [[ -n $(new_chooser "$1") ]]; }
# Keep the chooser open while exposing the lister, the screen menus and the
# background where right_lister opens a second lister.
move_chooser() { xd windowmove "$(new_chooser "$1")" 980 640; }
settings_menu() { # settings_menu <x> <y> [<x> <y>]: an item, or one of a submenu
    screen_menu 158
    xd mousemove "$1" "$2"; sleep 0.5
    [[ -n ${3:-} ]] && { xd mousemove 300 "$2"; sleep 0.5; xd mousemove "$3" "$4"; sleep 0.5; }
    xd mouseup 3
}

# Prepare the source before a chooser can cover the lister.
Q=$TEST_WORK/quit; rm -rf "$Q"; mkdir -p "$Q"; echo a > "$Q/a.txt"
source_ready=1
if goto_dir left "$Q"; then
    click_row "$ROW1"
    source_ready=0
fi

# Settings/Environment..., the Backgrounds page (first in the list, scrolled
# to its top), the file button of the Desktop picture
settings_menu 186 96
r=1
if wait_until "$(scaled 20)" env_editor; then
    pause 2
    if select_classic_env_editor; then
        eval "$(window_shell "$(env_editor)")"
        for _ in 1 2 3 4 5 6 7 8 9 10; do env_click "${ENV_PAGES_UP[@]}"; sleep 0.2; done
        xd mousemove $((X + 33)) $((Y + 42)) click 1; pause 1.5
        before=$(chooser_windows)
        xd mousemove $((X + 222)) $((Y + 73)) click 1
        wait_until "$(scaled 20)" opened "$before" && move_chooser "$before" && r=0
    fi
fi
step "the file requester of the Environment editor is open" $r
pause 1

# Copy of a file without a destination lister: the function asks for one
r=1
if [[ $source_ready == 0 ]]; then
    before=$(chooser_windows)
    click "$BUTTON_COPY"
    wait_until "$(scaled 20)" opened "$before" && move_chooser "$before" && r=0
fi
step "Copy without a destination asks for one in a requester" $r
pause 1

# Settings/Buttons/Load...: a new bank whose process asks for the file
before=$(chooser_windows)
settings_menu 186 204 340 265
r=1; wait_until "$(scaled 20)" opened "$before" && move_chooser "$before" && r=0
step "the file requester of Settings/Buttons/Load... is open" $r
pause 2

# A lister whose path field is being edited (clicked, a key typed, no Return)
# still takes the quit: while a gadget of its window was held down it took no
# commands at all, and the path field stayed held down until another click.
# A second lister: the first one waits for the Copy above and takes no clicks
r=1
read -r -a g <<< "$(right_lister && lister_window right)" || true
if [[ ${#g[@]} == 5 ]]; then
    xd mousemove $((g[1] + 196)) $((g[2] + g[4] - 35)) click 1; pause 0.5
    xd key shift+Right x; pause 0.5
    r=0
fi
step "the path field of the lister is being edited" $r
finish gui-quit
