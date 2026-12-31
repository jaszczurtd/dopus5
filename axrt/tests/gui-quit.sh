#!/usr/bin/env bash
# Leave the file choosers of the Environment editor, Copy and the
# button bank open, and the path field of the lister in an edit, for the
# SIGTERM run-tests.sh sends next. An ARexx command that nobody took comes
# before them.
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

# A file of DOpus5:System/CopyTo with the script bit (t on Linux) is an ARexx
# script. No RexxMast runs here to take the command, and DOpus must not wait
# for its answer when it quits
send_to_script() {
    local targets=$RUN_DIR/DOpus5/System/CopyTo sent
    mkdir -p "$targets" && echo '/* never runs */' > "$targets/send" && chmod +t "$targets/send" || return 1
    copy_to_by_menu; sent=$?
    pause 1
    rm -r "$targets"
    return "$sent"
}

# Prepare the source before a chooser can cover the lister.
Q=$TEST_WORK/quit; rm -rf "$Q"; mkdir -p "$Q"; echo a > "$Q/a.txt"
source_ready=1
if goto_dir left "$Q"; then
    # the title comes before the files: a lister that still reads them, or
    # runs the command, takes no click
    wait_screen "$(scaled 20)" 1
    send_to_script; step "Copy in the menu of a file sends it to an ARexx script" $? "($copy_items items)"
    wait_screen "$(scaled 20)" 1
    click_row "$ROW1"
    source_ready=0
fi

# Settings/Environment..., moved aside like the choosers (off the point
# where right_lister opens a lister), and Browse... of the desktop picture
# (Backgrounds, the second tab of Desktop: Alt+D, then Tab to the button):
# the chooser of GTK over the editor
r=1
if gtk_env_page 3 1; then
    xd windowmove "$(gtk_env_editor)" 980 640; pause 1
    before=$(chooser_windows)
    xd key alt+d Tab Return
    wait_until "$(scaled 20)" opened "$before" && move_chooser "$before" && r=0
fi
step "the file chooser of the Environment editor is open" $r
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
