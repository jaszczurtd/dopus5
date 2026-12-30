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
# Fonts of the Linux Desktop (Fonts and Frames) turned on and off change
# the font of the button bank at once and tell the next start
# (dopus/LinuxFonts). An option of the look the AROS port applies,
# turned off, stays off after LoadEnvironment (the look is applied once per
# environment, ENVF_LOOK_HARMONISED). The environments of the package have
# colours of their own (axrt/envcolours.py), which that look leaves; the
# environment of an earlier package, never saved, and the old factory
# environment of AROS get its colours as before. Settings/Save
# Environment writes the environment of the run directory, which has the
# WBPattern prefs off from the first start (Program/environment.c: the
# runtime has neither the prefs file nor its editor; with the option on,
# DOpus ignored its own background pictures). The Environment editor has no
# fields AxRT leaves without effect (Maximum Filename Length, Cache icon
# images, the drives hidden without a disk, the priorities of the listers)
# and no Other pages (the classic editor is gone); Use keeps Cache icon
# images as they are. The font of the listers is one font field in GTK:
# another size makes a font, which Save writes. Set... of Default Format
# opens the List Format editor, whose Use and then Save change the default
# format; the code menu of Status Text puts a code at the cursor; Test
# beside a sound plays its file at its volume. The listers keep the highest
# priority whatever the Environment says (where AxRT maps priorities to nice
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
# A NUL-terminated field from the hexadecimal ENVR data.
envr_string() {
    local hex
    hex=$(envr "$@") && [[ -n $hex ]] || return 1
    perl -e 'print pack("H*", $ARGV[0]) =~ s/\0.*//sr' "$hex"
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

# Settings/Environment..., the Terminal tab (the first of Programs): Keep
# open after a command off (Alt+K), the command in the field above it
# (Shift+Tab from that check box: Alt+C is the key of Cancel)
r=1
if gtk_env_page 6 0; then
    xd key alt+k; pause 0.5
    xd key shift+Tab; pause 0.3
    xd key ctrl+a; xd type --delay 40 "dopus-test-term -e"; pause 0.5
    # Real-time icon scrolling (Icon Settings) off, an option of the look
    # the AROS port applies: it has no key, the search shows its row
    gtk_env_find real-time
    gtk_env_first_row
    xd key alt+s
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
# Settings/Environment... in GTK, the Startup tab (the first of Session, the
# third group from the end of the list: a click on the first group, then
# End, Up and Up), Alt+L (Start at login), then the key that closes the
# editor
AUTOSTART=$XDG_CONFIG_HOME/autostart/${DOPUS_AUTOSTART_ENTRY##*/}
startup_page() { gtk_env_keys End Up Up alt+l "$1"; }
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
# hidden on the desktop, but none of those.
# capture_request <file>: the request of the editor opened from the Settings
# menu and closed with Escape. The helper keeps its process (exec) and gets
# the request through tee
HELPER=$(realpath -m "$TEST_WORK/../run/DOpus5")/dopus-dialog
REQUEST=$TEST_WORK/environment-request.txt
capture_request() {
    local r=1
    [[ -x $HELPER ]] && mv "$HELPER" "$HELPER.real" || return 1
    printf '#!/bin/bash\nexec "%s.real" "$@" < <(exec tee "%s")\n' "$HELPER" "$1" > "$HELPER"
    chmod +x "$HELPER"
    screen_menu 158 186 96
    if wait_until "$(scaled 20)" gtk_env_editor > /dev/null; then
        pause 2
        wait_until "$(scaled 5)" focus_gtk_window "$(gtk_env_editor)" && xd key Escape
        wait_until "$(scaled 20)" no_env_editor && r=0
    fi
    mv "$HELPER.real" "$HELPER"
    return $r
}
r=1
capture_request "$REQUEST" && grep -q '^label Hide ' "$REQUEST" &&
    ! grep -Eq '^label (M_aximum Filename Length|Cache icon images|Hide when there is no recognised disk)' \
        "$REQUEST" && r=0
alive || r=1
step "Environment in GTK: no Maximum Filename Length, Cache icon images or drives hidden without a disk" $r \
    "($(grep -c '^label' "$REQUEST" 2>/dev/null) fields)"
# field_of <label> [<request>]: the lines of a field of that request (or of
# the first one) after its label
field_of() {
    awk -v l="label $1" '$0 == l { on = 1; next } on { print } on && /^field / { exit }' "${2:-$REQUEST}"
}
# hex_of <text>: the text as the request has a path (hex of its bytes)
hex_of() { printf '%s' "$1" | od -An -v -tx1 | tr -d ' \n'; }
# The classic editor is gone: Save, Use and Cancel only. Status Text and
# Clock Format have a menu of their codes (DIALOG_TEXT_CODES, 8192 in the
# options of the field; the choices "<code>\t<what it shows>" as paths)
r=1
[[ $(grep '^button ' "$REQUEST" | tr '\n' '|') == 'button _Save|button _Use|button _Cancel|' ]] &&
    field_of 'S_tatus Text:' | grep -qx "path-choice $(hex_of $'%bs\tSelected byte count')" &&
    field_of 'S_tatus Text:' | awk '/^field / { exit !(int($6 / 8192) % 2) }' &&
    field_of '_Clock Format...' | grep -qx "path-choice $(hex_of $'%H\t24-hour with leading 0')" && r=0
step "Environment in GTK: no Other pages; Status Text and Clock Format have their codes" $r \
    "($(grep '^button ' "$REQUEST" | tr '\n' ' ')$(field_of 'S_tatus Text:' | grep -c '^path-choice') status codes)"
# Set... of Default Format (a button field, 15) on Lister Default, and a
# Test button beside the volume of each sound, which sends the file and the
# volume of its sound (action-fields: the two fields before it, numbered
# from 1)
r=1 sound=$(awk '/^page / { on = $0 == "page Sound Events" } on && /^label .* - Test$/ { print substr($0, 7, length($0) - 13); exit }' "$REQUEST")
tests=$(awk '/^label .* - Test$/ { n++ } END { print n + 0 }' "$REQUEST")
volumes=$(awk '/^label .* - Volume$/ { n++ } END { print n + 0 }' "$REQUEST")
file_index=$(awk -v l="label $sound" '/^page / { on = $0 == "page Sound Events" } /^field / { n++ }
    on && $0 == l { print n; exit }' "$REQUEST")
if [[ -n $sound && -n $file_index ]] && ((tests > 0 && tests == volumes)) &&
    field_of "$sound - Test" | grep -qx "action-fields $((file_index + 1)) $((file_index + 2))" &&
    field_of "$sound - Test" | grep -q '^field 15 ' &&
    field_of 'Default Format:' | grep -qx "value $(hex_of 'Se_t...')" &&
    field_of 'Default Format:' | grep -q '^field 15 '; then
    r=0
fi
step "Environment in GTK: Set... of Default Format, and Test beside each sound with its file and volume" $r \
    "(first sound ${sound:-none}: $(field_of "$sound - Test" | grep '^action-fields' | tr '\n' ' ')file field ${file_index:-?}; $tests Test buttons)"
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
# have: off unless Look of listers is Amiga, its first choice, and the label
# says why
frames=$(awk '/^field / { n++ } $0 == "label Loo_k of listers" { print n + 1; exit }' "$REQUEST")
r=1
if [[ -n $frames ]] &&
    field_of '_Hide Padlock In Lister Title (DOpus frames only)' | grep -qx "require-toggle -$frames" &&
    field_of 'Window _Zooms to Title Bar (DOpus frames only)' | grep -qx "require-toggle -$frames"; then
    r=0
fi
step "Environment in GTK: Hide Padlock and Window Zooms to Title Bar only with the look Amiga" $r \
    "(frames field ${frames:-?}: $(grep -A1 -E '^label .*(Padlock|Zooms)' "$REQUEST" | tr '\n' ' '))"
# What the look GTK, its third choice (2), takes from the theme: all of
# Lister Colours and the spaces between the rows and before the names; no
# other field is off with it
r=1
unless=$(awk '/^page / { colours = $0 == "page Lister Colours" } /^label / { label = substr($0, 7) }
    /^unless / { by = by $2 " " $3 "|"; if (!colours) others = others label "|"; else n++ }
    /^field / && colours { all++ } END { print (n == all && n > 0), others; print by }' "$REQUEST")
[[ $(head -n 1 <<< "$unless") == '1 Icon to name spacin_g (px)|Row _spacing (px)|' ]] &&
    [[ -z $(tail -n 1 <<< "$unless" | tr '|' '\n' | grep -vx "$frames 2") ]] && r=0
step "Environment in GTK: the look GTK has no use for the colours and spaces of the listers" $r \
    "($(head -n 1 <<< "$unless"))"
# The list of pages: groups in this order with the pages as tabs (Locale
# and Miscellaneous in none, after them), and the fonts and frames of the
# desktop on a page of their own
PAGE_GROUPS='Lister: Lister Display, Lister Options, Lister Default, Lister Colours, Directories;'
PAGE_GROUPS+=' Appearance: Fonts and Frames, Palette; Icons: Icon Settings, Icon Layout, Icon Display;'
PAGE_GROUPS+=' Desktop: Desktop, Backgrounds; Devices and Places: Device List, Hidden disks and media;'
PAGE_GROUPS+=' Files: Copy, Delete; Programs: Terminal, Path List;'
PAGE_GROUPS+=' Session: Startup, Hide Method, Sound Events, Priority;'
groups_sent=$(awk '/^group / { printf "%s%s:", n++ ? "; " : "", substr($0, 7); t = 0 }
    /^tab / { printf "%s %s", t++ ? "," : "", substr($0, 5) } END { if (n) print ";" }' "$REQUEST")
fonts_frames=$(awk '/^page / { on = $0 == "page Fonts and Frames" } on && /^label / { printf "%s|", substr($0, 7) }' \
    "$REQUEST")
r=1
[[ $groups_sent == "$PAGE_GROUPS" && $fonts_frames == 'Fonts of the _Linux Desktop|Loo_k of listers|' ]] && r=0
step "Environment in GTK: the pages in groups, the fonts and the look of the listers on a page of their own" $r \
    "(${groups_sent:-no groups}; Fonts and Frames: ${fonts_frames:-none})"
# Look of listers has its three looks to choose from
looks=$(field_of 'Loo_k of listers' | sed -n 's/^choice //p' | tr '\n' '|')
r=1
[[ $looks == 'Amiga (Intuition)|Mixed (frames of the Linux Desktop)|GTK (widgets of the Linux Desktop)|' ]] && r=0
step "Environment in GTK: Look of listers offers Amiga, Mixed and GTK" $r "(${looks:-none})"
# The colours of the package (axrt/envcolours.py) in the editor, where they
# differ from the colours DOpus gave the environment of basedata.lha: the
# pens of Files Background (2, white), Directories Foreground (1), Devices
# Foreground (6) and Assigns Foreground (1), the custom background of
# Alternate Rows (on, f3f3f3) and user pen 8 (pen 15 of the editor, white).
# number_of <label> [<request>]: the value of that field of the request
number_of() { field_of "$1" "$2" | awk '/^field / { print $5 }'; }
colours_sent="$(number_of 'Files Background pen') $(number_of 'Directories Foreground pen')"
colours_sent+=" $(number_of 'Devices Foreground pen') $(number_of 'Assigns Foreground pen')"
colours_sent+=" $(number_of 'Alternate Rows Background custom')"
colours_sent+=" $(printf %06x "$(number_of 'Alternate Rows Background')" 2> /dev/null)"
colours_sent+=" $(awk '/^pen / && n++ == 15 { print $2 }' "$REQUEST")"
r=1; [[ $colours_sent == '2 1 6 1 1 f3f3f3 ffffff' ]] && r=0
step "Environment in GTK: the editor gets the colours of the package" $r "($colours_sent)"

# The Lister Colours page of the Environment editor in GTK
# (Modules/configopus/config_environment_native.c, the pens of
# Library/linux_dialog_helper.c): with its custom switch off, a colour shows
# the colour of its pen as the lister draws it, at full strength, and follows
# the pen number; with the switch on, its custom colour (black in the default
# environment). Use with the switch off again keeps the custom colour. Points
# from the top left corner of the editor. lc_page: Settings/Environment...,
# the Lister Colours tab (the fourth of the group Lister)
FG_PEN=(330 81) FG_SWATCH=(672 81) BG_CUSTOM=(716 139) BG_SWATCH=(672 139)
lc_page() { gtk_env_open && gtk_env_tab 3; }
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

# The colours of the package (axrt/envcolours.py): the lister background is
# pen 2, white; with Striped Rows on (Alt+P on Lister Display) every other
# row has the custom colour f3f3f3, which a pen of the screen draws (as
# f0f0f0: near_stripe allows 4 in each channel). row_colour <row>: the most
# common colour of the right part of that row of the left lister (no text
# there, from 4 pixels above ROW1, below the line under the column titles)
r=1; [[ $background == ffffff ]] && r=0
step "the lister draws the white background of the colours of the package" $r "($background)"
SR=$TEST_WORK/stripes; rm -rf "$SR"; mkdir -p "$SR"
for f in a b c d; do echo x > "$SR/$f.txt"; done
row_colour() {
    local shot=$TEST_WORK/stripes.xwd
    xwd -root -silent > "$shot" || return 1
    "$XWDLINES" "$shot" $((g[1] + g[3] - 60)) $((ROW1 - 4 + ($1 - 1) * ROW_STEP)) 30 "$ROW_STEP" hist | awk 'NR == 1 { print $1 }'
}
near_stripe() {
    local i d
    [[ $1 =~ ^[0-9a-f]{6}$ && $1 != ffffff ]] || return 1
    for i in 0 2 4; do
        d=$((16#${1:i:2} - 16#f3))
        ((d >= -4 && d <= 4)) || return 1
    done
}
r=1
if goto_dir left "$SR" && gtk_env_keys alt+p alt+u && wait_screen "$(scaled 20)" 2; then
    rows_seen=$(row_colour 1),$(row_colour 2),$(row_colour 3)
    IFS=, read -r s1 s2 s3 <<< "$rows_seen"
    if [[ $s1 == ffffff && $s3 == ffffff ]] && near_stripe "$s2"; then
        r=0
    elif [[ $s2 == ffffff ]] && near_stripe "$s1" && [[ $s3 == "$s1" ]]; then
        r=0
    fi
    gtk_env_keys alt+p alt+u
fi
step "Striped Rows: every other row in f3f3f3 of the colours of the package" $r "(rows 1 to 3: ${rows_seen:-?})"
goto_dir left "$C"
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
    # pen 2 is the background of the files in the colours of the package
    lc_click "${FG_PEN[@]}"; xd key Up; pause 0.5
    up=$(lc_pixel "${FG_SWATCH[@]}")
    xd key Down; pause 0.5
    down=$(lc_pixel "${FG_SWATCH[@]}")
    [[ $up == "$background" && $down == "$fg" ]] && r=0
fi
step "Lister Colours: a colour follows its pen number" $r "(pen 2 ${up:-?}, pen 1 again ${down:-?})"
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
# With GTK chosen in Look of listers, the page is off at once: the swatches
# fade and neither a pen nor a custom switch changes; with Amiga chosen again
# it is as before. choose_look <key> <tabs>: the choice in the open editor
# (Alt+K in the group Appearance), then so many tabs of the group Lister on
# from the one it showed last
choose_look() {
    xd mousemove $((X + 50)) $((Y + 64)) click 1; pause 0.5
    xd key alt+k "$1"; pause 0.5
    xd mousemove $((X + 50)) $((Y + 24)) click 1; pause 0.5
    gtk_env_tab "$2"
}
colours_try() {
    lc_click "${FG_PEN[@]}"; xd key Up; pause 0.5
    lc_click "${BG_CUSTOM[@]}"
    echo "$(lc_pixel "${FG_SWATCH[@]}") $(lc_pixel "${BG_SWATCH[@]}")"
}
r=1
if gtk_env_open; then
    choose_look End 3
    faded=$(lc_pixel "${FG_SWATCH[@]}") locked=$(colours_try)
    [[ $faded != "$fg" && ${locked% *} == "$faded" && ${locked#* } != 000000 ]] && r=0
fi
step "Lister Colours: off with the look GTK" $r "(foreground ${fg:-?}, now ${faded:-?}, after clicks ${locked:-?})"
r=1
choose_look Home 0
free=$(lc_pixel "${FG_SWATCH[@]}") changed=$(colours_try)
xd key Escape
wait_until "$(scaled 20)" no_env_editor && [[ $free == "$fg" && $changed == "$background 000000" ]] && r=0
step "Lister Colours: on again with the look Amiga" $r "(foreground $free, after clicks $changed)"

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

# Fonts of the Linux Desktop (Alt+L on Fonts and Frames, the first tab of
# Appearance), then Use: the button bank takes the font of the screen, which
# run-dopus makes the font of the desktop (here the runtime's own), and DOpus
# tells the next start through dopus/LinuxFonts; off again, the fonts of the
# environment come back. The run directory has the option off (run-tests.sh)
FONTS_VAR=$(realpath -m "$TEST_WORK/../run/USERSYS/Prefs/Env-Archive/dopus/LinuxFonts")
bank_height() { local g; read -r -a g <<< "$(named_window '^Vertical$')"; echo "${g[4]:-0}"; }
var_is() { [[ $(cat "$FONTS_VAR" 2>/dev/null) == "$1" ]]; }
linux_fonts_option() { gtk_env_page_keys 1 0 alt+l alt+u; }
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

# The editor has no Cache icon images: the environment loaded with the
# cache off (DESKTOPF_NO_CACHE, bit 1 of desktop_flags, offset 2134 of
# ENVR) keeps it off after Use, DOpus asks for no restart, and
# Settings/Save Environment writes the flag back. no_cache <file> [on|off]:
# the flag in the file, changed first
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
    if gtk_env_keys alt+u; then
        pause 3
        restart=$(dialog_window)
        before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
        sleep 1.1
        [[ -z $restart ]] && screen_menu 158 196 265 && wait_until "$(scaled 20)" saved &&
            [[ $(no_cache "$ENV_FILE") == 1 ]] && r=0
    fi
fi
if [[ -n $restart ]] && focus_gtk_window "$restart"; then
    xd key Return
    pause 1
fi
no_cache "$ENV_FILE" off > /dev/null
alive || r=1
step "Use in the editor keeps Cache icon images off and asks for no restart" $r \
    "(restart requester: ${restart:-none})"

# Steps on a changed environment file, which comes back afterwards
cp "$ENV_FILE" "$TEST_WORK/environment-saved"
restore_environment() {
    cp "$TEST_WORK/environment-saved" "$ENV_FILE"
    dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
    wait_screen "$(scaled 30)" 2
}

# Preview selected files (Alt+V, Lister Display) starts on. Cancel one
# toggle, then repeat with Save. Only ENVLF_NO_PREVIEW (bit 6) changes in
# env_lister_flags at offset 2160 of ENVR. After reloading, Use turns the
# preview back on for this session and leaves the saved choice intact.
preview_saved() { [[ $(envr "$ENV_FILE" 2160 1) == "$preview_off" ]]; }
preview_label='Pre_view selected files'
preview_request=$TEST_WORK/environment-preview.txt
preview_flags=$(envr "$ENV_FILE" 2160 1)
r=1
if [[ -n $preview_flags && $(number_of "$preview_label") == 1 ]]; then
    preview_off=$(printf '%02x' "$((16#$preview_flags | 64))")
    if [[ $preview_off != "$preview_flags" ]] && gtk_env_keys alt+v Escape &&
        gtk_env_keys alt+v alt+s && wait_until "$(scaled 20)" preview_saved; then
        dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
        wait_screen "$(scaled 30)" 2
        gtk_env_keys alt+v alt+u && capture_request "$preview_request" &&
            [[ $(number_of "$preview_label" "$preview_request") == 1 ]] && preview_saved && r=0
    fi
fi
step "Preview selected files starts on, respects Cancel, saves off and turns on with Use alone" $r
restore_environment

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
    name=$(envr_string "$1" 392 80) && size=$(envr "$1" 1113 1) && [[ -n $size ]] || return 1
    printf '%s/%d\n' "$name" "$((16#$size))"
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

# The environments that got the colours of DOpus before the package had
# colours of its own keep them: the default of an earlier package
# (basedata.lha, which the start of DOpus copied for a new user and the user
# never saved) and the old factory environment of AROS (basedata.lha with no
# backdrop, none of the options of the look and the pens 2/3, 1/0, 1/0 and
# 3/0, environment_has_old_aros_default_look()). The Foreground and
# Background pens of Source, Destination, Devices and Assigns are then
# 1 5 2 4 1 2 3 2 in the editor.
# The old Workbench profile has no flags and optionally uses WBPattern.
# earlier_colours <basedata|aros|workbench|wbpattern>
OLD_DIR=$TEST_WORK/earlier-environment
OLD_REQUEST=$TEST_WORK/earlier-environment-request.txt
BASEDATA=$(dirname "${BASH_SOURCE[0]}")/../../archive/basedata.lha
earlier_colours() {
    local part colours='' file=default display=410d f
    case $1 in
        workbench) file=workbench display=0000 ;;
        wbpattern) file=workbench display=0100 ;;
    esac
    f=$OLD_DIR/$file
    rm -rf "$OLD_DIR" && mkdir -p "$OLD_DIR" || return 1
    bsdtar -xOf "$BASEDATA" "DOpus5/Environment/$file" > "$f" 2> /dev/null && [[ -s $f ]] || return 1
    if [[ $1 != basedata ]]; then
        # display_options, lister_options, env_flags, desktop_flags, then
        # the pens of Source and Destination and of Devices and Volumes
        { envr "$f" 1128 2 "$display" && envr "$f" 2100 2 0000 && envr "$f" 2110 4 00000000 &&
            envr "$f" 2134 4 00000000 && envr "$f" 304 4 02030100 && envr "$f" 2118 4 01000300; } > /dev/null ||
            return 1
    fi
    dopus_cmd "+LoadEnvironment $(aros_path "$f")"
    wait_screen "$(scaled 30)" 2
    capture_request "$OLD_REQUEST" || return 1
    for part in Source Destination Devices Assigns; do
        colours+="$(number_of "$part Foreground pen" "$OLD_REQUEST") $(number_of "$part Background pen" "$OLD_REQUEST") "
    done
    echo "${colours% }"
}
for kind in basedata aros workbench wbpattern; do
    r=1
    old_colours=$(earlier_colours "$kind") && [[ $old_colours == '1 5 2 4 1 2 3 2' ]] && r=0
    restore_environment
    alive || r=1
    case $kind in
        basedata) what="the default of an earlier package, never saved," ;;
        aros) what="the old factory environment of AROS" ;;
        workbench) what="the old Workbench environment" ;;
        wbpattern) what="the old Workbench environment with WBPattern" ;;
    esac
    step "$what keeps the colours DOpus gave it" $r "(${old_colours:-no request})"
done

# Auto snapshot icon windows is bit 8 of env_flags, as on the other systems.
# Files that DOpus saved on Linux and AROS before (without LOOK_BIT_MOVED) have
# the mark of the look there (LOOK_HARMONISED now): it moves and leaves the
# option off. A file of an Amiga can not be told from one of AROS.
# auto_snapshot <file>: the option in the editor once DOpus loaded that file
ENVFLAGS=$(dirname "${BASH_SOURCE[0]}")/envflags.py
auto_snapshot() {
    dopus_cmd "+LoadEnvironment $(aros_path "$1")"
    wait_screen "$(scaled 30)" 2
    capture_request "$OLD_REQUEST" && number_of '_Auto snapshot icon windows' "$OLD_REQUEST"
}
has_flags() { [[ " $(python3 -B "$ENVFLAGS" "$ENV_FILE") " == *" $1 "* ]]; }
r=1 option=
if python3 -B "$ENVFLAGS" "$ENV_FILE" -LOOK_BIT_MOVED -LOOK_HARMONISED +AUTO_SNAPSHOT &&
    option=$(auto_snapshot "$ENV_FILE") && [[ $option == 0 ]]; then
    before=$(stat -c %Y "$ENV_FILE")
    sleep 1.1
    screen_menu 158 196 265 && wait_until "$(scaled 20)" saved && has_flags LOOK_BIT_MOVED &&
        has_flags LOOK_HARMONISED && ! has_flags AUTO_SNAPSHOT && r=0
fi
step "an environment saved by an earlier version leaves Auto snapshot icon windows off" $r \
    "(${option:-no request}; $(python3 -B "$ENVFLAGS" "$ENV_FILE"))"
r=1 option=
if gtk_env_page_keys 2 1 alt+a alt+s && wait_until "$(scaled 20)" has_flags AUTO_SNAPSHOT &&
    option=$(auto_snapshot "$ENV_FILE") && [[ $option == 1 ]]; then
    r=0
fi
step "Save keeps the option on" $r "(${option:-no request}; $(python3 -B "$ENVFLAGS" "$ENV_FILE"))"
# One of AROS has no mark of Linux either (env_pad_15). The part of the look the
# user turned off there, realtime scrolling, stays off
r=1 option= display=; REALTIME_SCROLL=$((1 << 10))
mkdir -p "$OLD_DIR"
if bsdtar -xOf "$BASEDATA" DOpus5/Environment/default > "$OLD_DIR/default" 2> /dev/null; then
    display=$(printf '%04x' $((16#$(envr "$OLD_DIR/default" 1128 2) & ~REALTIME_SCROLL)))
    envr "$OLD_DIR/default" 1128 2 "$display" > /dev/null &&
        python3 -B "$ENVFLAGS" "$OLD_DIR/default" -LOOK_BIT_MOVED -LOOK_HARMONISED +AUTO_SNAPSHOT &&
        cp "$OLD_DIR/default" "$ENV_FILE" && option=$(auto_snapshot "$ENV_FILE") && [[ $option == 0 ]] &&
        before=$(stat -c %Y "$ENV_FILE") && sleep 1.1 && screen_menu 158 196 265 &&
        wait_until "$(scaled 20)" saved && has_flags LOOK_HARMONISED && ! has_flags AUTO_SNAPSHOT &&
        (((16#$(envr "$ENV_FILE" 1128 2) & REALTIME_SCROLL) == 0)) && r=0
fi
step "an environment of AROS does not turn it on either and keeps its look" $r \
    "(option ${option:-?}, display ${display:-?} then $(envr "$ENV_FILE" 1128 2))"
r=1 option=
python3 -B "$ENVFLAGS" "$OLD_DIR/default" +LOOK_BIT_MOVED && option=$(auto_snapshot "$OLD_DIR/default") &&
    [[ $option == 1 ]] && r=0
restore_environment
alive || r=1
step "one of another system saved since then has the option as it is there" $r "(${option:-no request})"

# Give even the malformed chunk fixtures a correct outer FORM length.
bad_environment() {
    bsdtar -xOf "$BASEDATA" DOpus5/Environment/default > "$1" 2> /dev/null || return 1
    python3 - "$1" "$2" <<'PY'
from pathlib import Path
import struct
import sys

path, case = Path(sys.argv[1]), sys.argv[2]
data = path.read_bytes()
assert data[12:16] == b"ENVR"
size = struct.unpack_from(">I", data, 16)[0]
extra = {
    "duplicate": data[12:20 + size],
    "short-header": b"JUNK",
    "short-body": b"JUNK" + struct.pack(">I", 4) + b"ab",
    "no-padding": b"JUNK" + struct.pack(">I", 1) + b"a",
}
if case in extra:
    data += extra[case]
    data = data[:4] + struct.pack(">I", len(data) - 8) + data[8:]
elif case == "magic":
    data = b"JUNK" + data[4:]
elif case == "type":
    data = data[:8] + b"OPUS" + data[12:]
elif case == "length":
    data = data[:4] + struct.pack(">I", 4) + data[8:]
path.write_bytes(data)
PY
}
r=0 codes=
mkdir -p "$OLD_DIR"
for bad in magic type length duplicate short-header short-body no-padding; do
    f=$OLD_DIR/bad
    if bad_environment "$f" "$bad"; then
        sum=$(sha256sum < "$f")
        python3 -B "$(dirname "${BASH_SOURCE[0]}")/../envcolours.py" "$f" 2> /dev/null
        code=$?
        codes+=" $bad=$code"
        [[ $code == 2 && $(sha256sum < "$f") == "$sum" ]] || r=1
    else
        r=1
    fi
done
step "envcolours.py leaves a file other than an environment of the current schema as it was" $r \
    "(exit status${codes:- none})"

# The search field of the editor in GTK (under the list of pages, Ctrl+F):
# "keep open" leaves the page with Keep open after a command, and the name
# of its group, "programs", its tabs, so its key (Alt+K, which a hidden page
# does not take) turns it over, and Save writes it (ENVF_TERMINAL_CLOSE, bit
# 30 of env_flags at offset 2110). search_keep_open <text>: so, r 0 when
# Save wrote the bit turned over
search_keep_open() {
    r=1 flags=$(envr "$ENV_FILE" 2110 4) saved_flags=
    screen_menu 158 186 96
    if [[ -n $flags ]] && wait_until "$(scaled 20)" gtk_env_editor > /dev/null; then
        pause 2
        if focus_gtk_window "$(gtk_env_editor)"; then
            xd key ctrl+f; pause 0.3
            xd type "$1"; pause 1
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
}
search_keep_open 'keep open'
step "Environment in GTK: the search finds Keep open after a command on its page" $r \
    "(env_flags $flags -> ${saved_flags:-not saved})"
search_keep_open programs
step "Environment in GTK: the search for the group Programs shows its tab Terminal" $r \
    "(env_flags $flags -> ${saved_flags:-not saved})"

# Set... of Default Format (Alt+T on Lister Default, the third tab of
# Lister) opens the List Format editor in GTK (listerformat.module) over the
# Environment editor; Always sort directories by name there (the search shows
# it) and Use, then Save of the Environment editor change the default
# format of the environment (list_format at offset 1140 of ENVR, its sort
# and flags in the first 44 bytes)
r=1 format=$(envr "$ENV_FILE" 1140 44) saved_format=
if [[ -n $format ]] && gtk_env_page 0 2; then
    xd key alt+t
    if wait_until "$(scaled 15)" focus_format_editor; then
        xd key ctrl+f; xd type --delay 25 "directories"; pause 0.5
        xd key alt+n; pause 0.3
        xd key alt+u
        if wait_until "$(scaled 10)" no_format_editor && pause 1 &&
            wait_until "$(scaled 5)" focus_gtk_window "$(gtk_env_editor)"; then
            before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
            sleep 1.1
            xd key alt+s
            wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 20)" saved &&
                saved_format=$(envr "$ENV_FILE" 1140 44)
            [[ -n $saved_format && $saved_format != "$format" ]] && r=0
        fi
    fi
fi
for window in "$(format_editor)" "$(gtk_env_editor)"; do
    [[ -n $window ]] && focus_gtk_window "$window" && xd key Escape && pause 1
done
wait_until "$(scaled 20)" no_env_editor
restore_environment
alive || r=1
step "Environment in GTK: Set... of Default Format edits the format, which Save keeps" $r \
    "(list_format ${format:0:24}... -> ${saved_format:0:24}...)"

# Codes of Status Text (Lister Display): Alt+T, End, Tab to the menu button
# of its codes, its first entry (%bs, the selected bytes) at the cursor,
# then Save (status_text at offset 1032 of ENVR)
r=1 status=
if gtk_env_page 0 0; then
    xd key alt+t; pause 0.3
    xd key End Tab; pause 0.3
    xd key space; pause 1
    xd key Return; pause 0.5
    before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
    sleep 1.1
    xd key alt+s
    wait_until "$(scaled 20)" no_env_editor && wait_until "$(scaled 20)" saved &&
        status=$(envr_string "$ENV_FILE" 1032 80)
    [[ $status == *%bs ]] && r=0
fi
if [[ -n $(gtk_env_editor) ]] && focus_gtk_window "$(gtk_env_editor)"; then
    xd key Escape Escape
    wait_until "$(scaled 20)" no_env_editor
fi
restore_environment
alive || r=1
step "Environment in GTK: the code menu of Status Text puts the code at the cursor" $r "(${status:-not saved})"

# Test beside a sound (Sound Events, the third tab of Session): its file
# and volume as the editor shows them go to the player of play.module (the
# pw-play of the run directory only records its arguments). The search for
# the first sound leaves its rows: two Tabs from the search (the tabs of
# the page, the file), the file, two Tabs (Browse..., the volume) and its
# volume, a Tab to Test. Cancel keeps the sound as it was
PLAYER=$TEST_WORK/../bin/pw-play
PLAY_LOG=$TEST_WORK/environment-play.log
SOUND_FILE=$TEST_WORK/environment-tone.wav
python3 - "$SOUND_FILE" <<'WAV'
import sys
import wave

with wave.open(sys.argv[1], "wb") as wav:
    wav.setparams((1, 1, 8000, 0, "NONE", "not compressed"))
    wav.writeframes(b"\x80" * 800)
WAV
rm -f "$PLAY_LOG"
# shellcheck disable=SC2016 # $* belongs to the fake player
printf '#!/bin/sh\nprintf "%%s\\n" "$*" >> "%s"\n' "$PLAY_LOG" > "$PLAYER"
chmod +x "$PLAYER"
played() { grep -qxF -- "--volume=500e-3 $SOUND_FILE" "$PLAY_LOG" 2>/dev/null; }
r=1
if [[ -n $sound ]] && gtk_env_page 7 2; then
    gtk_env_find "$sound"
    xd key Tab Tab; pause 0.3
    xd key ctrl+a; xd type --delay 25 "$SOUND_FILE"; pause 0.3
    xd key Tab Tab; pause 0.3
    xd key ctrl+a; xd type --delay 25 32; pause 0.3
    xd key Tab space
    wait_until "$(scaled 10)" played && r=0
    xd key Escape
    wait_until "$(scaled 20)" no_env_editor || r=1
fi
rm -f "$PLAYER"
alive || r=1
step "Environment in GTK: Test plays the file of the sound at its volume" $r \
    "(${sound:-no sound}: $(tail -n 1 "$PLAY_LOG" 2>/dev/null))"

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
