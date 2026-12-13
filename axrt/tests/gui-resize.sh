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
    finish gui-resize
    exit
fi

# A window manager resizes the X window at once during a drag of the size
# gadget, up to 25 times a second, and Intuition and the lister follow.
# Screen dumps taken during the drag: no column or row of the window is all
# white (a window the X server cleared) or all black (a strip of the pixmap
# nothing drew into), and the bottom of the window holds no more black lines
# than at rest (the border of the path field left at earlier places). The
# lister shows its own title soon after the release.
thread_ticks() {
    local t
    for t in /proc/"$DOPUS_PID"/task/*; do
        [[ $(< "$t/comm") == "$1" ]] && awk '{ print $14 + $15 }' "$t/stat" && return
    done
    echo 0
}
# live_dump <window> <file>: a dump of the screen and "<file> X Y W H", the
# part of the window that was there before and after it
live_dump() {
    local g1 g2
    g1=$(window_shell "$1" | cut -d= -f2 | tr '\n' ' ')
    xwd -root -silent > "$2"
    g2=$(window_shell "$1" | cut -d= -f2 | tr '\n' ' ')
    read -r _ x y w1 h1 _ _ _ w2 h2 <<< "$g1 $g2"
    echo "$2 $x $y $((w1 < w2 ? w1 : w2)) $((h1 < h2 ? h1 : h2))"
}
# live_lines <file> <x> <y> <w> <h>: black lines in the bottom 100 rows
live_lines() { "$XWDLINES" "$1" $(($2 + 4)) $(($3 + $5 - 100)) $(($4 - 8)) 100 rules | wc -l; }
live_resize() (
    local target=$1 rx ry i k phase title rest flat lines grown=0 bad=0 dumps=()
    local file x y w h
    eval "$(window_shell "$target")"
    rx=$((X + WIDTH - 5)); ry=$((Y + HEIGHT - 5))
    title=$(xd getwindowname "$target")
    xd mousemove "$rx" "$ry"; pause 0.5
    xd mousedown 1; sleep 0.3
    trap 'xd mouseup 1' EXIT
    # out, in, out and in again by 160 x 120 pixels in steps of 4 x 3 every
    # 10 ms; two dumps in each of the first three
    for phase in 1 2 3 4; do
        for ((i = 1; i <= 40; i++)); do
            k=$((phase % 2 ? i : 40 - i))
            xd mousemove $((rx + k * 4)) $((ry + k * 3)); sleep 0.01
            if ((phase < 4 && (i == 15 || i == 30))); then
                dumps+=("$(live_dump "$target" "$TEST_WORK/live-$phase-$i.xwd")")
            fi
        done
    done
    xd mouseup 1; trap - EXIT
    wait_until "$(scaled 2)" resize_title_is "$target" "$title" ||
        { echo "the title 2 s after the release: $(xd getwindowname "$target")"; bad=1; }
    pause 1
    read -r file x y w h <<< "$(live_dump "$target" "$TEST_WORK/live-rest.xwd")"
    rest=$(live_lines "$file" "$x" "$y" "$w" "$h")
    flat=$("$XWDLINES" "$file" "$x" "$y" "$w" "$h" flat)
    echo "at rest: ${w}x$h, $rest black lines at the bottom, flat columns and rows $flat"
    [[ $flat == "0 0" && $rest -gt 0 ]] || bad=1
    for i in "${dumps[@]}"; do
        read -r file x y w h <<< "$i"
        ((w > WIDTH + 20)) && grown=1
        flat=$("$XWDLINES" "$file" "$x" "$y" "$w" "$h" flat)
        lines=$(live_lines "$file" "$x" "$y" "$w" "$h")
        echo "${file##*/}: ${w}x$h, flat columns and rows $flat, $lines black lines at the bottom"
        if [[ $flat != "0 0" ]] || ((lines > rest)); then
            bad=1
            [[ -n ${SHOT_DIR:-} ]] && mkdir -p "$SHOT_DIR" &&
                xwdtopnm "$file" 2>/dev/null | pnmtopng > "$SHOT_DIR/gui-resize-${file##*/}.png" 2>/dev/null
        fi
    done
    ((grown)) || { echo "the window did not grow during the drag"; bad=1; }
    rm -f "$TEST_WORK"/live-*.xwd
    return "$bad"
)

# With DOpus stopped the window manager resizes the X window, so what the
# screen shows comes from the X server alone: the old part of the window
# keeps its pixels and the new strip has one colour, the background of the
# window, not white. 60 more sizes queue up meanwhile. After SIGCONT
# Intuition handles the last of them, not a frame redraw for each, so
# input.device stays below 10 ticks of 10 ms (about 30 without that).
dump_part() { xwdtopnm "$1" 2>/dev/null | pnmcut -left "$2" -top "$3" -width "$4" -height "$5" 2>/dev/null | md5sum; }
held_resize() (
    local target=$1 i old new right bottom ticks bad=0
    eval "$(window_shell "$target")"
    xwd -root -silent > "$TEST_WORK/held-0.xwd"
    ticks=$(thread_ticks input.device)
    kill -STOP "$DOPUS_PID" || return 1
    trap 'kill -CONT "$DOPUS_PID"' EXIT
    xd windowsize --sync "$target" $((WIDTH + 40)) $((HEIGHT + 30))
    xwd -root -silent > "$TEST_WORK/held-1.xwd"
    for ((i = 1; i <= 60; i++)); do
        xd windowsize "$target" $((WIDTH + 40 + i % 2)) $((HEIGHT + 30))
    done
    xd windowsize --sync "$target" "$WIDTH" "$HEIGHT"
    kill -CONT "$DOPUS_PID"; trap - EXIT
    old=$(dump_part "$TEST_WORK/held-0.xwd" "$X" "$Y" "$WIDTH" "$HEIGHT")
    new=$(dump_part "$TEST_WORK/held-1.xwd" "$X" "$Y" "$WIDTH" "$HEIGHT")
    right=$("$XWDLINES" "$TEST_WORK/held-1.xwd" $((X + WIDTH)) "$Y" 40 $((HEIGHT + 30)) hist | tr '\n' ' ')
    bottom=$("$XWDLINES" "$TEST_WORK/held-1.xwd" "$X" $((Y + HEIGHT)) "$WIDTH" 30 hist | tr '\n' ' ')
    echo "stopped: the old part $([[ $old == "$new" ]] && echo kept || echo changed), new strips: right $right, bottom $bottom"
    [[ $old == "$new" ]] || bad=1
    [[ $right =~ ^[0-9a-f]{6}\ [0-9]+\ $ && $bottom =~ ^[0-9a-f]{6}\ [0-9]+\ $ &&
       ${right%% *} == "${bottom%% *}" && ${right%% *} != ffffff ]] || bad=1
    wait_screen "$(scaled 10)" 1
    ticks=$(($(thread_ticks input.device) - ticks))
    echo "input.device: $ticks ticks for the queued sizes"
    [[ $GUI_WAIT != 1 ]] || ((ticks < 10)) || bad=1
    rm -f "$TEST_WORK"/held-*.xwd
    return "$bad"
)

before=$(lister_ids)
dopus_cmd "+ScanDir ROOT:usr/bin NEW"
wait_screen "$(scaled 20)" 2
r=1
live=$(comm -13 <(echo "$before") <(lister_ids) | head -n 1)
[[ -n $live ]] && live_resize "$live" && r=0
step "a drag of the size gadget leaves no white, black or path field artifacts" $r
r=1
[[ -n $live ]] && held_resize "$live" && r=0
step "a stopped DOpus keeps its pixels in the X window, the new strip in the background colour, and handles queued sizes once" $r
close_new_listers "$before"
finish gui-resize
