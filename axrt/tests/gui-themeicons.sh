#!/usr/bin/env bash
# gui-themeicons.sh: the desktop of DOpus shows the images of the icon theme
# of the desktop (tests/theme.py gives each icon a colour of its own) for the
# objects without an icon of their own (Program/backdrop.c,
# Program/linux_mime.c): ROOT: and RAM Disk: as drive-harddisk, a desktop
# file (a launcher) with the icon of its program (Icon=), also when the
# theme has that icon only as SVG (the dialog helper draws it); selected,
# the lighter image of the theme; a lister iconified to the desktop as
# folder (its iconify gadget, AxRT 078). A file with an .info of its own
# shows that .info. Snapshot of the icon of a file of the desktop directory keeps
# its position in the position list of DOpus: no .info appears beside the
# Linux file. A change of the icon theme in the session reaches the desktop
# (the gsettings of run-tests.sh answers with $TEST_WORK/icon-theme; DOpus
# looks again once the dconf database of the user was written).
# Menu items and separators are about 16 pixels high, from y 52.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
D=$HOME/Desktop
APP=$D/dopus-theme-test.desktop
SNAP=$D/dopus-theme-snap.txt
OWN=$D/dopus-theme-own.txt
DCONF=$HOME/.config/dconf/user
ICON=$((48 * 48))

at_least() { local n; n=$(theme_pixels "$1"); [[ ${n:-0} -ge $2 ]]; }
below() { local n; n=$(theme_pixels "$1"); [[ ${n:-0} -lt $2 ]]; }
# strip <name>: the strip of the desktop above the listers, where new icons
# go, as $TEST_WORK/<name>.pnm; strip_changed <name>: it differs now,
# strip_same <name>: it does not. desk, desk_changed and desk_same: the same
# with the strip and the column of the desktop left of the listers, where an
# icon with a position of its own may land
strip() { screen_part 60 0 640 48 > "$TEST_WORK/$1.pnm"; }
strip_changed() { screen_part 60 0 640 48 > "$TEST_WORK/strip-now.pnm"; ! cmp -s "$TEST_WORK/$1.pnm" "$TEST_WORK/strip-now.pnm"; }
strip_same() { ! strip_changed "$1"; }
desk() { { screen_part 60 0 640 48; screen_part 0 80 205 700; } | md5sum > "$TEST_WORK/$1.sum"; }
desk_changed() { ! { screen_part 60 0 640 48; screen_part 0 80 205 700; } | md5sum | cmp -s "$TEST_WORK/$1.sum" -; }
desk_same() { ! desk_changed "$1"; }

rm -f "$APP" "$SNAP" "$OWN" "$D"/*.info "$TEST_WORK/icon-theme"
wait_screen "$(scaled 20)" 1

# ROOT: and RAM Disk:: two icons of drive-harddisk (at least half of each)
n=$(theme_pixels drive-harddisk)
r=1; [[ ${n:-0} -ge $ICON ]] && r=0
step "ROOT: and RAM Disk: show drive-harddisk of the icon theme" $r "(${n:-0} pixels)"

# a launcher on the desktop: the icon of its program
printf '[Desktop Entry]\nType=Application\nName=DOpus theme test\nExec=true\nIcon=dopus-test-app\n' > "$APP"
r=1; wait_until "$(scaled 30)" at_least dopus-test-app $((ICON / 2)) && r=0
step "a desktop file on the desktop shows the icon of its program (Icon=)" $r "($(theme_pixels dopus-test-app) pixels)"
rm -f "$APP"
r=1; wait_until "$(scaled 30)" below dopus-test-app $((ICON / 4)) && r=0
step "the icon of the desktop file goes with the file" $r

# a launcher whose icon the theme has only as SVG: the dialog helper draws it
printf '[Desktop Entry]\nType=Application\nName=DOpus SVG test\nExec=true\nIcon=dopus-test-svg\n' > "$APP"
r=1; wait_until "$(scaled 30)" at_least dopus-test-svg $((ICON / 2)) && r=0
step "an icon the theme has only as SVG shows (drawn by the dialog helper)" $r "($(theme_pixels dopus-test-svg) pixels)"
rm -f "$APP"
wait_until "$(scaled 30)" below dopus-test-svg $((ICON / 4))
wait_screen "$(scaled 20)" 1

# Icons/Snapshot/Icons on a selected file of the desktop directory: no .info
strip theme-snap-before
echo "snapshot me" > "$SNAP"
before=$(theme_pixels text-x-generic)
grows() { local n; n=$(theme_pixels text-x-generic); [[ ${n:-0} -gt ${before:-0} ]]; }
r=1
if wait_until "$(scaled 30)" grows; then
    pause 2
    # the new icon: where the strip above the listers changed
    strip theme-snap-after
    read -r sx sy <<< "$(changed_centre "$TEST_WORK/theme-snap-before.pnm" "$TEST_WORK/theme-snap-after.pnm")"
    if [[ -n $sx && $sx != None ]]; then
        # selected by a click, then the menu without the click of
        # screen_menu (it would take the selection off): Icons, Snapshot,
        # its submenu item Icons
        xd mousemove $((sx + 60)) "$sy" click 1; pause 1
        # selected, it shows the lighter image of the theme (not the
        # selected image of the Amiga default icon it replaced)
        sel=1; wait_until "$(scaled 10)" at_least text-x-generic@selected $((ICON / 2)) && sel=0
        xd mousemove 150 700; sleep 0.3; xd mousedown 3; sleep 0.3
        xd mousemove 15 15; sleep 0.3; xd mousemove 118 16; sleep 0.3
        xd mousemove 140 116; sleep 0.5; xd mousemove 240 116; sleep 0.5; xd mouseup 3
        pause 2
        alive && ! compgen -G "$D/*.info" > /dev/null && r=0
    fi
fi
step "a selected desktop file shows the selected image of the icon theme" "${sel:-1}" \
    "($(theme_pixels text-x-generic@selected) pixels)"
step "Snapshot of a desktop file writes no .info beside it" $r "($(cd "$D" && printf '%s ' *))"
rm -f "$SNAP" "$D"/*.info
# gone from the desktop before the next step (and before gui-media.sh takes
# its picture of the desktop without a medium)
wait_until "$(scaled 30)" strip_same theme-snap-before
wait_screen "$(scaled 20)" 1

# a file with an .info of its own (an icon of DOpus, written before the
# file): the image of that .info, not text-x-generic of the theme
desk theme-own-before
before=$(theme_pixels text-x-generic)
cp "$RUN_DIR/DOpus5/Icons/Group.info" "$OWN.info"
echo "own icon" > "$OWN"
r=1; n=
if wait_until "$(scaled 30)" desk_changed theme-own-before; then
    pause 2
    n=$(theme_pixels text-x-generic)
    [[ ${n:-0} -lt $((${before:-0} + ICON / 4)) ]] && r=0
fi
step "a file with an .info of its own shows that .info, not the theme" $r "(text-x-generic ${before:-0}, then ${n:-?})"
rm -f "$OWN" "$OWN.info"
wait_until "$(scaled 30)" desk_same theme-own-before
wait_screen "$(scaled 20)" 1

# a lister of its own (ScanDir NEW), iconified by its gadget left of the
# zoom gadget: folder of the theme on the desktop; a double-click opens the
# lister again, its close gadget ends it
OPEN_BEFORE=$(windows_now)
new_lister() { [[ -n $(new_windows "$OPEN_BEFORE") ]]; }
folders=$(theme_pixels folder)
dopus_cmd "+ScanDir $(aros_path "$TEST_WORK")/ NEW"
r=1; back=1; nl=
if wait_until "$(scaled 20)" new_lister; then
    nl=$(new_windows "$OPEN_BEFORE" | head -n 1)
    pause 2
    eval "$(window_shell "$nl")"
    xd mousemove $((X + WIDTH - 61)) $((Y + 15)) click 1
    if wait_until "$(scaled 20)" at_least folder $((${folders:-0} + ICON / 2)); then
        r=0
        pause 1
        read -r fx fy <<< "$(theme_centre folder)"
        OPEN_BEFORE=$(windows_now)
        [[ -n $fx ]] && xd mousemove "$fx" "$fy" click --repeat 2 --delay 120 1
        if wait_until "$(scaled 20)" new_lister; then
            nl=$(new_windows "$OPEN_BEFORE" | head -n 1)
            pause 2
            below folder $((${folders:-0} + ICON / 4)) && back=0
            eval "$(window_shell "$nl")"
            xd mousemove $((X + 15)) $((Y + 15)) click 1
            gone() { ! windows_now | grep -qx "$nl"; }
            wait_until "$(scaled 10)" gone || back=1
        fi
    fi
fi
step "a lister iconified to the desktop shows folder of the icon theme" $r "($(theme_pixels folder) pixels)"
step "a double-click opens the iconified lister again" $back
wait_screen "$(scaled 20)" 1

# the icon theme of the session changes: ROOT: and RAM Disk: take
# drive-harddisk of the new theme, and of the old one after the change back
mkdir -p "${DCONF%/*}"
echo dopus-test-alt > "$TEST_WORK/icon-theme"
touch "$DCONF"
r=1; wait_until "$(scaled 30)" at_least drive-harddisk@alt "$ICON" && r=0
step "a new icon theme of the session reaches the desktop" $r "($(theme_pixels drive-harddisk@alt) pixels)"
rm -f "$TEST_WORK/icon-theme"
sleep 1.1
touch "$DCONF"
r=1; wait_until "$(scaled 30)" at_least drive-harddisk "$ICON" && below drive-harddisk@alt $((ICON / 4)) && r=0
step "back to the old icon theme, the desktop follows" $r "($(theme_pixels drive-harddisk) pixels)"
rm -f "$DCONF"

finish gui-themeicons
