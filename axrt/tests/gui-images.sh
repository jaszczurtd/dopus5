#!/usr/bin/env bash
# gui-images.sh: pictures in other formats than IFF ILBM. run-tests.sh puts
# the pictures of pictures.py into the lister toolbar before DOpus starts: a
# PNG with an alpha channel, a JPEG and a PNG icon (.info). Each must show in
# full colour, its transparent pixels showing the toolbar under it and the
# partly transparent ones blended with it. Then Show opens a window with the
# PNG and with the JPEG.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
T=$(dirname "${BASH_SOURCE[0]}")
: "${PICTURES:?PICTURES is not set}"
S=$TEST_WORK/images.ppm

wait_screen "$(scaled 30)" 2
xwd -root -silent 2>/dev/null | xwdtopnm > "$S" 2>/dev/null
read -r -a g <<< "$(lister_window left)"
# the toolbar row is about 50 pixels under the top of the lister window
for pic in "alpha.png 0 PNG with an alpha channel" "photo-decoded.ppm 3 JPEG" "icon.png 0 PNG icon"; do
    read -r file tol what <<< "$pic"
    read -r x y opaque worst clear colours part worst_part <<< "$(python3 "$T/pictures.py" find "$S" "$PICTURES/$file" \
        "${g[1]:-0}" $((${g[2]:-0} + 30)) $((${g[1]:-0} + ${g[3]:-0})) $((${g[2]:-0} + 90)) "$tol")"
    r=1
    [[ $x != not && -n $worst && $worst -le $tol && ($clear == 0 || $colours == 1) && $worst_part -le 1 ]] && r=0
    step "the toolbar shows the $what" $r \
        "(at ${x:-?},${y:-?}: opaque $opaque worst $worst, clear $clear in $colours colours, part $part worst $worst_part)"
done

# show_window: the window of Show (smaller than the screen, at its top left)
show_window() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --class '^AxRT_Window$' 2>/dev/null); do
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        [[ $X == 0 && $Y == 0 && ${WIDTH:-0} -lt 1280 && ${HEIGHT:-0} -lt 800 ]] && echo "$w" && return 0
    done
    return 1
}
no_show() { ! show_window > /dev/null; }
# Show draws the colours of a picture without its alpha channel, as on a
# screen of its own
for pic in "alpha.png alpha.png 0 PNG" "photo.jpg photo-decoded.ppm 3 JPEG"; do
    read -r file expect tol what <<< "$pic"
    dopus_cmd "+Show $(aros_path "$PICTURES/$file")"
    r=1 found=""
    if wait_until "$(scaled 20)" show_window; then
        pause 1
        xwd -root -silent 2>/dev/null | xwdtopnm > "$S" 2>/dev/null
        found=$(python3 "$T/pictures.py" find "$S" "$PICTURES/$expect" 0 0 4 4 "$tol")
        read -r x y opaque worst _ <<< "$found"
        [[ $x == 0 && $y == 0 && $worst -le $tol ]] && r=0
        # a click in the window ends Show
        xd mousemove 5 5 click 1
        wait_until "$(scaled 10)" no_show
        pause 1
    fi
    step "Show opens a window with the $what" $r "(${found:-no window})"
done

# A file with a PNG icon of its own (.info) in a lister in icon mode: full
# colour, transparent around it
I=$TEST_WORK/pngicon
rm -rf "$I"; mkdir -p "$I"; echo text > "$I/note"; cp "$PICTURES/icon.png" "$I/note.info"
before=$(xd search --onlyvisible --name "" 2>/dev/null | sort)
new_lister() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --name "" 2>/dev/null | sort); do
        grep -qx "$w" <<< "$before" && continue
        eval "$(xd getwindowgeometry --shell "$w" 2>/dev/null)"
        [[ ${WIDTH:-0} -gt 200 && ${HEIGHT:-0} -gt 200 ]] || continue
        win=$w wx=$X wy=$Y ww=$WIDTH wh=$HEIGHT
        return 0
    done
    return 1
}
win=""
dopus_cmd "+ScanDir $(aros_path "$I")/ NEW MODE=ICON SHOWALL"
wait_until "$(scaled 30)" new_lister
new_lister
r=1 found=""
if [[ -n $win ]]; then
    wait_screen 60 2
    xwd -root -silent 2>/dev/null | xwdtopnm > "$S" 2>/dev/null
    found=$(python3 "$T/pictures.py" find "$S" "$PICTURES/icon.png" "$wx" "$wy" $((wx + ww)) $((wy + wh)) 0)
    read -r x y opaque worst clear colours part worst_part <<< "$found"
    [[ $x != not && $worst == 0 && $colours == 1 && $worst_part -le 1 ]] && r=0
    xd mousemove $((wx + 16)) $((wy + 16)) click 1; pause 2
fi
step "a lister in icon mode shows a PNG icon in full colour" $r "(${found:-no lister})"

finish gui-images
