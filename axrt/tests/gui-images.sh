#!/usr/bin/env bash
# gui-images.sh: pictures in the toolbar, Show and a lister. run-tests.sh puts
# the pictures of pictures.py into the lister toolbar before DOpus starts: a
# PNG with an alpha channel, a JPEG and a PNG icon (.info). Each must show in
# full colour, its transparent pixels showing the toolbar under it and the
# partly transparent ones blended with it. Then Show opens a window with the
# PNG, the JPEG and an IFF ILBM from dialog-ilbm.c.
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

show_window() {
    local w
    for w in $(xd search --onlyvisible --name 'Image Viewer$' 2>/dev/null); do
        xprop -id "$w" WM_CLASS | grep -q '"dopus-dialog"' && echo "$w" && return 0
    done
    return 1
}
no_show() { ! show_window > /dev/null; }

# The 96 by 96 ILBM has four coloured quadrants. Check the visible scale
# by counting the solid pixels of these colours in the window.
ilbm_size() {
    local shot=$TEST_WORK/ilbm.xwd WIDTH HEIGHT side
    eval "$(window_shell "$viewer")"
    [[ -n $WIDTH && -n $HEIGHT ]] && xwd -id "$viewer" -silent > "$shot" || return 1
    pixels=$("$XWDLINES" "$shot" 0 0 "$WIDTH" "$HEIGHT" hist |
        awk '/^(e6283c|14c828|1428e6|ffe61e) / { n += $2 } END { print n+0 }')
    size="$WIDTH $HEIGHT"
    side=$((WIDTH < HEIGHT ? WIDTH : HEIGHT))
    case $1 in
        initial) ((WIDTH >= 96 && WIDTH <= 128 && HEIGHT >= 96 && HEIGHT <= 180 && pixels == 96 * 96)) ;;
        actual) ((pixels == 96 * 96)) ;;
        larger) ((pixels == 120 * 120)) ;;
        fit) ((pixels > 96 * 96 && pixels > (side - 80) * (side - 80))) ;;
        full) [[ $size == "$screen" ]] && ((pixels > side * side * 4 / 5)) ;;
        restored) [[ $size == "$normal" ]] && ((pixels == 96 * 96)) ;;
    esac
}
ilbm_keys() {
    local normal="480 360" screen pixels size key mode
    screen=$(xd getdisplaygeometry)
    ilbm_size initial
    step "the ILBM window starts at the image size plus its toolbar" $? "($size, $pixels solid pixels)"
    xd key plus && wait_until "$(scaled 5)" ilbm_size larger &&
        xd key minus && wait_until "$(scaled 5)" ilbm_size initial
    step "zoom resizes a small window to keep the picture visible" $? "($size, $pixels solid pixels)"
    # Once sized by hand the window must keep its size across zooms.
    xd windowsize "$viewer" 480 360 && wait_until "$(scaled 5)" ilbm_size restored
    step "resizing the ILBM window keeps the picture at 1:1" $? "($size, $pixels solid pixels)"
    for key in plus minus f 1 F11 Escape; do
        case $key in
            plus) mode=larger ;;
            minus|1) mode=actual ;;
            f) mode=fit ;;
            F11) mode=full ;;
            Escape) mode=restored ;;
        esac
        xd key "$key" && wait_until "$(scaled 5)" ilbm_size "$mode" && [[ $mode == full || $size == "$normal" ]]
        step "ILBM viewer key $key shows the image at $mode size" $? "($size, $pixels solid pixels)"
    done
}

# Show starts at 1:1, including the alpha channel when present.
for pic in "alpha.png alpha.png 0 PNG" "photo.jpg photo-decoded.ppm 3 JPEG" "picture.ilbm picture.ppm 0 ILBM"; do
    read -r file expect tol what <<< "$pic"
    dopus_cmd "+Show $(aros_path "$PICTURES/$file")"
    r=1 found=""
    if wait_until "$(scaled 20)" show_window; then
        pause 1
        viewer=$(show_window)
        eval "$(window_shell "$viewer")"
        xwd -id "$viewer" -silent 2>/dev/null | xwdtopnm > "$S" 2>/dev/null
        found=$(python3 "$T/pictures.py" find "$S" "$PICTURES/$expect" 0 0 "$WIDTH" "$HEIGHT" "$tol")
        read -r x y opaque worst clear colours part worst_part <<< "$found"
        [[ $x != not && -n $worst && $worst -le $tol && ($clear == 0 || $colours == 1) && $worst_part -le 1 ]] && r=0
        if wait_until "$(scaled 5)" focus_gtk_window "$viewer"; then
            if [[ $what == ILBM ]]; then ilbm_keys; fi
            xd key Escape
        else
            r=1
        fi
        wait_until "$(scaled 10)" no_show || r=1
        pause 1
    fi
    step "Show opens a window with the $what" $r "(${found:-no window})"
done

# A file with a PNG icon of its own (.info) in a lister in icon mode: full
# colour, transparent around it
I=$TEST_WORK/pngicon
rm -rf "$I"; mkdir -p "$I"; echo text > "$I/note"; cp "$PICTURES/icon.png" "$I/note.info"
# The standalone Alpha.info is read after the files with icons of their own.
# Its name still puts it before Zulu on screen. Coloured .info files of equal
# dimensions let us read their row and column from the lister window.
theme_images=${XDG_DATA_DIRS%%:*}/icons/hicolor/48x48/mimetypes
cp "$theme_images/text-x-generic.png" "$I/Alpha.info"
touch "$I/Zulu"; cp "$theme_images/image-x-generic.png" "$I/Zulu.info"
before=$(xd search --onlyvisible --name "" 2>/dev/null | sort)
new_lister() {
    local w X Y WIDTH HEIGHT SCREEN WINDOW
    for w in $(xd search --onlyvisible --name "" 2>/dev/null | sort); do
        grep -qx "$w" <<< "$before" && continue
        eval "$(window_shell "$w")"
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
icon_order() {
    local shot=$TEST_WORK/icon-order.xwd observed
    [[ -n $win ]] && xwd -id "$win" -silent > "$shot" || return 1
    observed=$(python3 "$T/theme.py" count "$shot" |
        awk '$2 > 500 && ($1 == "text-x-generic" || $1 == "application-x-executable" || $1 == "image-x-generic")' |
        sort -k4,4n -k3,3n | cut -d' ' -f1 | paste -sd' ' -)
    [[ $observed == "$1" ]]
}
r=1 found=""
if [[ -n $win ]]; then
    wait_screen 60 2
    xwd -root -silent 2>/dev/null | xwdtopnm > "$S" 2>/dev/null
    found=$(python3 "$T/pictures.py" find "$S" "$PICTURES/icon.png" "$wx" "$wy" $((wx + ww)) $((wy + wh)) 0)
    read -r x y opaque worst clear colours part worst_part <<< "$found"
    [[ $x != not && $worst == 0 && $colours == 1 && $worst_part -le 1 ]] && r=0
fi
step "a lister in icon mode shows a PNG icon in full colour" $r "(${found:-no lister})"
wait_until "$(scaled 12)" icon_order "text-x-generic image-x-generic"
step "standalone and paired icons are arranged by name" $?
cp "$theme_images/application-x-executable.png" "$I/middle.info" &&
    wait_until "$(scaled 20)" icon_order "text-x-generic application-x-executable image-x-generic"
step "an icon added to the open directory appears in name order" $?
if [[ -n $win ]]; then
    xd mousemove $((wx + 16)) $((wy + 16)) click 1; pause 2
fi

finish gui-images
