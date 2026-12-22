#!/usr/bin/env bash
# Preview a movie with audio and a still image in the same name lister.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/preview
mkdir -p "$W"
ffmpeg -v error -nostdin -y -f lavfi -i 'color=red:size=320x180:rate=10:duration=1' \
    -f lavfi -i 'color=blue:size=320x180:rate=10:duration=1' -f lavfi -i 'sine=d=2' \
    -filter_complex '[0][1]concat=n=2:v=1:a=0' -c:v libx264 -threads 1 -c:a aac "$W/Coast.mp4" || exit 1
printf 'P6\n2 1\n255\n\040\310\040\040\310\040' > "$W/Lake.ppm"
printf 'First line\nSecond line\n' > "$W/Notes.txt"
goto_dir left "$W" || exit 1
read -r w _ <<< "$(lister_window left)"
eval "$(window_shell "$w")"
original_width=$WIDTH original_height=$HEIGHT
# Only the preview contains these colours. Sample away from control icons.
movie_pixel() {
    local rgb
    rgb=$(pixel "$1" "$2")
    case $3 in
        red) [[ $rgb == f?0?0? ]] ;;
        blue) [[ $rgb == 0?0?f? ]] ;;
        green) [[ $rgb == 20c820 ]] ;;
        blank) [[ $rgb == ffffff ]] ;;
        video) [[ $rgb == f?0?0? || $rgb == 0?0?f? ]] ;;
    esac
}
expect_pixel() { wait_until "$(scaled 5)" movie_pixel "$@"; }
toggle_preview() { local X Y WIDTH HEIGHT; gtk_env_keys alt+v alt+u; }
# A writer keeps a file open in the same drawer as the playing video.
menu_during_write() (
    local before writer
    (for ((i = 0; i < 80; ++i)); do printf x; sleep 0.05; done) >> "$W/Notes.txt" &
    writer=$!
    trap 'wait "$writer"' EXIT
    sleep 0.3
    before=$(windows_now)
    xd mousemove "$LIST_X" "$ROW1" click 3
    for ((i = 0; i < 40; ++i)); do
        if [[ -n $(new_windows "$before") ]]; then
            xd key Escape
            kill -0 "$writer"
            return
        fi
        sleep 0.04
    done
    return 1
)
xd windowraise "$w" windowsize "$w" 930 645
pause 1
eval "$(window_shell "$w")"
cx=$((X + 735)) cy=$((Y + 205))
click_row "$ROW1"
r=1
expect_pixel "$cx" "$cy" red && expect_pixel "$cx" "$cy" blue && r=0
step "a selected MP4 with sound plays both colours in the lister" $r
if ((r == 0)); then
    xd mousemove "$cx" "$cy" click 1
    pause 0.6
    frame=$(pixel "$cx" "$cy")
    pause 1
    [[ $frame == "$(pixel "$cx" "$cy")" ]] && movie_pixel "$cx" "$cy" video
    step "clicking the movie pauses playback" $?
    xd mousemove $((X + 756)) $((Y + 300)) click 1
    expect_pixel "$cx" "$cy" red
    step "seeking into the first second shows the red frame" $?
    xd mousemove "$cx" "$cy" click 1
    expect_pixel "$cx" "$cy" blue
    step "resuming reaches the blue frame again" $?
    menu_during_write
    step "a file menu opens during playback and continuous writes" $?
    click_row "$ROW2"
    expect_pixel "$cx" $((Y + 575)) green && expect_pixel "$cx" "$cy" video
    step "the second selection has its own image below the video" $?
    xd mousemove "$cx" "$cy" click --repeat 6 5
    expect_pixel "$cx" $((Y + 300)) green
    step "the wheel over Preview scrolls the selected files" $?
    click_row "$ROW1"
    expect_pixel "$cx" "$cy" green
    step "deselecting the movie leaves only the image" $?
    toggle_preview && expect_pixel "$cx" "$cy" blank
    step "Use hides the preview in an open lister" $?
    toggle_preview && expect_pixel "$cx" "$cy" green
    step "Use restores the same selection" $?
    # The GTK scrollbar theme changes the width of the window border.
    for ((split = X + 572; split <= X + 582; ++split)); do
        [[ $(pixel "$split" "$cy") == b7bcc0 ]] && break
    done
    xd mousemove "$split" "$cy" mousedown 1
    pause 0.3
    xd mousemove $((X + 500)) "$cy" mouseup 1
    expect_pixel $((X + 537)) "$cy" green
    step "dragging the divider widens the preview" $?
    click_row "$ROW2"
    expect_pixel "$cx" "$cy" blank
    step "deselecting the last entry removes Preview" $?
else
    click_row "$ROW1"
fi
xd windowsize "$w" "$original_width" "$original_height"
pause 1
if ((r == 0)); then
    eval "$(window_shell "$w")"
    click_row "$ROW2"
    cx=$((X + WIDTH - 90))
    movie_pixel "$cx" "$cy" blank
    step "a narrow lister keeps its columns" $?
    xd mousemove $((X + WIDTH - 34)) $((Y + 84)) click 1
    expect_pixel "$cx" "$cy" green
    step "the header button opens the preview in a narrow lister" $?
    xd mousemove $((X + WIDTH - 34)) $((Y + 84)) click 1
    expect_pixel "$cx" "$cy" blank
    step "the header button collapses the preview" $?
    click_row "$ROW2"
fi
finish preview
