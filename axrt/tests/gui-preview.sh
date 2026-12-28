#!/usr/bin/env bash
# Preview a movie with audio and a still image in the same name lister.
# The same files, and a drawer, in an LHA and a 7z archive.
# Last, Move takes a drawer whose size Preview is still counting.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/preview
mkdir -p "$W/Folder/Nested"
printf 'abc' > "$W/Folder/Top"
printf 'more' > "$W/Folder/Nested/Inside"
truncate -s 1M "$W/Folder/Nested/progress-"{1..32} || exit 1
mkfifo "$W/Pipe.mp4" || exit 1
ffmpeg -v error -nostdin -y -f lavfi -i 'color=red:size=320x180:rate=10:duration=1' \
    -f lavfi -i 'color=blue:size=320x180:rate=10:duration=1' -f lavfi -i 'sine=d=2' \
    -filter_complex '[0][1]concat=n=2:v=1:a=0' -c:v libx264 -threads 1 -c:a aac "$W/Coast.mp4" || exit 1
printf 'P6\n2 1\n255\n\040\310\040\040\310\040' > "$W/Lake.ppm"
printf 'First line\nSecond line\n' > "$W/Notes.txt"
printf '\000\377\000' > "$W/Unknown.bin"
chmod 0755 "$W/Folder" || exit 1
chmod 7640 "$W/Notes.txt" || exit 1
goto_dir left "$W" || exit 1
rows=$(listing)
grep -Eq '^Folder +.*rwxr-xr-x$' <<< "$rows" && grep -Eq '^Notes[.]txt +.*rwSr-S--T$' <<< "$rows"
step "the lister shows Linux folder permissions and special mode bits" $?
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
        folder) [[ $rgb == ffce62 ]] ;;
        blank) [[ $rgb == ffffff ]] ;;
        video) [[ $rgb == f?0?0? || $rgb == 0?0?f? ]] ;;
    esac
}
expect_pixel() { wait_until "$(scaled 5)" movie_pixel "$@"; }
toggle_preview() { local X Y WIDTH HEIGHT; gtk_env_keys alt+v alt+u; }
# The right edge of a title is black, followed by the next box's white edge.
title_edge() {
    screen_part "$1" $((ROW1 - 20)) "$2" 1 | pamdepth 255 2>/dev/null |
        tail -c "$((3 * $2))" | od -An -v -tu1 -w3 |
        awk -v x="$1" 'dark && $1+$2+$3==765 { print x+NR-2; exit } { dark=($1+$2+$3==0) }'
}
shrink_access() {
    local from=$1 to=$2 y=$((ROW1 - 15))
    [[ -n $from ]] || return 1
    xd mousemove "$from" "$y" mousedown 1
    pause 0.3
    xd mousemove "$to" "$y"
    pause 0.3
    xd mouseup 1
    pause 0.5
    edge=$(title_edge "$to" 9)
    [[ -n $edge ]]
}
# A writer keeps a file open in the same drawer as the playing video.
menu_during_write() (
    local before writer
    (for ((i = 0; i < 80; ++i)); do printf x; sleep 0.05; done) >> "$W/Notes.txt" &
    writer=$!
    trap 'wait "$writer"' EXIT
    sleep 0.3
    before=$(windows_now)
    xd mousemove "$LIST_X" "$movie" click 3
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
# Bytes added to the paused movie leave its frame alone while the lister
# follows the size: a new start would play red, then blue
movie_grows() (
    local frame i writer size
    size=$(stat -c %s "$W/Coast.mp4")
    xd mousemove "$cx" "$cy" click 1
    pause 0.6
    frame=$(pixel "$cx" "$cy")
    movie_pixel "$cx" "$cy" video || exit 1
    (for ((i = 0; i < 100; ++i)); do printf '\0'; sleep 0.05; done) >> "$W/Coast.mp4" &
    writer=$!
    trap 'wait "$writer"; truncate -s "$size" "$W/Coast.mp4"' EXIT
    for ((i = 0; i < 16; ++i)); do
        sleep 0.2
        [[ $(pixel "$cx" "$cy") == "$frame" ]] || exit 1
    done
    kill -0 "$writer"
)
xd windowraise "$w" windowsize "$w" 930 645
pause 1
eval "$(window_shell "$w")"
cx=$((X + 735)) cy=$((Y + 205))
folder=$ROW1 movie=$ROW2 photo=$ROW3 pipe=$((ROW4 + ROW_STEP))
unknown=$((pipe + ROW_STEP))
# Include the header and scroll track, excluding the window border that
# changes colour when the Environment editor takes focus.
panel_hash() { screen_part $((X + 590)) $((Y + 82)) 308 500 | md5sum; }
empty_panel_visible() { [[ $(panel_hash) == "$empty_panel" ]]; }
# Look for the dark lettering of No preview in the otherwise empty centre.
status_text() {
    screen_part $(($1 - 65)) $(($2 - 30)) 130 60 | ppmtopgm 2>/dev/null |
        pamdepth 255 2>/dev/null | tail -c 7800 | od -An -v -tu1 |
        awk '{for(i=1;i<=NF;i++) if ($i < 160) ++n} END {exit !(n > 30)}'
}
# slow_helper: until restore_helper, the test copy of the helper reads
# metadata slowly (preview-remote.c)
preview_helper=$RUN_DIR/DOpus5/dopus-preview
slow_helper() {
    local probe=$TEST_WORK/preview-remote.so
    local -a gio_flags
    read -r -a gio_flags <<< "$(pkg-config --cflags --libs gio-2.0)"
    if [[ ! -e $probe ]]; then
        gcc -O2 -Wall -shared -fPIC "$(dirname "${BASH_SOURCE[0]}")/preview-remote.c" \
            "${gio_flags[@]}" -o "$probe" || return 1
    fi
    [[ ! -e $preview_helper.real ]] && mv "$preview_helper" "$preview_helper.real" || return 1
    printf '#!/bin/bash\nexport LD_PRELOAD=%q\nexec %q "$@"\n' "$probe" "$preview_helper.real" \
        > "$preview_helper" && chmod +x "$preview_helper" || { restore_helper; return 1; }
}
restore_helper() { mv -f "$preview_helper.real" "$preview_helper"; }
# Once the counts are visible, only the Size value should receive X11
# drawing requests.
folder_progress() (
    local damage=$TEST_WORK/preview-damage.txt steady=$TEST_WORK/preview-steady.txt
    slow_helper || exit 1
    trap restore_helper EXIT
    click_row "$folder"
    expect_pixel "$cx" $((cy + 25)) folder || exit 1
    sleep 0.8
    "$DAMAGE_WATCH" "$w" 1.6 580 90 325 470 > "$damage" || exit 1
    awk '$1 == "rect" { if ($2 < 680 || $3 < 328 || $3+$5 > 357) bad++; else size++ }
         END {exit !(size && !bad)}' "$damage" || exit 1
    # The remaining files now add one byte each. The displayed MB stay the same.
    truncate -s 1 "$W/Folder/Nested"/progress-* || exit 1
    sleep 0.7
    "$DAMAGE_WATCH" "$w" 1.2 580 90 325 470 > "$steady" || exit 1
    grep -qx 'damage 0' "$steady"
)
empty_panel=$(panel_hash)
column_end=$(title_edge $((X + 565)) 20)
[[ -n $column_end ]] && status_text "$cx" $((Y + 345))
step "Preview is already present with No preview before selection" $?
folder_progress
step "folder size updates leave the icon, labels and unchanged values untouched" $?
expect_pixel "$cx" $((cy + 25)) folder && wait_until "$(scaled 5)" status_text "$cx" $((Y + 335)) &&
    [[ $(title_edge $((X + 565)) 20) == "$column_end" ]]
step "a folder shows its icon and details without moving the columns" $?
click_row "$photo"
expect_pixel "$cx" $((Y + 575)) green && movie_pixel "$cx" $((cy + 25)) folder
step "the next selected image appears below the folder" $?
click_row "$folder"
expect_pixel "$cx" "$cy" green && [[ $(title_edge $((X + 565)) 20) == "$column_end" ]]
step "deselecting the folder leaves the image at the top" $?
image_panel=$(panel_hash)
click_row "$pipe"
pause 0.6
[[ $(panel_hash) == "$image_panel" ]]
step "a named pipe adds no preview section" $?
click_row "$photo"
pause 0.6
empty_panel_visible
step "deselecting the last regular file restores the empty panel" $?
click_row "$pipe"
click_row "$unknown"
wait_until "$(scaled 5)" status_text "$cx" "$cy"
step "an unsupported file shows No preview in its section" $?
# Keep deselection outside the double-click interval of the filetype sniffer.
pause 0.6
click_row "$unknown"

# The same files in archives: the reader of XAD for LHA and libarchive for 7z
# hand Preview the contents. The lister keeps its window and panel.
P=$TEST_WORK/preview-packs
mkdir -p "$P/source/Drawer/Nested" "$P/lha" "$P/7z" "$P/locked"
printf 'abc' > "$P/source/Drawer/Top"
head -c 70000 /dev/zero > "$P/source/Drawer/Nested/Inside"
cp "$W/Coast.mp4" "$W/Lake.ppm" "$P/source/"
python3 "$(dirname "${BASH_SOURCE[0]}")/lha.py" --root "$P/source" "$P/lha/pack.lha" \
    "$P/source"/*.* "$P/source/Drawer/Top" "$P/source/Drawer/Nested/Inside"
bsdtar -a -cf "$P/7z/pack.7z" -C "$P/source" Drawer Coast.mp4 Lake.ppm
bsdtar --options zip:encryption=aes256 --passphrase 'Sekret 1' -a -cf "$P/locked/pack.zip" -C "$P/source" Lake.ppm
# The values of Files, Folders and Size
folder_values() { screen_part $((X + 690)) $((Y + 290)) 200 65 | md5sum; }
same_values() { [[ $(folder_values) == "$on_disk" ]]; }
# goto_dir finds the left lister by its narrow size
wide_goto() {
    xd windowsize "$w" "$original_width" "$original_height"; pause 1
    goto_dir left "$1" || return 1
    xd windowsize "$w" 930 645; pause 1
}
windows_preview() (
    local dir=$TEST_WORK/preview-windows wine=${TEST_WORK%/files}/bin/wine
    local file=$dir/01-installer-of-the-application-for-windows-2026-setup.exe
    local shot=$TEST_WORK/preview-exe.xwd last
    mkdir -p "$dir" && preview_exe "$file" dib && preview_exe "$dir/02-other.EXE" png || exit 1
    if ! command -v wine >/dev/null; then
        mkdir -p "$dir-off" && preview_exe "$dir-off/no-wine.exe" dib && wide_goto "$dir-off" || exit 1
        click_row "$ROW1"
        wait_until "$(scaled 5)" status_text "$cx" "$cy" && ! movie_pixel "$cx" "$cy" green || exit 1
    fi
    preview_wine "$wine" || exit 1
    trap 'rm -f "$wine"' EXIT
    wide_goto "$dir" && wait_until "$(scaled 10)" exe_rows "$w" 6 $((ROW1 - Y - 4)) 12 || exit 1
    click_row "$ROW1"
    expect_pixel "$cx" "$cy" green && xwd -silent -id "$w" > "$shot" &&
        wrapped_type "$shot" 590 290 185 && [[ ! -e $TEST_WORK/preview-wine.log ]] || exit 1
    # Click the end of the wrapped path, below its first two lines.
    last=$("$XWDLINES" "$shot" 688 310 190 195 pos | awk '$2-$1 >= 4 {n++; y=$1} END {if(n >= 7) print y}')
    [[ -n $last ]] || exit 1
    xd mousemove $((X + 700)) $((Y + last + 2)) click 1
    copied_path() { [[ $(timeout 3 "$CLIPBOARD_PEER" read) == "$file" ]]; }
    wait_until "$(scaled 5)" copied_path
)
windows_preview
step "Preview shows a Windows bitmap icon without starting Wine, wraps Type and copies the full path. The list shows both EXE icons" $?

open_pack() {
    wide_goto "$P/$1" || return 1
    xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 100 1
    in_pack() { [[ $(xd getwindowname "$w") == "XADopus: $pack_name."* ]]; }
    wait_until "$(scaled 15)" in_pack && wait_screen "$(scaled 10)" 1
}
leave_pack() {
    out_of_pack() { ! in_pack; }
    xd mousemove $((X + 18)) $((Y + 62)) click 1    # Parent of the tool bar
    wait_until "$(scaled 10)" out_of_pack
}
wide_goto "$P/source" && click_row "$ROW1"
expect_pixel "$cx" $((cy + 25)) folder && pause 1
on_disk=$(folder_values)
pack_name=pack
for pack in lha 7z; do
    r=1
    if open_pack "$pack"; then
        click_row "$ROW3"
        expect_pixel "$cx" "$cy" green && r=0
        step "$pack: a selected image of the archive appears in Preview" $r
        pause 0.6    # no double click
        click_row "$ROW3" "$ROW2"
        expect_pixel "$cx" "$cy" red && expect_pixel "$cx" "$cy" blue
        step "$pack: a selected movie of the archive plays" $?
        pause 0.6
        click_row "$ROW2" "$ROW1"
        expect_pixel "$cx" $((cy + 25)) folder && wait_until "$(scaled 5)" same_values
        step "$pack: a drawer of the archive has the counts and size it has on the disk" $?
        leave_pack
    else
        step "$pack: the archive opens in the lister" 1
    fi
done
blocked_pack() (
    local pack_name=never
    mkdir -p "$P/blocked" && cp "$P/7z/pack.7z" "$P/blocked/never.7z" || exit 1
    slow_helper || exit 1
    trap restore_helper EXIT
    open_pack blocked || exit 1
    trap 'leave_pack; restore_helper' EXIT
    click_row "$ROW3"
    wait_until "$(scaled 5)" status_text "$cx" "$cy" || exit 1
    pause 0.6
    click_row "$ROW3" "$ROW1"
    expect_pixel "$cx" $((cy + 25)) folder || exit 1
    pause 1
    ! same_values
)
blocked_pack
step "the filesystem of the archive can prohibit both entry previews and drawer counts" $?
open_pack locked && click_row "$ROW1" && wait_until "$(scaled 5)" status_text "$cx" "$cy" && no_dialog
step "an encrypted entry shows No preview, without a question about a password" $?
no_dialog || xd key Escape
leave_pack
wide_goto "$W"

click_row "$photo"
expect_pixel "$cx" "$cy" green && shrink_access "$(title_edge $((X + 565)) 20)" $((X + 460))
step "the last column shrinks with Preview open" $?
toggle_preview && expect_pixel "$cx" "$cy" blank && [[ -n $edge && $(title_edge "$edge" 2) == "$edge" ]] &&
    shrink_access "$edge" $((X + 420))
step "Access keeps its width and can shrink again without Preview" $?
if [[ -n $edge ]]; then
    xd mousemove "$edge" $((ROW1 - 15)) click --repeat 2 --delay 100 1
    pause 0.6
    [[ -z $(title_edge $((X + 420)) 56) ]]
    step "double-clicking the last separator restores automatic width" $?
fi
click_row "$photo"
toggle_preview && wait_until "$(scaled 5)" empty_panel_visible
step "Use restores the empty preview" $?
click_row "$movie"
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
    movie_grows
    step "a paused movie keeps its frame while a program adds to its file" $?
    # The read after the last write starts the preview of the changed file
    # again, from the top
    pause 2
    click_row "$photo"
    expect_pixel "$cx" $((Y + 575)) green && expect_pixel "$cx" "$cy" video
    step "the second selection has its own image below the video" $?
    xd mousemove "$cx" "$cy" click --repeat 6 5
    expect_pixel "$cx" $((Y + 300)) green
    step "the wheel over Preview scrolls the selected files" $?
    click_row "$movie"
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
    click_row "$photo"
    expect_pixel "$cx" "$cy" blank && status_text $((X + 700)) $((Y + 345)) &&
        [[ $(pixel $((X + 501)) "$cy") == b7bcc0 ]]
    step "deselecting the last entry keeps the wider panel and divider" $?
else
    click_row "$movie"
fi
xd windowsize "$w" "$original_width" "$original_height"
pause 1
if ((r == 0)); then
    eval "$(window_shell "$w")"
    click_row "$photo"
    cx=$((X + WIDTH - 90))
    movie_pixel "$cx" "$cy" blank
    step "a narrow lister keeps its columns" $?
    xd mousemove $((X + WIDTH - 34)) $((Y + 84)) click 1
    expect_pixel "$cx" "$cy" green
    step "the header button opens the preview in a narrow lister" $?
    xd mousemove $((X + WIDTH - 34)) $((Y + 84)) click 1
    expect_pixel "$cx" "$cy" blank
    step "the header button collapses the preview" $?
    collapsed=1
    shrink_access "$(title_edge $((X + WIDTH - 54)) 18)" $((X + WIDTH - 70))
    step "the last separator stays accessible beside the collapsed preview" $?
    click_row "$photo"
fi
# Move of a drawer that Preview is still counting: the tree goes whole by a
# rename, with no requester, and the lister drops it. Before, Move then
# entered the drawer at its old place and asked about "object not found".
preview_move() (
    local m=$TEST_WORK/preview-move rows
    rm -rf "$m"; mkdir -p "$m/src/Moving/Nested" "$m/dst" || exit 1
    truncate -s 1M "$m/src/Moving/Nested/progress-"{1..40} || exit 1
    slow_helper || exit 1
    trap restore_helper EXIT
    goto_dir left "$m/src" || exit 1
    header() { [[ -z ${collapsed-} ]] || xd mousemove $((X + WIDTH - 34)) $((Y + 84)) click 1; }
    header
    click_row "$ROW1"
    counting() { pgrep -f "dopus-preview[.]real $m/src/Moving" > /dev/null; }
    moved() { [[ -d $m/dst/Moving/Nested && ! -e $m/src/Moving ]]; }
    wait_until "$(scaled 5)" counting && remote_cmd "Move TO $(aros_path "$m/dst")" &&
        wait_until "$(scaled 10)" moved || exit 1
    if wait_until "$(scaled 3)" has_dialog; then
        focus_gtk_window "$(dialog_window)" && xd key Escape
        exit 1
    fi
    rows=$(listing) && ! grep -q '^Moving' <<< "$rows" && header
)
preview_move
step "Move takes a drawer Preview is still counting, with no requester" $?
finish preview
