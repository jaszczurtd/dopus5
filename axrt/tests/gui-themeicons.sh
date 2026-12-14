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
# (the GTK settings of the isolated X display).
# Menu items and separators are about 16 pixels high, from y 52.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
THEME_FIXTURE=$(dirname "${BASH_SOURCE[0]}")/theme.py
D=$HOME/Desktop
APP=$D/dopus-theme-test.desktop
SNAP=$D/dopus-theme-snap.txt
OWN=$D/dopus-theme-own.txt
GTK_SETTINGS=$XDG_CONFIG_HOME/gtk-3.0/settings.ini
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

rm -f -- "$APP" "$SNAP" "$SNAP.info" "$OWN" "$OWN.info"
wait_screen "$(scaled 20)" 1

# ROOT: and RAM Disk:: two icons of drive-harddisk (at least half of each)
n=$(theme_pixels drive-harddisk)
r=1; [[ ${n:-0} -ge $ICON ]] && r=0
step "ROOT: and RAM Disk: show drive-harddisk of the icon theme" $r "(${n:-0} pixels)"

# a launcher on the desktop: the icon of its program
printf '[Desktop Entry]\nType=Application\nName=DOpus theme test\nExec=true\nIcon=dopus-test-app\n' > "$APP"
r=1; wait_until "$(scaled 30)" at_least dopus-test-app $((ICON / 2)) && r=0
step "a desktop file on the desktop shows the icon of its program (Icon=)" $r "($(theme_pixels dopus-test-app) pixels)"
sed -i 's/^Icon=dopus-test-app$/Icon=dopus-test-svg/' "$APP"
r=1; wait_until "$(scaled 30)" at_least dopus-test-svg $((ICON / 2)) && below dopus-test-app 1 && r=0
step "editing Icon= on an existing launcher replaces its image" $r
rm -f "$APP"
r=1; wait_until "$(scaled 30)" below dopus-test-svg $((ICON / 4)) && r=0
step "the icon of the desktop file goes with the file" $r

# a launcher whose icon the theme has only as SVG: the dialog helper draws it
printf '[Desktop Entry]\nType=Application\nName=DOpus SVG test\nExec=true\nIcon=dopus-test-svg\n' > "$APP"
r=1; wait_until "$(scaled 30)" at_least dopus-test-svg $((ICON / 2)) && r=0
step "an icon the theme has only as SVG shows (drawn by the dialog helper)" $r "($(theme_pixels dopus-test-svg) pixels)"
cache_base=${XDG_CACHE_HOME:-$HOME/.cache}/dopus5
transfer_count() {
    local -a files
    (shopt -s nullglob; files=("$cache_base/$1/$2"-*.info); echo "${#files[@]}")
}
step "loading the SVG releases its rendered PNG" "$(transfer_count mime-icons render)"
rm -f "$APP"
wait_until "$(scaled 30)" below dopus-test-svg $((ICON / 4))
wait_screen "$(scaled 20)" 1

# A new local image has no thumbnail yet. On the desktop its 2:1 image
# becomes 48x24. Overwriting the file updates the same desktop object.
PREVIEW=$D/dopus-preview.png
preview_count=$(transfer_count thumbnails preview)
SIDECAR=$PREVIEW.info
HELPER=$RUN_DIR/DOpus5/dopus-thumbnail
PROBE=$(mktemp -d "$RUN_DIR/DOpus5/.theme-test.XXXXXX") || exit 1
# The runner owns this copy, including in --deb runs. Count launches only
# for our image, and keep the original inode to restore on every exit.
ln -- "$HELPER" "$PROBE/original" || exit 1
restore_helper() {
    if [[ $PROBE/original -ef $HELPER ]]; then
        rm -f -- "$PROBE/original"
    else
        mv -fT -- "$PROBE/original" "$HELPER"
    fi
    rm -f -- "$PROBE/wrapper" "$PROBE/calls"
    rmdir -- "$PROBE"
    if [[ -d $SIDECAR ]]; then rmdir -- "$SIDECAR"; else rm -f -- "$SIDECAR"; fi
    rm -f -- "$PREVIEW"
}
trap restore_helper EXIT
: > "$PROBE/calls"
printf '#!/bin/bash\nif [[ $4 == %q ]]; then echo 1 >> %q; fi\nexec %q "$@"\n' \
    "$PREVIEW" "$PROBE/calls" "$PROBE/original" > "$PROBE/wrapper"
chmod 755 "$PROBE/wrapper" && mv -fT -- "$PROBE/wrapper" "$HELPER" || exit 1
preview_visible() {
    local pixels
    pixels=$(theme_pixels "$1")
    [[ ${pixels:-0} -ge $((48 * 24 - 5)) && ${pixels:-0} -le $((48 * 24 + 5)) ]]
}
rm -f -- "$PREVIEW" "$PREVIEW.info"
python3 "$THEME_FIXTURE" preview "$PREVIEW"
r=1; wait_until "$(scaled 40)" preview_visible preview && r=0
step "a new desktop image shows its thumbnail at the original aspect ratio" $r
sleep 1.1  # freedesktop thumbnails record the source time in seconds
python3 "$THEME_FIXTURE" preview-alt "$PREVIEW"
r=1; wait_until "$(scaled 40)" preview_visible preview-alt && below preview 1 && r=0
step "overwriting the desktop image replaces its thumbnail" $r
cp "$RUN_DIR/DOpus5/Icons/Group.info" "$PREVIEW.info"
r=1; wait_until "$(scaled 30)" below preview-alt 1 && r=0
step "an explicit .info added beside the image takes precedence over its thumbnail" $r
rm -f -- "$PREVIEW.info"
r=1; wait_until "$(scaled 40)" preview_visible preview-alt && r=0
step "removing the explicit .info restores the thumbnail" $r
printf 'malformed icon\n' > "$SIDECAR"
# Five seconds for the desktop-directory notification. A broken .info used
# to discard the ready thumbnail and start another helper on every redraw.
pause 7
calls_before=$(wc -l < "$PROBE/calls")
pause 4
calls_after=$(wc -l < "$PROBE/calls")
r=1; [[ $calls_before -gt 0 && $calls_before == "$calls_after" ]] && preview_visible preview-alt && r=0
step "a corrupt .info leaves the normal thumbnail visible and the helper idle ($calls_before -> $calls_after calls)" \
    $r "($(theme_pixels preview-alt) thumbnail pixels)"
own_png=$XDG_DATA_DIRS/icons/hicolor/48x48/apps/dopus-test-app.png
cp -- "$own_png" "$SIDECAR"
r=1; wait_until "$(scaled 20)" at_least dopus-test-app $((ICON / 2)) && below preview-alt 1 && r=0
step "repairing a corrupt .info in place shows the repaired icon" $r
cp -- "$RUN_DIR/DOpus5/Icons/Group.info" "$SIDECAR"
r=1; wait_until "$(scaled 20)" below dopus-test-app 1 && below preview-alt 1 && r=0
step "overwriting a readable .info replaces the previous explicit icon" $r
printf 'malformed again\n' > "$SIDECAR"
r=1; wait_until "$(scaled 20)" preview_visible preview-alt && r=0
step "damaging a valid .info in place restores the thumbnail" $r
cp -- "$own_png" "$SIDECAR"
wait_until "$(scaled 20)" at_least dopus-test-app $((ICON / 2))
chmod 000 "$SIDECAR"
r=1; wait_until "$(scaled 20)" preview_visible preview-alt && below dopus-test-app 1 && r=0
step "losing read permission on a valid .info restores the thumbnail" $r
chmod 600 "$SIDECAR"
r=1; wait_until "$(scaled 20)" at_least dopus-test-app $((ICON / 2)) && r=0
step "restoring read permission shows the explicit icon again" $r
rm -f -- "$SIDECAR" && mkdir -- "$SIDECAR"
r=1; wait_until "$(scaled 20)" preview_visible preview-alt && below dopus-test-app 1 && r=0
step "a directory in place of .info leaves the normal thumbnail visible" $r
rmdir -- "$SIDECAR"
cp -- "$own_png" "$SIDECAR"
r=1; wait_until "$(scaled 20)" at_least dopus-test-app $((ICON / 2)) && r=0
step "replacing the .info directory with an icon shows the explicit icon" $r
restore_helper
trap - EXIT
wait_until "$(scaled 20)" below dopus-test-app 1
wait_until "$(scaled 20)" below preview-alt 1
previews_released() { [[ $(transfer_count thumbnails preview) == "$preview_count" ]]; }
r=1; wait_until "$(scaled 20)" previews_released && r=0
step "removing the desktop image releases its converted thumbnails" $r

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
        alive && [[ ! -e $SNAP.info ]] && r=0
    fi
fi
step "a selected desktop file shows the selected image of the icon theme" "${sel:-1}" \
    "($(theme_pixels text-x-generic@selected) pixels)"
step "Snapshot of a desktop file writes no .info beside it" $r "($(cd "$D" && printf '%s ' *))"
rm -f -- "$SNAP" "$SNAP.info"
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
# lister again, its close gadget ends it. The listers show directories with
# folder of the theme too: the double-click aims at the middle of the pixels
# of folder the icon adds, from the counts before and after
OPEN_BEFORE=$(windows_now)
new_lister() { [[ -n $(new_windows "$OPEN_BEFORE") ]]; }
# folder_sums: "<pixels> <sum of x> <sum of y>" of folder on the screen
folder_sums() { theme_counts | awk '$1 == "folder" { print $2, ($3 == "-" ? 0 : $2 * $3), ($4 == "-" ? 0 : $2 * $4) }'; }
read -r folders sx0 sy0 <<< "$(folder_sums)"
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
        fx= fy=
        read -r n sx sy <<< "$(folder_sums)"
        if ((${n:-0} > ${folders:-0})); then
            fx=$(((sx - ${sx0:-0}) / (n - ${folders:-0})))
            fy=$(((sy - ${sy0:-0}) / (n - ${folders:-0})))
        fi
        OPEN_BEFORE=$(windows_now)
        [[ -n $fx ]] && xd mousemove "$fx" "$fy" click --repeat 2 --delay 120 1
        if wait_until "$(scaled 20)" new_lister; then
            nl=$(new_windows "$OPEN_BEFORE" | head -n 1)
            pause 2
            eval "$(window_shell "$nl")"
            xd mousemove $((X + 15)) $((Y + 15)) click 1
            gone() { ! windows_now | grep -qx "$nl"; }
            # the icon is gone once the lister (its directories show folder
            # too) closed and the count is back to the one before
            wait_until "$(scaled 10)" gone &&
                wait_until "$(scaled 10)" below folder $((${folders:-0} + ICON / 4)) && back=0
        fi
    fi
fi
step "a lister iconified to the desktop shows folder of the icon theme" $r "($(theme_pixels folder) pixels)"
step "a double-click opens the iconified lister again" $back
wait_screen "$(scaled 20)" 1

# the icon theme of the session changes: ROOT: and RAM Disk: take
# drive-harddisk of the new theme, and of the old one after the change back
printf '[Settings]\ngtk-icon-theme-name=dopus-test-alt\n' > "$GTK_SETTINGS"
r=1; wait_until "$(scaled 30)" at_least drive-harddisk@alt "$ICON" && r=0
step "a new icon theme of the session reaches the desktop" $r "($(theme_pixels drive-harddisk@alt) pixels)"
printf '[Settings]\ngtk-icon-theme-name=hicolor\n' > "$GTK_SETTINGS"
r=1; wait_until "$(scaled 30)" at_least drive-harddisk "$ICON" && below drive-harddisk@alt $((ICON / 4)) && r=0
step "back to the old icon theme, the desktop follows" $r "($(theme_pixels drive-harddisk) pixels)"

finish gui-themeicons
