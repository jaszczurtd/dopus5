#!/usr/bin/env bash
# gui-environment.sh: the environment on Linux. The Terminal page of the
# Environment editor (Settings menu) sets the terminal of the Linux
# commands: a command of its own and whether it stays open after a command,
# which Execute Command's Terminal button then uses. Information on a file
# opens the Information window of the Linux desktop. A file type cancelled
# in its editor (Settings/File Types, in GTK and, without the dialog helper,
# in the list of DOpus) leaves DOpus running. Start at login on the Startup
# page of the Environment editor in GTK: on and Save puts a copy of the
# launcher's entry (DOPUS_AUTOSTART_ENTRY) into the user's autostart
# directory, the editor opened again shows it on (off and Use then removes
# the copy, since no system directory starts the entry), and on and Cancel
# writes nothing. On the Lister Colours page of that editor a colour shows
# the colour of its pen as the lister draws it and follows the pen number;
# custom on shows the custom colour, which Use with custom off keeps.
# Fonts of the Linux Desktop (Lister Display)
# turned on and off change the font of the button bank at once and tell the
# next start (dopus/LinuxFonts). An option of the look the AROS port applies,
# turned off, stays off after LoadEnvironment (the look is applied once per
# environment, ENVF_LOOK_HARMONISED). Settings/Save
# Environment writes the environment of the run directory, which has the
# WBPattern prefs off from the first start (Program/environment.c: the
# runtime has neither the prefs file nor its editor; with the option on,
# DOpus ignored its own background pictures). Runs last: the saved
# environment is the one the next start of the run directory reads.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")

# display_options of an environment file: in its ENVR chunk (CFG_ENVR in
# Program/dopus_config.h) at offset 1128, after status_text at 1032, the
# font sizes and a pad
display_options() {
    python3 -c 'import struct, sys
d = open(sys.argv[1], "rb").read()
pos = 12
while pos + 8 <= len(d):
    cid, size = d[pos:pos + 4], struct.unpack(">I", d[pos + 4:pos + 8])[0]
    if cid == b"ENVR" and size >= 1130:
        print(struct.unpack(">H", d[pos + 8 + 1128:pos + 8 + 1130])[0])
        break
    pos += 8 + size + (size & 1)' "$1" 2>/dev/null
}
saved() { [[ $(stat -c %Y "$ENV_FILE" 2>/dev/null) != "$before" ]]; }

# A terminal of its own: records its arguments, runs what follows -e
TERM_LOG=$TEST_WORK/dopus-test-term.log
TERM_OUT=$TEST_WORK/dopus-test-term.out
rm -f "$TERM_LOG" "$TERM_OUT"
# shellcheck disable=SC2016 # $* and $@ belong to the fake terminal
printf '#!/bin/sh\nprintf "%%s\\n" "$*" >> "%s"\n[ "$1" = -e ] && shift && exec "$@" >> "%s" 2>&1\n' \
    "$TERM_LOG" "$TERM_OUT" > "$TEST_WORK/../bin/dopus-test-term"
chmod +x "$TEST_WORK/../bin/dopus-test-term"

# Settings/Environment..., the Terminal page (last in the page list):
# positions from the top left corner of the editor window
r=1
if open_env_editor; then
    for _ in 1 2 3 4 5 6 7 8 9 10; do env_click "${ENV_PAGES_DOWN[@]}"; sleep 0.2; done
    pause 1
    env_click "${ENV_LAST_PAGE[@]}"; pause 1.5
    xd mousemove $((X + 332)) $((Y + 96)) click 1; pause 0.3
    guard && xd key ctrl+x && xd type --delay 40 "dopus-test-term -e" && xd key Return
    pause 0.5
    # Keep open after a command: off
    xd mousemove $((X + 227)) $((Y + 145)) click 1; pause 0.5
    # Icon Settings (page 8, the list back at its top): Real-time icon
    # scrolling off, an option of the look the AROS port applies
    for _ in 1 2 3 4 5 6 7 8 9 10; do env_click "${ENV_PAGES_UP[@]}"; sleep 0.2; done
    pause 1
    xd mousemove $((X + 33)) $((Y + 42 + 16 * 8)) click 1; pause 1.5
    xd mousemove $((X + 244)) $((Y + 210)) click 1; pause 0.5
    # Save
    env_click 49 "$ENV_BUTTONS_Y"
    wait_until "$(scaled 20)" no_env_editor && r=0
fi
step "the Terminal page of the Environment editor takes a terminal and keep open off" $r
pause 2
term_ran() { grep -qF "via-settings" "$TERM_OUT" 2>/dev/null; }
execute_command terminal 'echo via-settings'
r=1; wait_until "$(scaled 10)" term_ran && ! grep -qF "Press Enter" "$TERM_OUT" && r=0
step "Execute Command's Terminal button runs the terminal of the settings, which does not stay open" $r \
    "($(head -n 1 "$TERM_LOG" 2>/dev/null | cut -c1-60); $(tr '\n' ' ' < "$TERM_OUT" 2>/dev/null))"

# Start at login (Library/linux_autostart_host.c). startup_page <key>:
# Settings/Environment... in GTK, the Startup page (the last one: a click on
# the first page of the list, then End), Alt+L (Start at login), then the
# key that closes the editor
AUTOSTART=$XDG_CONFIG_HOME/autostart/${DOPUS_AUTOSTART_ENTRY##*/}
gtk_env_editor() {
    local window
    window=$(env_editor) && xprop -id "$window" WM_CLASS | grep -q '"dopus-dialog"' && printf '%s\n' "$window"
}
startup_page() {
    local editor
    screen_menu 158 186 96
    wait_until "$(scaled 20)" gtk_env_editor > /dev/null || return 1
    pause 2
    editor=$(gtk_env_editor)
    wait_until "$(scaled 5)" focus_gtk_window "$editor" || return 1
    eval "$(window_shell "$editor")"
    xd mousemove $((X + 50)) $((Y + 24)) click 1; pause 0.5
    xd key End; pause 1
    xd key alt+l; pause 0.5
    xd key "$1"
    wait_until "$(scaled 20)" no_env_editor
}
rm -f "$AUTOSTART"
# DOpus writes the autostart entry after the GTK helper closes.
r=1
startup_page alt+s && wait_until "$(scaled 5)" cmp -s "$DOPUS_AUTOSTART_ENTRY" "$AUTOSTART" && r=0
step "Start at login on and Save: the launcher's entry in the user's autostart directory" $r
r=1
startup_page alt+u && wait_until "$(scaled 5)" test ! -e "$AUTOSTART" && r=0
step "the editor shows start at login on; off and Use remove the user's copy" $r
r=1
startup_page Escape && [[ ! -e $AUTOSTART ]] && r=0
alive || r=1
step "Start at login on and Cancel write nothing" $r

# The Lister Colours page of the Environment editor in GTK
# (Modules/configopus/config_environment_native.c, the pens of
# Library/linux_dialog_helper.c): with its custom switch off, a colour shows
# the colour of its pen as the lister draws it, at full strength, and follows
# the pen number; with the switch on, its custom colour (black in the default
# environment). Use with the switch off again keeps the custom colour. Points
# from the top left corner of the editor. lc_page: Settings/Environment...,
# the Lister Colours page (the fifth from the end of the page list)
FG_PEN=(308 43) FG_SWATCH=(662 43) BG_CUSTOM=(708 101) BG_SWATCH=(662 101)
lc_page() {
    local editor
    screen_menu 158 186 96
    wait_until "$(scaled 20)" gtk_env_editor > /dev/null || return 1
    pause 2
    editor=$(gtk_env_editor)
    wait_until "$(scaled 5)" focus_gtk_window "$editor" || return 1
    eval "$(window_shell "$editor")"
    xd mousemove $((X + 50)) $((Y + 24)) click 1; pause 0.5
    xd key End; pause 0.5
    for _ in 1 2 3 4; do xd key Up; pause 0.3; done
    pause 1
}
lc_click() { xd mousemove $((X + $1)) $((Y + $2)) click 1; pause 0.5; }
lc_pixel() { pixel $((X + $1)) $((Y + $2)); }
lc_scroll() {
    xd mousemove $((X + WIDTH - 45)) $((Y + HEIGHT / 2)) click --repeat 6 "$1"
    xd mousemove $((X + 40)) $((Y + 24))
    pause 3  # Let transient scrollbar indicators fade before sampling.
}
lc_scrollbar() { screen_part $((X + WIDTH - 10)) $((Y + 16)) 5 $((HEIGHT - 90)) | md5sum; }
# the background of the left lister, showing an empty drawer
C=$TEST_WORK/colours; rm -rf "$C"; mkdir -p "$C"
goto_dir left "$C"
read -r -a g <<< "$(lister_window left)"
background=$(pixel $((g[1] + 30)) $((g[2] + g[4] / 2)))
empty_headings() {
    local shot=$TEST_WORK/empty-columns.xwd region
    xwd -silent -id "${g[0]}" > "$shot" || return 1
    # Sample the text within Name, Size, Date and Access, inside their borders.
    for region in 10:37 68:30 115:34 169:43; do
        [[ $("$XWDLINES" "$shot" "${region%:*}" $((ROW1 - g[2] - 21)) "${region#*:}" 13) == 1 ]] || return 1
    done
}
wait_until "$(scaled 10)" empty_headings
step "the empty lister still shows Name, Size, Date and Access" "$?"
r=1; editor_open=1; layout=1
if lc_page; then
    editor_open=0
    track=$(lc_scrollbar)
    lc_scroll 5
    scrolled=$(lc_scrollbar)
    lc_scroll 4
    [[ $WIDTH == 900 && $HEIGHT == 700 && $track != "$scrolled" && $track == "$(lc_scrollbar)" ]] && layout=0
    fg=$(lc_pixel "${FG_SWATCH[@]}") bg=$(lc_pixel "${BG_SWATCH[@]}")
    [[ $bg == "$background" && $fg != "$background" ]] && r=0
fi
step "Environment opens at 900x700 on the 1280x800 display and its scrollbar stays visible after scrolling" "$layout"
step "Lister Colours: Files Background shows the lister's background colour, Files Foreground another" $r \
    "(lister $background, swatches ${fg:-?} ${bg:-?})"
r=1
if [[ $editor_open == 0 ]]; then
    lc_click "${FG_PEN[@]}"; xd key Down; pause 0.5
    down=$(lc_pixel "${FG_SWATCH[@]}")
    xd key Up; pause 0.5
    up=$(lc_pixel "${FG_SWATCH[@]}")
    [[ $down == "$background" && $up == "$fg" ]] && r=0
fi
step "Lister Colours: a colour follows its pen number" $r "(pen 0 ${down:-?}, pen 1 again ${up:-?})"
r=1
if [[ $editor_open == 0 ]]; then
    lc_click "${BG_CUSTOM[@]}"
    on=$(lc_pixel "${BG_SWATCH[@]}")
    lc_click "${BG_CUSTOM[@]}"
    off=$(lc_pixel "${BG_SWATCH[@]}")
    xd key alt+u
    wait_until "$(scaled 20)" no_env_editor && [[ $on == 000000 && $off == "$background" ]] && r=0
fi
step "Lister Colours: custom on shows the custom colour, off the pen's again; Use closes the editor" $r \
    "(on ${on:-?}, off ${off:-?})"
r=1
if lc_page; then
    lc_click "${BG_CUSTOM[@]}"
    again=$(lc_pixel "${BG_SWATCH[@]}")
    xd key Escape
    wait_until "$(scaled 20)" no_env_editor && [[ $again == 000000 ]] && r=0
fi
alive || r=1
step "Lister Colours: Use with custom off keeps the custom colour" $r "(${again:-?})"

# Information on a file (popup menu of the lister, third item): the
# Information window of the Linux desktop (on Linux the Workbench
# information of the runtime, WANDERER:Tools/Info, opened nothing), closed
# with Escape
I=$TEST_WORK/info; rm -rf "$I"; mkdir -p "$I"; echo text > "$I/file.txt"
goto_dir left "$I"
new_window() { new_windows "$before_info" | head -n 1; }
shown() { [[ -n $(new_window) ]]; }
info_dialog() { named_dialog '^Information: file\.txt$'; }
no_info_dialog() { [[ -z $(info_dialog) ]]; }
before_info=$(windows_now)
xd mousemove "$LIST_X" "$ROW1"; pause 0.3; xd mousedown 3
wait_until "$(scaled 5)" shown; pause 0.5
popup_window=$(new_window)
xd mousemove $((LIST_X + 52)) $((ROW1 + 38)); pause 0.8; xd mouseup 3
popup_gone() { ! windows_now | grep -qx "$popup_window"; }
wait_until "$(scaled 5)" popup_gone
r=1; wait_until "$(scaled 15)" info_dialog > /dev/null && r=0
step "Information on a file opens the Information window of the Linux desktop" $r
if [[ $r == 0 ]] && focus_gtk_window "$(info_dialog)"; then
    xd key Escape
    wait_until "$(scaled 10)" no_info_dialog
fi

# Open and cancel a file type twice through the GTK editor.
ft_list() { gtk_window_named 'File Types'; }
ft_editor() { gtk_window_named 'Edit File Type'; }
no_ft_list() { [[ -z $(ft_list) ]]; }
no_ft_editor() { [[ -z $(ft_editor) ]]; }
edit_filetype() {
    local window
    window=$(ft_list)
    [[ -n $window ]] && wait_until "$(scaled 5)" focus_gtk_window "$window" && xd key alt+e || return 1
    wait_until "$(scaled 20)" ft_editor >/dev/null || return 1
    window=$(ft_editor)
    [[ -n $window ]] && wait_until "$(scaled 5)" focus_gtk_window "$window" && xd key Escape || return 1
    wait_until "$(scaled 20)" no_ft_editor && alive && wait_until "$(scaled 10)" ft_list >/dev/null
}
screen_menu 158 186 114
r=1
if wait_until "$(scaled 20)" ft_list >/dev/null; then
    edit_filetype && edit_filetype && r=0
fi
step "Settings/File Types: a file type cancelled in its GTK editor twice leaves DOpus running" $r
if [[ -n $(ft_list) ]]; then
    wait_until "$(scaled 5)" focus_gtk_window "$(ft_list)"
    xd key Escape
    wait_until "$(scaled 10)" no_ft_list
fi

# Without the dialog helper, Settings/File Types opens the list of DOpus: a
# file type opened in its editor and cancelled, twice. The editor says
# goodbye with the node of its file type (IPC_Goodbye); with the flags of that
# call 32 bits wide the list wrote through a pointer cut to its low half and
# DOpus died. The same file type opens again afterwards: the list cleared its
# editor. Positions from the window corners
# the directory resolved, not the helper: in the run directory of a system
# installation (run-dopus) the helper is a link into the installation
HELPER=$(realpath -m "$TEST_WORK/../run/DOpus5")/dopus-dialog
classic_ft_list() { axrt_window_named 'File Types'; }
classic_ft_editor() { axrt_window_named 'All, Directories'; }
no_classic_ft_list() { [[ -z $(classic_ft_list) ]]; }
no_classic_ft_editor() { [[ -z $(classic_ft_editor) ]]; }
edit_classic_filetype() {
    eval "$(window_shell "$(classic_ft_list)")"
    xd mousemove $((X + 46)) $((Y + 58)) click 1; pause 0.5
    xd mousemove $((X + WIDTH - 40)) $((Y + 89)) click 1
    wait_until "$(scaled 20)" classic_ft_editor > /dev/null || return 1
    pause 2
    eval "$(window_shell "$(classic_ft_editor)")"
    xd mousemove $((X + WIDTH - 39)) $((Y + HEIGHT - 19)) click 1
    wait_until "$(scaled 20)" no_classic_ft_editor && pause 2 && alive &&
        wait_until "$(scaled 10)" classic_ft_list > /dev/null
}
r=1
if [[ -x $HELPER ]] && mv "$HELPER" "$HELPER.off"; then
    screen_menu 158 186 114
    if wait_until "$(scaled 20)" classic_ft_list > /dev/null; then
        pause 2
        edit_classic_filetype && edit_classic_filetype && r=0
    fi
    mv "$HELPER.off" "$HELPER"
fi
step "without the dialog helper, a file type cancelled twice in the list of DOpus leaves DOpus running" $r
if [[ -n $(classic_ft_list) ]]; then
    eval "$(window_shell "$(classic_ft_list)")"
    xd mousemove $((X + WIDTH - 40)) $((Y + HEIGHT - 37)) click 1
    wait_until "$(scaled 10)" no_classic_ft_list
fi

# Fonts of the Linux Desktop on the Lister Display page (page 11 of the list
# at its top), then Use: the button bank takes the font of the screen, which
# run-dopus makes the font of the desktop (here the runtime's own), and DOpus
# tells the next start through dopus/LinuxFonts; off again, the fonts of the
# environment come back. The run directory has the option off (run-tests.sh)
FONTS_VAR=$(realpath -m "$TEST_WORK/../run/USERSYS/Prefs/Env-Archive/dopus/LinuxFonts")
bank_height() { local g; read -r -a g <<< "$(named_window '^Vertical$')"; echo "${g[4]:-0}"; }
var_is() { [[ $(cat "$FONTS_VAR" 2>/dev/null) == "$1" ]]; }
linux_fonts_option() { env_option "$ENV_LISTER_PAGE" "${ENV_LINUX_FONTS[@]}"; }
h0=$(bank_height)
taller() { (($(bank_height) * 10 >= h0 * 13)); }
r=1; linux_fonts_option && wait_until "$(scaled 20)" taller && wait_until "$(scaled 5)" var_is 1 && r=0
step "Fonts of the Linux Desktop on: the button bank in the font of the screen, dopus/LinuxFonts 1" $r \
    "(bank $h0 -> $(bank_height) pixels, variable $(cat "$FONTS_VAR" 2>/dev/null))"
back() { [[ $(bank_height) == "$h0" ]]; }
r=1; linux_fonts_option && wait_until "$(scaled 20)" back && wait_until "$(scaled 5)" var_is 0 && r=0
step "Fonts of the Linux Desktop off again: the button bank as before, dopus/LinuxFonts 0" $r \
    "(bank $(bank_height) pixels, variable $(cat "$FONTS_VAR" 2>/dev/null))"

# The saved environment again (LoadEnvironment): the AROS port applies its
# look once, so Real-time icon scrolling stays off
dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
wait_screen "$(scaled 30)" 2

before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
sleep 1.1
# Settings menu at x 158, Save Environment at y 297
screen_menu 158 196 265
r=1; wait_until "$(scaled 20)" saved && r=0
pause 1
step "Settings/Save Environment writes the environment" $r
opts=$(display_options "$ENV_FILE")
r=1; [[ -n $opts ]] && (((opts & (1 << 8)) == 0)) && r=0
step "the saved environment has the WBPattern prefs off" $r "(display_options ${opts:-?})"
r=1; [[ -n $opts ]] && (((opts & (1 << 10)) == 0)) && r=0
step "Real-time icon scrolling turned off stays off after loading the environment again" $r "(display_options ${opts:-?})"

finish gui-environment
