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
# DOpus ignored its own background pictures). The Environment editor has no
# fields AxRT leaves without effect (Maximum Filename Length, Cache icon
# images, the drives hidden without a disk, the priorities of the listers);
# Use on Icon Settings in the classic editor keeps Cache icon images as
# they are. The font of the listers is one font field in GTK: another size
# makes a font, which Save writes. The listers keep the highest priority
# whatever the Environment says (where AxRT maps priorities to nice
# values). Runs last: the saved environment is the one the next start of
# the run directory reads.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")

# envr <file> <offset> <length> [<hex>]: bytes of the ENVR chunk of an
# environment file (CFG_ENVR in Program/dopus_config.h) in hex, written
# first when given
envr() {
    python3 -c 'import struct, sys
path, at, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
d = bytearray(open(path, "rb").read())
pos = 12
while pos + 8 <= len(d):
    cid, size = bytes(d[pos:pos + 4]), struct.unpack(">I", d[pos + 4:pos + 8])[0]
    if cid == b"ENVR" and size >= at + n:
        at += pos + 8
        if len(sys.argv) > 4:
            d[at:at + n] = bytes.fromhex(sys.argv[4])
            open(path, "wb").write(d)
        print(d[at:at + n].hex())
        break
    pos += 8 + size + (size & 1)' "$@" 2>/dev/null
}
# display_options of an environment file: offset 1128 of ENVR, after
# status_text at 1032, the font sizes and a pad
display_options() {
    local hex
    hex=$(envr "$1" 1128 2) && [[ -n $hex ]] && echo $((16#$hex))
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
    # scrolling off, an option of the look the AROS port applies (the
    # seventh row of 16 pixels: AxRT has no Cache icon images above it)
    for _ in 1 2 3 4 5 6 7 8 9 10; do env_click "${ENV_PAGES_UP[@]}"; sleep 0.2; done
    pause 1
    xd mousemove $((X + 33)) $((Y + 42 + 16 * 8)) click 1; pause 1.5
    xd mousemove $((X + 244)) $((Y + 194)) click 1; pause 0.5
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

# The Environment editor in GTK has no Maximum Filename Length (every load
# makes it 256), no Cache icon images (icon.library 44 of AxRT draws the
# icons) and no list of the drives hidden while no disk is in them (the
# desktop shows no DOS devices): the request DOpus sends to the dialog
# helper, which a wrapper of the helper copies to a file, names the drives
# hidden on the desktop, but none of those. The helper keeps its process
# (exec) and gets the request through tee
HELPER=$(realpath -m "$TEST_WORK/../run/DOpus5")/dopus-dialog
REQUEST=$TEST_WORK/environment-request.txt
r=1
if [[ -x $HELPER ]] && mv "$HELPER" "$HELPER.real"; then
    printf '#!/bin/bash\nexec "%s.real" "$@" < <(exec tee "%s")\n' "$HELPER" "$REQUEST" > "$HELPER"
    chmod +x "$HELPER"
    screen_menu 158 186 96
    if wait_until "$(scaled 20)" gtk_env_editor > /dev/null; then
        pause 2
        wait_until "$(scaled 5)" focus_gtk_window "$(gtk_env_editor)" && xd key Escape
        wait_until "$(scaled 20)" no_env_editor && grep -q '^label Hide ' "$REQUEST" &&
            ! grep -Eq '^label (M_aximum Filename Length|Cache icon images|Hide when there is no recognised disk)' \
                "$REQUEST" && r=0
    fi
    mv "$HELPER.real" "$HELPER"
fi
alive || r=1
step "Environment in GTK: no Maximum Filename Length, Cache icon images or drives hidden without a disk" $r \
    "($(grep -c '^label' "$REQUEST" 2>/dev/null) fields)"
# field_of <label>: the lines of a field of that request after its label
field_of() { awk -v l="label $1" '$0 == l { on = 1; next } on { print } on && /^field / { exit }' "$REQUEST"; }
# The font of the listers is one font field (12), off while the fonts of
# the Linux desktop (the first field) are on, and no field of its size
r=1
[[ $(field_of _Font: | sed -n '1p;$p' | cut -d' ' -f1-2 | tr '\n' ' ') == 'require-toggle -1 field 12 ' ]] &&
    ! grep -q '^label Font si_ze' "$REQUEST" && r=0
step "Environment in GTK: the font of the listers is one font field, off with the fonts of the Linux desktop" $r \
    "($(field_of _Font: | tr '\n' ' '))"
# The Priority page: the listers always have the highest priority
# (LISTER_PRI_LINUX, 19), so no fields of theirs, and the main process at
# most one below
r=1
field_of '_Main priority' | grep -q '^field 2 -128 18 ' &&
    ! grep -Eq '^label (_Listers|Lister priority when busy)$' "$REQUEST" && r=0
step "Environment in GTK: no priority of the listers, the main priority at most 18" $r \
    "($(field_of '_Main priority' | tr '\n' ' '))"
# Hide Padlock and Window Zooms to Title Bar, which only the frames of DOpus
# have: off while Frames of the Linux Desktop is on, and the label says why
frames=$(awk '/^field / { n++ } $0 == "label F_rames of the Linux Desktop" { print n + 1; exit }' "$REQUEST")
r=1
if [[ -n $frames ]] &&
    field_of '_Hide Padlock In Lister Title (DOpus frames only)' | grep -qx "require-toggle -$frames" &&
    field_of 'Window _Zooms to Title Bar (DOpus frames only)' | grep -qx "require-toggle -$frames"; then
    r=0
fi
step "Environment in GTK: Hide Padlock and Window Zooms to Title Bar off with the frames of the desktop" $r \
    "(frames field ${frames:-?}: $(grep -A1 -E '^label .*(Padlock|Zooms)' "$REQUEST" | tr '\n' ' '))"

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
# the directory resolved, not the helper (HELPER above): in the run
# directory of a system installation (run-dopus) the helper is a link into
# the installation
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

# The Icon Settings page of the classic editor on AxRT has no Cache icon
# images: the environment loaded with the cache off (DESKTOPF_NO_CACHE, bit
# 1 of desktop_flags, offset 2134 of ENVR) keeps it off after Use on that
# page, DOpus asks for no restart, and Settings/Save Environment writes the
# flag back. no_cache <file> [on|off]: the flag in the file, changed first
no_cache() {
    local hex flags
    hex=$(envr "$1" 2134 4) && [[ -n $hex ]] || return 1
    flags=$((16#$hex))
    if [[ -n $2 ]]; then
        if [[ $2 == on ]]; then flags=$((flags | 2)); else flags=$((flags & ~2)); fi
        envr "$1" 2134 4 "$(printf %08x "$flags")" > /dev/null || return 1
    fi
    echo $((flags >> 1 & 1))
}
r=1; restart=
if [[ $(no_cache "$ENV_FILE" on) == 1 ]]; then
    dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
    wait_screen "$(scaled 30)" 2
    if open_env_editor; then
        env_page 8
        env_click 239 "$ENV_BUTTONS_Y"
        if wait_until "$(scaled 20)" no_env_editor; then
            pause 3
            restart=$(dialog_window)
            before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
            sleep 1.1
            [[ -z $restart ]] && screen_menu 158 196 265 && wait_until "$(scaled 20)" saved &&
                [[ $(no_cache "$ENV_FILE") == 1 ]] && r=0
        fi
    fi
fi
if [[ -n $restart ]] && focus_gtk_window "$restart"; then
    xd key Return
    pause 1
fi
no_cache "$ENV_FILE" off > /dev/null
alive || r=1
step "classic editor: Use on Icon Settings keeps Cache icon images off and asks for no restart" $r \
    "(restart requester: ${restart:-none})"

# Two steps on a changed environment file, which comes back afterwards
cp "$ENV_FILE" "$TEST_WORK/environment-saved"
restore_environment() {
    cp "$TEST_WORK/environment-saved" "$ENV_FILE"
    dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
    wait_screen "$(scaled 30)" 2
}

# The font of the listers in GTK, with the fonts of the Linux desktop off:
# the font field (Alt+F on Lister Display, the first page) starts at the
# font of the desktop, which the chooser lists; another size makes an
# outline font of AxRT in FONTS: (USERSYS/Fonts of the run directory), and
# Save writes its name and size into the environment (font_name[1] at
# offset 392 of ENVR, font_size[1] at 1113). The editor has no Cache icon
# images: that Save keeps the flag as the file had it (on, no_cache above).
# lister_font <file>: that font as "<name>/<size>"
FONT_DIR=$(realpath -m "$TEST_WORK/../run/USERSYS/Fonts")
lister_font() {
    local name size
    name=$(envr "$1" 392 80) && size=$(envr "$1" 1113 1) && [[ -n $size ]] || return 1
    printf '%s/%d\n' "$(perl -e 'print pack("H*", $ARGV[0]) =~ s/\0.*//sr' "$name")" "$((16#$size))"
}
font_dialog() {
    local window
    window=$(xd search --onlyvisible --name '^_?Font:?$' 2>/dev/null | head -n 1)
    [[ -n $window ]] && printf '%s\n' "$window"
}
no_font_dialog() { [[ -z $(font_dialog) ]]; }
r=1 font= cache=
hex=$(printf %s 'Linux Desktop.font' | od -An -v -tx1 | tr -d ' \n')
if envr "$ENV_FILE" 392 80 "$hex$(printf '%0*d' $((160 - ${#hex})) 0)" > /dev/null &&
    envr "$ENV_FILE" 1113 1 0d > /dev/null && [[ $(no_cache "$ENV_FILE" on) == 1 ]]; then
    dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
    wait_screen "$(scaled 30)" 2
    screen_menu 158 186 96
    if wait_until "$(scaled 20)" gtk_env_editor > /dev/null; then
        pause 2
        editor=$(gtk_env_editor)
        if focus_gtk_window "$editor"; then
            eval "$(window_shell "$editor")"
            xd key alt+f; pause 1
            [[ -n $(font_dialog) ]] || xd key space
            if wait_until 5 font_dialog > /dev/null && focus_gtk_window "$(font_dialog)"; then
                # The size after the search, the list, the preview and the slider
                xd key Tab Tab Tab Tab; pause 0.3
                xd key ctrl+a; xd type 20; xd key Tab; pause 0.3
                xd key alt+s
                wait_until 5 no_font_dialog
            fi
            before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
            sleep 1.1
            focus_gtk_window "$editor" && xd key alt+s
            wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 20)" saved && cache=$(no_cache "$ENV_FILE")
            font=$(lister_font "$ENV_FILE")
            name=${font%/*}
            [[ $font =~ ^[^/]+\.font/[0-9]+$ && $font != 'Linux Desktop.font/13' &&
                $(od -An -tx1 -N4 "$FONT_DIR/$name" 2>/dev/null | tr -d ' \n') == 0f030000 &&
                -s $FONT_DIR/${name%.font}.otag ]] && r=0
        fi
    fi
fi
if [[ -n $(gtk_env_editor) ]] && focus_gtk_window "$(gtk_env_editor)"; then
    xd key Escape
    wait_until "$(scaled 20)" no_env_editor
fi
restore_environment
alive || r=1
step "Environment in GTK: another size in the font field of the listers makes a font and Save writes it" $r \
    "(${font:-no font})"
r=1; [[ $cache == 1 ]] && r=0
step "Environment in GTK: Save keeps Cache icon images, which the editor does not show, as the file had it" $r \
    "(cache off in the file after Save: ${cache:-not saved})"

# The search field of the editor in GTK (under the list of pages, Ctrl+F):
# "keep open" leaves the page with Keep open after a command, so its key
# (Alt+K, which a hidden page does not take) turns it over, and Save
# writes it (ENVF_TERMINAL_CLOSE, bit 30 of env_flags at offset 2110)
r=1 flags=$(envr "$ENV_FILE" 2110 4) saved_flags=
screen_menu 158 186 96
if [[ -n $flags ]] && wait_until "$(scaled 20)" gtk_env_editor > /dev/null; then
    pause 2
    if focus_gtk_window "$(gtk_env_editor)"; then
        xd key ctrl+f; pause 0.3
        xd type 'keep open'; pause 1
        xd key alt+k; pause 0.5
        before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
        sleep 1.1
        xd key alt+s
        wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 20)" saved &&
            saved_flags=$(envr "$ENV_FILE" 2110 4)
        [[ -n $saved_flags ]] && (((16#$flags ^ 16#$saved_flags) == 1 << 30)) && r=0
    fi
fi
if [[ -n $(gtk_env_editor) ]] && focus_gtk_window "$(gtk_env_editor)"; then
    xd key Escape Escape
    wait_until "$(scaled 20)" no_env_editor
fi
restore_environment
alive || r=1
step "Environment in GTK: the search finds Keep open after a command on its page" $r \
    "(env_flags $flags -> ${saved_flags:-not saved})"

# The listers have the highest priority (LISTER_PRI_LINUX), whatever the
# Environment says: with priorities below 0 for the main process (-3) and
# the listers (-5, busy -7; settings.pri_main at offset 3288 of ENVR,
# pri_lister at 3290), AxRT makes a thread (the main process) 3 nicer and
# leaves the threads of the listers (dopus_lister) as they started. AxRT
# maps priorities below 0 to nice values only when RLIMIT_NICE lets a
# thread come back (exec_hostpri.c of AxRT), which a user of Mint or Debian
# does not have by default; then the step is skipped
base=$(nice)
limit=$(awk '/^Max nice priority/ { print $4 }' "/proc/$DOPUS_PID/limits" 2>/dev/null)
thread_nices() { ps -L -o ni=,comm= -p "$DOPUS_PID" | awk -v t="$1" '$2 == t { print $1 }'; }
listers=$(thread_nices dopus_lister | wc -l)
if [[ $limit != unlimited ]] && ((${limit:-0} < 20 - base)); then
    echo "SKIP the listers at the highest priority: RLIMIT_NICE ${limit:-?}, AxRT keeps nice values as they are"
elif ((listers == 0)); then
    echo "SKIP the listers at the highest priority: no lister open"
else
    r=1
    if envr "$ENV_FILE" 3288 4 fd00fbf9 > /dev/null; then
        dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
        wait_screen "$(scaled 30)" 2
        nicer() { ps -L -o ni= -p "$DOPUS_PID" | grep -qx " *$((base + 3))"; }
        wait_until "$(scaled 10)" nicer && [[ -z $(thread_nices dopus_lister | grep -vx " *$base") ]] && r=0
    fi
    details="(nice of the listers: $(thread_nices dopus_lister | tr -s ' \n' ' '))"
    restore_environment
    alive || r=1
    step "the listers keep the highest priority with priorities below 0 in the Environment" $r "$details"
fi

finish gui-environment
