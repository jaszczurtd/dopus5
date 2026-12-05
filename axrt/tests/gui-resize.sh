#!/usr/bin/env bash
# The size gadget changes the window under a WM and an outline without it.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
folder=$TEST_WORK/resize-title
mkdir -p "$folder"
r=1
if goto_dir left "$folder"; then
    read -r w _ <<< "$(lister_window left)"
    check_resize_title "$w" gadget && r=0
fi
step "the size gadget shows both live dimensions until release" $r
# The XOR frame touches the top edge of the window. After cancellation or a
# return to the original dimensions every pixel on that edge must be restored.
outline_cleanup() (
    local target=$1 gesture=$2 title edge rx ry
    xd windowfocus "$target"
    eval "$(window_shell "$target")"
    rx=$((X + WIDTH - 5)); ry=$((Y + HEIGHT - 5))
    xd mousemove "$rx" "$ry"; pause .3
    title=$(xd getwindowname "$target")
    edge=$(screen_part "$X" "$Y" $((WIDTH + 40)) 5 | md5sum)
    xd mousedown 1; pause .3
    xd mousemove $((rx + 35)) $((ry + 25))
    trap 'xd mouseup 1 mouseup 3' EXIT
    wait_until "$(scaled 4)" resize_title_is "$target" "($((WIDTH + 35)) x $((HEIGHT + 25)))" || {
        echo "$gesture: size while held was $(xd getwindowname "$target")"; return 1
    }
    if [[ $gesture == cancel ]]; then
        xd click 3
    else
        xd mousemove "$rx" "$ry"
        wait_until "$(scaled 4)" resize_title_is "$target" "($WIDTH x $HEIGHT)" || return 1
    fi
    xd mouseup 1; trap - EXIT
    wait_until "$(scaled 4)" resize_title_is "$target" "$title" || {
        echo "$gesture: expected the ordinary title, got $(xd getwindowname "$target")"; return 1
    }
    pause .3
    local after
    after=$(screen_part "$X" "$Y" $((WIDTH + 40)) 5 | md5sum)
    [[ $after == "$edge" ]] || { echo "$gesture: changed edge pixels ($edge, $after), geometry $(window_shell "$target" | tr '\n' ' ')"; return 1; }
)

before=$(lister_ids)
# ScanDir NEW with an empty source directory opens a lister with no path.
dopus_cmd "+ScanDir NEW"
r=1
other=$(comm -13 <(echo "$before") <(lister_ids) | head -n 1)
if [[ -n $other ]]; then
    unrelated_resize "$w" "$other" && r=0
fi
step "a resize while selecting in the other lister keeps the regular title" $r

if [[ -n ${other:-} ]]; then
    r=1
    if [[ -z $(xd getwindowname "$other") ]]; then
        check_resize_title "$other" gadget && r=0
    else
        echo "expected an empty lister title, got $(xd getwindowname "$other")"
    fi
    step "the pathless lister restores its empty title and clears the size drawing" $r
fi
close_new_listers "$before"

if ! xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id'; then
    for gesture in cancel return; do
        r=1; outline_cleanup "$w" "$gesture" && r=0
        step "the $gesture gesture leaves no XOR pixels on the title bar" $r
    done
fi
finish gui-resize
