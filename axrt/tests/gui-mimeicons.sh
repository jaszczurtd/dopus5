#!/usr/bin/env bash
# A lister shows the contents of previewable files and themed icons for
# directories, programs and files without a readable preview. Count their
# known colours in the lister window, including after a file is replaced.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
T=$(dirname "${BASH_SOURCE[0]}")
M=$TEST_WORK/mime
THEME=${XDG_DATA_DIRS%%:*}/icons/hicolor
CACHE=$HOME/.cache/dopus5/mime-icons
# the icons of the types of these files (the fixture also has icons of
# devices and programs, which the desktop shows)
MIME_ICONS=" text-x-generic image-x-generic application-x-executable application-x-generic folder folder-documents "

rm -rf "$M"; mkdir -p "$M/drawer" "$M/ordinary"
echo "plain text" > "$M/note.txt"; echo "more text" > "$M/readme.txt"
python3 "$T/theme.py" preview "$M/picture.png"
printf 'unreadable image' > "$M/damaged.png"
printf 'broken\0text' > "$M/damaged.txt"
printf '#!/bin/sh\necho hi\n' > "$M/script.sh"; chmod +x "$M/script.sh"
cp /bin/true "$M/program"
binary_file "$M/blob.bin" 3000

# a new lister in icon mode with default settings; the two listers of the other
# tests stay as they are
before=$(xd search --onlyvisible --name "" 2>/dev/null | sort)
theme_counts > "$TEST_WORK/mime-before.counts"
# new_lister: a window larger than 200x200 that was not there before the
# command; sets win and its geometry
new_lister() {
    local w X Y WIDTH HEIGHT
    for w in $(xd search --onlyvisible --name "" 2>/dev/null | sort); do
        grep -qx "$w" <<< "$before" && continue
        eval "$(window_shell "$w")"
        [[ ${WIDTH:-0} -gt 200 && ${HEIGHT:-0} -gt 200 ]] || continue
        win=$w wx=$X wy=$Y ww=$WIDTH wh=$HEIGHT
        return 0
    done
    return 1
}
cache_filled() {
    local icon
    for icon in $MIME_ICONS text-x-script; do
        compgen -G "$CACHE/*_${icon}.png.info" > /dev/null || return 1
    done
}
win=""
dopus_cmd "+ScanDir $(aros_path "$M")/ NEW MODE=ICON"
# under memcheck the lister opens and the first icons arrive seconds after
# the command; DOpus then reads the icons in the background and draws them
wait_until "$(scaled 30)" new_lister
new_lister
step "icon mode lister opened" "$([[ -n $win ]] && echo 0 || echo 1)"
wait_until "$(scaled 30)" cache_filled
wait_stable 240 5 ls "$CACHE"
wait_screen 120 2

n=0 strange=0
for f in "$CACHE"/*.info; do
    [[ -e $f ]] || continue
    n=$((n + 1))
    hit=1
    for t in "$THEME"/48x48/*/*.png; do cmp -s "$f" "$t" && hit=0 && break; done
    strange=$((strange + hit))
done
step "theme icons copied for DOpus ($n)" "$([[ $n -ge 7 && $strange == 0 ]] && cache_filled && echo 0 || echo 1)" "($strange not from the theme)"

shot=$TEST_WORK/mimeicons.xwd
missing=window
picture_visible() {
    xwd -silent -id "$win" > "$shot" &&
        python3 "$T/theme.py" count "$shot" | awk -v colour="$1" '$1 == colour && $2 == 48 * 24 { found=1 } END { exit !found }'
}
r=1
if [[ -n $win ]] && wait_until "$(scaled 40)" picture_visible preview; then r=0; fi
step "the lister shows pixels from the image at its original aspect ratio" $r

if [[ -n $win ]] && xwd -silent -id "$win" > "$shot"; then
    missing=$(python3 "$T/theme.py" count "$shot" |
        awk -v want="$MIME_ICONS" 'index(want, " " $1 " ") && $2 < 600 { printf " %s:%s", $1, $2 }')
fi
step "theme icons on the screen" "$([[ -z $missing ]] && echo 0 || echo 1)" "(too few pixels:$missing)"

if [[ -n $win ]]; then
    # Change the source after the thumbnail has been installed. The host
    # notifies the lister of the write without a manual reread.
    sleep 1.1
    python3 "$T/theme.py" preview-alt "$M/picture.png"
    r=1; wait_until "$(scaled 40)" picture_visible preview-alt && r=0
    step "overwriting an image replaces its lister thumbnail" $r
    # close gadget in the top left corner
    xd mousemove $((wx + 16)) $((wy + 16)) click 1; pause 2
fi
left=$(theme_counts | awk -v want="$MIME_ICONS" '
    FILENAME != "-" { before[$1] = $2; next }
    index(want, " " $1 " ") && $2 > before[$1] { printf " %s:%s", $1, $2 - before[$1] }
' "$TEST_WORK/mime-before.counts" -)
step "icon lister closed" "$([[ -z $left ]] && ! xwininfo -id "$win" >/dev/null 2>&1 && alive && echo 0 || echo 1)" \
    "(new theme pixels still shown:$left)"

# Two differently coloured icons mark the ends of a directory taller than
# the viewport. The scrollbar and the window chrome cannot satisfy the test.
W=$TEST_WORK/icon-wheel
rm -rf "$W"; mkdir -p "$W"
for n in $(seq -w 1 96); do mkdir "$W/middle-$n"; done
mkdir "$W/a-first"
touch "$W/z-last"
cp "$THEME/48x48/mimetypes/image-x-generic.png" "$W/a-first.INFO"
cp "$THEME/48x48/mimetypes/application-x-executable.png" "$W/z-last.info"
wheel_end_visible() {
    xwd -silent -id "$win" > "$shot" &&
        python3 "$T/theme.py" count "$shot" |
        awk -v shown="$1" -v hidden="$2" '
            $1 == shown { visible = $2 >= 1000 }
            $1 == hidden { absent = $2 == 0 }
            END { exit !(visible && absent) }'
}
# Keep the same number of real events under Memcheck, but allow time
# for painting between clicks, as for the other mouse actions.
wheel_delay=$(scaled 12)
((wheel_delay >= 40)) || wheel_delay=40
for mode in ICON ACTION; do
    before=$(xd search --onlyvisible --name "" 2>/dev/null | sort)
    win=""
    opened=0
    dopus_cmd "+ScanDir $(aros_path "$W")/ NEW MODE=$mode"
    r=1
    detail="lister did not open"
    if wait_until "$(scaled 30)" new_lister && new_lister; then
        opened=1
        # Activate it before sending real wheel events, including under Xvfb
        # without a window manager to move the X input focus.
        xd mousemove $((wx + ww / 2)) $((wy + 10)) click 1
        xd windowfocus "$win"
        wait_screen "$(scaled 20)" 1
        detail="first icon not visible"
        if wait_until "$(scaled 10)" wheel_end_visible image-x-generic application-x-executable; then
            xd mousemove $((wx + ww / 2)) $((wy + wh / 2))
            detail="last icon not visible after scrolling down"
            xd click --repeat 80 --delay "$wheel_delay" 5
            if wait_until "$(scaled 12)" wheel_end_visible application-x-executable image-x-generic; then
                detail="first icon not visible after scrolling up"
                xd click --repeat 80 --delay "$wheel_delay" 4
                wait_until "$(scaled 12)" wheel_end_visible image-x-generic application-x-executable && r=0
            fi
        fi
    fi
    # Without the focus the wheel goes to no lister
    [[ $r == 0 ]] || detail+=", lister $win, focus $(xd getwindowfocus 2>/dev/null)"
    # Keep the actual scroll position visible in the failure screenshot.
    step "$mode: the wheel shows the last icon and returns to the first" "$r" "($detail)"
    r=1
    detail="last icon not visible"
    if ((opened)); then
        xd keydown ctrl click 5
        wait_until "$(scaled 10)" wheel_end_visible application-x-executable image-x-generic &&
            detail="first icon not visible" && xd click 4 &&
            wait_until "$(scaled 10)" wheel_end_visible image-x-generic application-x-executable && r=0
        xd keyup ctrl
    fi
    step "$mode: with Ctrl one notch of the wheel goes to an end, as in a list of names" "$r" "($detail)"
    if ((opened)); then
        xd mousemove $((wx + 16)) $((wy + 16)) click 1; pause 2
    fi
done


# Long names break into lines under the icon (on Linux the label splitting of
# the desktop settings is on), as in the icon view of a Linux file manager:
# one line of this name would be about 190 pixels wide, the icon is 48. The
# width of the icon and its label is that of the pixels in the lister that
# differ from its background
L=$TEST_WORK/labels
rm -rf "$L"; mkdir -p "$L"; echo text > "$L/config-6.14.0-37-generic"
before=$(xd search --onlyvisible --name "" 2>/dev/null | sort)
win=""
dopus_cmd "+ScanDir $(aros_path "$L")/ NEW MODE=ICON SHOWALL"
wait_until "$(scaled 30)" new_lister
new_lister
wait_screen 60 2
width=""
if [[ -n $win ]]; then
    width=$(xwd -silent -id "$win" 2>/dev/null | xwdtopnm 2>/dev/null | python3 -c 'import re, sys
from collections import Counter
d = sys.stdin.buffer.read(); m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+\d+\s", d)
w, h, px = int(m.group(1)), int(m.group(2)), d[m.end():]
# inside the borders, title, toolbar and status lines
x0, x1, y0, y1 = 12, w - 30, 80, h - 50
pix = lambda x, y: px[(y * w + x) * 3:(y * w + x) * 3 + 3]
bg = Counter(pix(x, y) for y in range(y0, y1, 4) for x in range(x0, x1, 4)).most_common(1)[0][0]
xs = [x for y in range(y0, y1) for x in range(x0, x1) if pix(x, y) != bg]
print(max(xs) - min(xs) + 1 if xs else 0)')
    xd mousemove $((wx + 16)) $((wy + 16)) click 1; pause 2
fi
r=1; [[ -n $width && $width -gt 30 && $width -le 100 ]] && r=0
step "a long name breaks into lines under its icon" $r "(icon and label ${width:-?} pixels wide)"

finish gui-mimeicons
