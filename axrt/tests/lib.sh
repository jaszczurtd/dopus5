# The tests use the variables set here
# shellcheck shell=bash disable=SC2034
# Shared helpers of the GUI tests; the tests source this file.
#
# The tests drive DOpus with xdotool on a 1280x800 screen with the default
# environment of a fresh run directory (prepare-run.sh): the lister on the
# left, the button bank in the middle. The second lister opens on the right;
# its height depends on the space a desktop panel leaves, so the path fields
# come from the window geometry. run-tests.sh sets:
#   DISPLAY      X display DOpus runs on
#   TEST_WORK    work directory for test files (host path)
#   DOPUS_PID    process id of DirectoryOpus (or of Valgrind running it)
#   DOPUS_LOG    output of that process
#   GUI_WAIT     factor for the waits after actions (default 1; larger for
#                sanitizer and Valgrind runs)
#   SHOT_DIR     directory for a screenshot of each failing step (optional)

export LC_ALL=C.UTF-8
: "${TEST_WORK:?TEST_WORK is not set}" "${DOPUS_PID:?DOPUS_PID is not set}"
DOPUS_LOG=${DOPUS_LOG:-/dev/null}
GUI_WAIT=${GUI_WAIT:-1}
fails=0
# shellcheck source=windows.sh
. "$(dirname "${BASH_SOURCE[0]}")/windows.sh"

# Rows of the left lister's file list, buttons of the button bank
LIST_X=240
ROW_STEP=10  # Topaz 8 plus the default two pixels of lister row spacing
ROW1=149 ROW2=$((ROW1 + ROW_STEP)) ROW3=$((ROW1 + 2 * ROW_STEP)) ROW4=$((ROW1 + 3 * ROW_STEP))
BUTTON_ALL="754 68"
BUTTON_NONE="754 80"
BUTTON_COPY="754 92"
BUTTON_DELETE="754 128"
BUTTON_MAKEDIR="754 224"

# The Trash of the test HOME, where Delete moves files (Program/linux_trash.c).
# in_trash <path>: a .trashinfo there names path (percent-encoded, its
# directory resolved) and its item is in files/. trash_keeps: the file system
# has the free share DOpus keeps (20%, with a margin), so the thread of the
# Trash empties nothing. trashed <path>: path is gone into the Trash (or the
# Trash may have emptied it on a full disk)
TRASH=${XDG_DATA_HOME:-$HOME/.local/share}/Trash
in_trash() {
    local info enc
    enc=$(python3 -c 'import os, sys, urllib.parse
d, b = os.path.split(sys.argv[1].rstrip("/"))
print(urllib.parse.quote(os.path.join(os.path.realpath(d), b)))' "$1")
    for info in "$TRASH"/info/*.trashinfo; do
        [[ -f $info ]] && grep -qxF "Path=$enc" "$info" || continue
        info=${info##*/}
        [[ -e $TRASH/files/${info%.trashinfo} || -L $TRASH/files/${info%.trashinfo} ]] && return 0
    done
    return 1
}
trash_keeps() {
    python3 -c 'import os, sys
s = os.statvfs(sys.argv[1])
sys.exit(0 if s.f_bavail >= 0.21 * s.f_blocks else 1)' "$HOME"
}
trashed() { [[ ! -e $1 && ! -L $1 ]] && { in_trash "$1" || ! trash_keeps; }; }

# places_count: the number of places DOpus shows (device list) and file
# requesters list (Volumes): ROOT:, HOME:, RAM Disk: (the runtime puts it on a
# directory of the host, run-tests.sh: AXRT_RAM_DIR), the existing XDG user
# directories and the media mounted under /media, /run/media or /mnt. HOME:
# and the XDG directories come from the user's passwd entry, as in AxRT
places_count() {
    local home line dir names=(ROOT HOME "RAM Disk")
    home=$(getent passwd "$(id -u)" | cut -d: -f6)
    if [[ -r $home/.config/user-dirs.dirs ]]; then
        while IFS= read -r line; do
            [[ $line =~ ^XDG_[A-Z_]+_DIR=\"(.+)\" ]] || continue
            dir=${BASH_REMATCH[1]/#\$HOME/$home}
            dir=${dir%/}
            [[ $dir == "$home" || ! -d $dir ]] || names+=("$(basename "$dir")")
        done < "$home/.config/user-dirs.dirs"
    fi
    # the bookmarks of GTK (local, existing directories), Recent, Trash once
    # a Delete made it, and the locations of GVfs
    # (Program/linux_places_desktop_host.c, Program/linux_trash_host.c)
    local bookmarks=${XDG_CONFIG_HOME:-$HOME/.config}/gtk-3.0/bookmarks uri label
    if [[ -r $bookmarks ]]; then
        while read -r uri label; do
            [[ $uri == file://* ]] || continue
            dir=${uri#file://}
            dir=$(printf '%b' "${dir//%/\\x}")
            [[ -d $dir ]] && names+=("${label:-$(basename "$dir")}")
        done < "$bookmarks"
    fi
    names+=(Recent)
    [[ -d $TRASH/files ]] && names+=(Trash)
    for dir in "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"/gvfs/*/; do
        [[ -d $dir ]] && names+=("gvfs:${dir%/}")
    done
    while read -r _ dir _; do
        [[ $dir =~ ^/(media|run/media|mnt)/ ]] && names+=("$(basename "$(printf '%b' "$dir")")")
    done < /proc/self/mounts
    printf '%s\n' "${names[@]}" | sort -fu | wc -l
}

# linux_frames <0|1>: the window frames of the Linux desktop as DOpus tells
# the library (dopus/LinuxFrames; ENV: of AxRT is SYS:Prefs/Env-Archive of
# the run directory), set directly: the simple requesters show as dialogs of
# the desktop while the open windows keep their frames
RUN_DIR=${TEST_WORK%/*}/run
linux_frames() {
    mkdir -p "$RUN_DIR/USERSYS/Prefs/Env-Archive/dopus" &&
        printf '%s' "$1" > "$RUN_DIR/USERSYS/Prefs/Env-Archive/dopus/LinuxFrames"
}

# pause <seconds>: wait, longer in slow runs
pause() { sleep "$(awk -v s="$1" -v f="$GUI_WAIT" 'BEGIN { printf "%.2f", s * f }')"; }

# AmigaDOS name of a host path (AxRT shows the Linux root as ROOT:)
aros_path() { printf 'ROOT:%s' "${1#/}"; }

# Refuse to type when a window of another program has the focus. Without a
# window manager there is no active window; under one (marco) the active
# window must be a DOpus window, i.e. of the X class AxRT_Window (the name is
# the window's title, which other programs may share)
guard() {
    local active w
    active=$(xd getactivewindow 2>/dev/null) || return 0
    for w in $(xd search --class '^AxRT_Window$' 2>/dev/null); do
        [[ $w == "$active" ]] && return 0
    done
    echo "guard: focus on [$(xd getwindowname "$active" 2>/dev/null)], not typing" >&2
    return 1
}

# setpath <left|right> <AmigaDOS path>: set the path field of a lister (35
# pixels above the bottom edge of its window)
setpath() {
    local g
    read -r -a g <<< "$(lister_window "$1")" || true
    if [[ ${#g[@]} != 5 ]]; then
        echo "setpath: no $1 lister window" >&2
        return 1
    fi
    xd mousemove $((g[1] + 196)) $((g[2] + g[4] - 35)) click 1; pause 0.4
    guard || return 1
    xd key ctrl+x; xd type --delay 40 "$2"; xd key Return; pause 0.8
}

# path_menu <x> <y> <item> [<xwd>]: holds the right button over a path field
# at x, y and releases it on item 1 (Select All), 2 (Copy) or 3 (Copy Path)
# of the menu that opens; with <xwd>, the screen with the menu goes to
# $TEST_WORK/<xwd>.xwd. The menu has three items of one height, a separator
# of 6 pixels and a border of 3 pixels above and below (popup_menus.c)
path_menu() {
    local before menu X Y WIDTH HEIGHT WINDOW h y
    before=$(windows_now)
    xd mousemove "$1" "$2"; pause 0.3; xd mousedown 3
    path_menu_open() { [[ -n $(new_windows "$before") ]]; }
    if ! wait_until "$(scaled 8)" path_menu_open; then
        xd mouseup 3
        return 1
    fi
    menu=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$menu")"
    h=$(((HEIGHT - 12) / 3))
    case $3 in
        1) y=$((Y + 3 + h / 2)) ;;
        2) y=$((Y + 3 + h + h / 2)) ;;
        *) y=$((Y + HEIGHT - 3 - h / 2)) ;;
    esac
    xd mousemove $((X + WIDTH / 2)) "$y"; pause 0.5
    [[ -z ${4:-} ]] || xwd -root -silent > "$TEST_WORK/$4.xwd" 2>/dev/null
    xd mouseup 3
    pause 0.5
}

# lister_title <left|right>: the window title of that lister; it names the
# drawer once the lister has read it ("ROOT:..open")
lister_title() { xd getwindowname "$(lister_window "$1" | cut -d' ' -f1)" 2>/dev/null; }

# Drag the frame corner or the Intuition size gadget. Enlarge and shrink
# before mouse-up, then check that the normal title returns.
resize_title_is() { [[ $(xd getwindowname "$1") == "$2" ]]; }
resize_title_repainted() { [[ $(screen_part "$1" "$2" 160 21 | md5sum) != "$3" ]]; }
check_resize_title() (
    local w=$1 corner=$2 rx ry right bottom old expected delta title_pixels result=0
    [[ -n $w ]] || return 1
    xd windowfocus "$w"; pause 0.3
    eval "$(window_shell "$w")"
    old=$(xd getwindowname "$w")
    if [[ $corner == frame ]]; then
        read -r right bottom <<< "$(xprop -id "$w" _NET_FRAME_EXTENTS | awk -F '[ ,]+' '{print $(NF-2), $NF}')"
        ((right > 0 && bottom > 0)) || return 1
        rx=$((X + WIDTH + right / 2)); ry=$((Y + HEIGHT + bottom / 2))
    else
        rx=$((X + WIDTH - 5)); ry=$((Y + HEIGHT - 5))
        title_pixels=$(screen_part $((X + 35)) $((Y + 3)) 160 21 | md5sum)
    fi
    xd mousemove "$rx" "$ry"; pause 0.3
    xd mousedown 1; pause 0.3
    for delta in 25 50 -25; do
        xd mousemove $((rx + delta)) $((ry + delta))
        expected="($((WIDTH + delta)) x $((HEIGHT + delta)))"
        wait_until "$(scaled 4)" resize_title_is "$w" "$expected" || {
            echo "expected $expected while dragging, got $(xd getwindowname "$w")"; result=1; break
        }
        if [[ $corner == gadget && $delta == 25 ]] &&
           ! wait_until "$(scaled 3)" resize_title_repainted $((X + 35)) $((Y + 3)) "$title_pixels"; then
            echo "the Intuition title bar still displays the original text"; result=1; break
        fi
    done
    xd mouseup 1
    wait_until "$(scaled 4)" resize_title_is "$w" "$old" || {
        echo "expected $old after release, got $(xd getwindowname "$w")"; result=1
    }
    if [[ $corner == gadget && -z $old ]] && resize_title_repainted $((X + 35)) $((Y + 3)) "$title_pixels"; then
        echo "the Intuition title bar still displays the size on a pathless lister"; result=1
    fi
    xd windowsize "$w" "$WIDTH" "$HEIGHT"; pause 0.5
    return "$result"
)

# Hold the primary button in another lister while resizing the first through
# X11. A ConfigureNotify/NEWSIZE still arrives, but there is no resize drag.
unrelated_resize() (
    local target=$1 other=$2 old sample width height
    eval "$(window_shell "$target")"
    width=$WIDTH; height=$HEIGHT
    old=$(xd getwindowname "$target")
    eval "$(window_shell "$other")"
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) mousedown 1
    trap 'xd mouseup 1; xd windowsize "$target" "$width" "$height"' EXIT
    xd windowsize --sync "$target" $((width + 12)) $((height + 12)) || return 1
    for sample in {1..10}; do
        pause .08
        resize_title_is "$target" "$old" || return 1
    done
)

# showing <left|right> <end of the title>: the lister has read that drawer
showing() { [[ $(lister_title "$1") == *"$2" ]]; }

# goto_dir <left|right> <host path>: show the drawer in that lister and wait
# until its title names it. A lister that reads its drawer again (after a
# change in it, or after its drawer was deleted) ignores the click into its
# path field: then once more
goto_dir() {
    local n
    for n in 1 2 3; do
        wait_screen "$(scaled 20)" 1
        setpath "$1" "$(aros_path "$2")" || return 1
        wait_until "$(scaled 10)" showing "$1" "${2##*/}" && return 0
    done
    return 1
}

# screen_menu <menu x> [<item x> <item y>]: the menu strip of the screen
# (the right button held over the desktop) at the title of that menu; with
# an item, that item is chosen, otherwise the button stays down. The button
# goes down at SCREEN_SPOT, "150 700" unless a test with a window there
# names another point of the desktop
screen_menu() {
    local spot
    read -r -a spot <<< "${SCREEN_SPOT:-150 700}"
    xd mousemove "${spot[@]}" click 1; pause 0.4
    screen_menu_on_selection "$@"
}
# The same menu with the current desktop icons still selected.
screen_menu_on_selection() {
    local spot
    read -r -a spot <<< "${SCREEN_SPOT:-150 700}"
    xd mousemove "${spot[@]}"
    xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove "$1" 16; sleep 0.3
    [[ -n ${2:-} ]] || return 0
    xd mousemove "$2" "$3"; sleep 0.3; xd mouseup 3
}
# new_group_menu: the item New Group of the menu Icons, under the pointer when
# the function returns: the button goes up at its end
new_group_menu() (
    local before parent child WINDOW X Y WIDTH HEIGHT
    before=$(windows_now)
    screen_menu 111
    trap 'xd mouseup 3' EXIT
    for parent in $(new_windows "$before"); do
        eval "$(window_shell "$parent")"
        ((HEIGHT > 200)) && break
    done
    [[ -n $parent ]] && ((HEIGHT > 200)) || return 1
    before=$(windows_now)
    xd mousemove $((X + WIDTH / 2)) $((Y + 10))
    child_menu() { [[ -n $(new_windows "$before") ]]; }
    wait_until "$(scaled 8)" child_menu || return 1
    child=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$child")"
    xd mousemove $((X + WIDTH / 2)) $((Y + 10 + 2 * 18)); pause 0.4
)

# icon_drawer <directory> <theme icon>: a drawer with the picture of that icon,
# of one colour in the theme of the tests
icon_drawer() { mkdir "$1" && cp "${XDG_DATA_DIRS%%:*}"/icons/hicolor/48x48/*/"$2.png" "$1.info"; }
# selected_icons: the theme icons shown selected in the window $win;
# selects_icon <icon> <step>: waits until it is only that one
selected_icons() {
    local shot=$TEST_WORK/selected.xwd
    xwd -silent -id "$win" > "$shot" &&
        python3 "$(dirname "${BASH_SOURCE[0]}")/theme.py" count "$shot" |
        awk '$1 ~ /@selected$/ && $2 >= 1000 { sub(/@selected$/, "", $1); printf "%s ", $1 }'
}
selected_icon_is() { [[ $(selected_icons) == "$1" ]]; }
selects_icon() {
    local r=1
    wait_until "$(scaled 8)" selected_icon_is "$1 " && r=0
    step "$2" $r "(selected: $(selected_icons))"
}
# name_keys <key...>: keys of one name, after a pause that ends the last one
name_keys() { pause 2; xd key --delay 60 "$@"; }
# Is the rendered colour halfway between foreground and background?
half_ink() {
    local i d
    [[ $1$2$3 =~ ^[0-9a-f]{18}$ ]] || return 1
    for i in 0 2 4; do
        d=$((2 * 16#${3:i:2} - 16#${1:i:2} - 16#${2:i:2}))
        ((d >= -4 && d <= 4)) || return 1
    done
    [[ $1 != "$3" ]]
}

row_popup_shown_after() { [[ -n $(new_windows "$1") ]]; }
# popup_item <row y> <item y>: hold the right button on a row of the left
# lister, release it on the item in the mapped pop-up window. A lister
# that reads its drawer again (after a change on the disk) opens no menu:
# then once the screen is still, up to two more tries
popup_item() {
    local before try menu
    for try in 1 2 3; do
        before=$(windows_now)
        xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
        if wait_until "$(scaled 5)" row_popup_shown_after "$before"; then
            menu=$(new_windows "$before" | head -n 1)
            if [[ -n $menu ]] && wait_stable "$(scaled 5)" 1 xwd_sum -id "$menu" &&
                xd mousemove --window "$menu" 48 "$2"; then
                pause 0.6; xd mouseup 3
                return 0
            fi
        fi
        xd mouseup 3
        echo "no pop-up menu on row $1 (try $try)"
        wait_screen "$(scaled 10)" 1
    done
    return 1
}

# copy_to_by_menu: Copy in the pop-up menu of the first row of the left lister,
# then the item of its submenu before to Desktop and to other...: RAM:, or the
# last entry of DOpus5:System/CopyTo. Sets copy_items to the number of items.
# Go straight to Copy: Open With only has a submenu after an application has
# been chosen.
copy_items=0
copy_to_by_menu() {
    local before menu sub="" n top bottom X Y WIDTH HEIGHT
    local -a items=()
    local shot=$TEST_WORK/copy-to.xwd
    before=$(windows_now)
    xd mousemove "$LIST_X" "$ROW1"; pause 0.3; xd mousedown 3
    if wait_until "$(scaled 5)" row_popup_shown_after "$before"; then
        menu=$(new_windows "$before" | head -n 1)
        before=$(windows_now)
        wait_stable "$(scaled 5)" 1 xwd_sum -id "$menu" &&
            xd mousemove --window "$menu" 48 134 &&
            wait_until "$(scaled 5)" row_popup_shown_after "$before" &&
            sub=$(new_windows "$before" | head -n 1)
    fi
    # the items are the lines of text in the left half of the submenu, away
    # from its edges and shadow
    if [[ -n $sub ]] && wait_stable "$(scaled 5)" 1 xwd_sum -id "$sub" && xwd -id "$sub" -silent > "$shot"; then
        eval "$(window_shell "$sub")"
        mapfile -t items < <("$XWDLINES" "$shot" 8 4 $((WIDTH / 2 - 8)) $((HEIGHT - 10)) pos | awk '$2 - $1 >= 4')
        copy_items=${#items[@]}
        n=$((copy_items - 3))
        if ((n >= 0)); then
            read -r top bottom <<< "${items[n]}"
            xd mousemove $((X + 40)) $((Y + (top + bottom) / 2)); pause 0.6
            xd mouseup 3
            return 0
        fi
    fi
    xd mousemove 640 790; pause 0.3; xd mouseup 3
    return 1
}

# paste_clipboard_item <popup|menu>: choose Paste (from clipboard) from the
# background menu of the left lister or the User Menu of the screen.
paste_clipboard_item() (
    local kind=$1 before menu lister WINDOW X Y WIDTH HEIGHT bottom
    before=$(windows_now)
    if [[ $kind == popup ]]; then
        # These tests use a Linux directory. A separator of 6 pixels and
        # Terminal follow Paste, then VSCode if code is in PATH (see
        # gui-menus.sh).
        bottom=34
        if type -P code > /dev/null; then bottom=50; fi
        read -r -a lister <<< "$(lister_window left)"
        xd mousemove $((lister[1] + lister[3] / 2)) $((lister[2] + lister[4] / 2)); pause 0.3; xd mousedown 3
    else
        screen_menu 245
        bottom=22
    fi
    trap 'xd mouseup 3' EXIT
    menu_visible() {
        # The screen menu opens a second window for the strip of titles.
        for menu in $(new_windows "$before"); do
            eval "$(window_shell "$menu")"
            if [[ $kind == popup ]] || ((HEIGHT > 35)); then
                return 0
            fi
        done
        return 1
    }
    wait_until "$(scaled 8)" menu_visible || return 1
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT - bottom)); pause 0.5
)

# The Environment editor (Settings/Environment...), in GTK (of the dialog
# helper): env_editor gives its X window, no_env_editor none
env_editor() { gtk_window_named Environment; }
no_env_editor() { [[ -z $(env_editor) ]]; }
gtk_env_editor() {
    local window
    window=$(env_editor) && xprop -id "$window" WM_CLASS | grep -q '"dopus-dialog"' && printf '%s\n' "$window"
}
# gtk_env_open: Settings/Environment..., focused, sets X, Y, WIDTH and
# HEIGHT of it and clicks its first group in the list (Lister, on its first
# tab Lister Display). gtk_env_tab <n>: from the first tab of the group
# shown, its tab n (0 the first), with Ctrl+Page Down (Tab in the list of
# groups goes to the next group). gtk_env_page <group> <tab>: opens it on
# that tab of group n of the list (0 Lister, 1 Appearance, 2 Icons, 3
# Desktop, 4 Devices and Places, 5 Files, 6 Programs, 7 Session).
# gtk_env_keys <key...>: opens it, then the keys (names of xdotool), the
# last of which closes it; gtk_env_page_keys <group> <tab> <key...> so on
# that tab
gtk_env_open() {
    local editor
    screen_menu 158 186 96
    wait_until "$(scaled 20)" gtk_env_editor > /dev/null || return 1
    pause 2
    editor=$(gtk_env_editor)
    wait_until "$(scaled 5)" focus_gtk_window "$editor" || return 1
    eval "$(window_shell "$editor")"
    xd mousemove $((X + 50)) $((Y + 24)) click 1; pause 0.5
}
gtk_env_tab() {
    local n
    for ((n = 0; n < $1; n++)); do xd key ctrl+Next; pause 0.3; done
    pause 1
}
gtk_env_page() {
    local n
    gtk_env_open || return 1
    for ((n = 0; n < $1; n++)); do xd key Down; pause 0.3; done
    pause 1
    gtk_env_tab "$2"
}
gtk_env_page_keys() {
    local key
    gtk_env_page "$1" "$2" || return 1
    shift 2
    for key in "$@"; do
        xd key "$key"; pause 1
    done
    wait_until "$(scaled 20)" no_env_editor
}
gtk_env_keys() { gtk_env_page_keys 0 0 "$@"; }
# gtk_env_find <text>: the search of the open editor (Ctrl+F) for that
# text, which leaves the rows with it (in their label, page or group);
# gtk_env_first_row clicks the first row of the page shown then, at the
# start of the label of a check box, which takes the click as well (a
# short label such as Sizes in units ends 120 pixels into the page)
gtk_env_find() { xd key ctrl+f; pause 0.3; xd type --delay 40 "$1"; pause 1; }
gtk_env_first_row() { xd mousemove $((X + 170)) $((Y + 71)) click 1; pause 0.5; }
# axrt_window_named <name>: the window of DOpus (not of the GTK helper) with
# that title
axrt_window_named() {
    local window
    for window in $(xd search --onlyvisible --name "^$1$" 2>/dev/null); do
        if xprop -id "$window" WM_CLASS | grep -q '"AxRT_Window"'; then
            printf '%s\n' "$window"
            return 0
        fi
    done
    return 1
}

gtk_window_named() {
    local window
    window=$(xd search --onlyvisible --name "^$1$" 2>/dev/null | head -n 1)
    [[ -n $window ]] && printf '%s\n' "$window"
}
execute_window() { gtk_window_named 'Execute Command'; }
no_execute_window() { [[ -z $(execute_window) ]]; }
focus_gtk_window() {
    local geometry
    [[ -n $1 ]] || return 1
    geometry=$(window_shell "$1")
    [[ -n $geometry ]] || return 1
    local WINDOW X Y WIDTH HEIGHT
    eval "$geometry"
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2))
    xd windowfocus "$1" 2>/dev/null && [[ $(xd getwindowfocus -f) == "$1" ]]
}

# execute_command <ok|terminal|cancel> <text>: enter a command in the GTK window
execute_command() {
    local window response
    case $1 in
        ok) response=Return ;;
        terminal) response=alt+t ;;
        cancel) response=Escape ;;
        *) return 1 ;;
    esac
    screen_menu 15 95 68
    wait_until "$(scaled 20)" execute_window >/dev/null || return 1
    window=$(execute_window)
    wait_until "$(scaled 5)" focus_gtk_window "$window" || return 1
    xd click 1
    xd key ctrl+a BackSpace
    [[ -z $2 ]] || xd type --delay 40 "$2"
    xd key "$response"
    wait_until "$(scaled 20)" no_execute_window
}

# remote_cmd <command>: run a DOpus command as Execute Command runs it,
# through the channel of other programs (dopus-dialog --send,
# Library/linux_dialog_remote.c). The active lister stays active, so a
# device or cache list in it is the source of PrintDir.
remote_cmd() {
    "$TEST_WORK/../run/DOpus5/dopus-dialog" --send --command "$1" ||
        echo "remote_cmd: DOpus did not take $1" >&2
}

# dopus_cmd <text>: run a DOpus command ("+...") through remote_cmd, other
# lines through Execute Command. Both open the screen menu first (the right
# button goes up on its first title, which chooses nothing), as Execute
# Command does: a lister the command opens without a parent opens where
# DOpus last saw the pointer (Program/lister.c, lister_init_new()), at the
# top left with room to grow and not over the button bank. The click of
# screen_menu clears the selection of desktop icons and leaves no lister
# active: the command takes the source and destination listers.
dopus_cmd() {
    if [[ $1 == +* ]]; then
        screen_menu 15; xd mouseup 3; pause 0.4
        remote_cmd "${1#+}"
    else
        execute_command ok "$1"
    fi
    pause 2.5
}

# Test banks: load_bank <bank file> <name> <button>... writes a bank of
# tests/bank.py (one column at the top right, with the window flags of the
# Vertical bank of the run directory: in a bank of several buttons button n
# from 0 is 13 + 12 * n below the window's top; a bank of one button is
# wider than tall, with its drag bar on the left) and opens it with
# LoadButtons; it succeeds once the window is up. test_bank_window <name> gives
# the geometry of that window
# (window_shell); close_bank <bank file> <name> closes the bank
# with CloseButtons and waits until the window is gone. The function codes
# of the buttons ({f}, {Rd} ...) are expanded; Execute Command passes its
# line as it is
load_bank() {
    local file=$1 name=$2
    shift 2
    python3 "$(dirname "${BASH_SOURCE[0]}")/bank.py" "$TEST_WORK/../run/DOpus5/Buttons/Vertical" \
        "$file" "$name" 1000 60 140 "$@" || return 1
    dopus_cmd "+LoadButtons $(aros_path "$file")"
    wait_until "$(scaled 20)" test_bank_window "$name"
}
test_bank_window() {
    local g panel
    read -r -a g <<< "$(named_window "^$1\$")"
    if [[ ${#g[@]} == 5 ]]; then
        printf 'WINDOW=%s\nX=%s\nY=%s\nWIDTH=%s\nHEIGHT=%s\n' "${g[@]}"
        return
    fi
    panel=$(gtk_window_named "$1")
    [[ -n $panel ]] && xprop -id "$panel" WM_WINDOW_ROLE | grep -q 'dopus-button-bank' && window_shell "$panel"
}
no_test_bank_window() { ! test_bank_window "$1" > /dev/null; }
close_bank() {
    dopus_cmd "+CloseButtons $(basename "$1")"
    wait_until "$(scaled 10)" no_test_bank_window "$2"
}

# bank_button <n>: clicks button n (from 0: All, None, Copy ... Delete is 5)
# of the Vertical bank. As a GTK panel (Library/linux_dialog_panel.c) the bank
# has a header of 16 pixels, and its 27 buttons share the room below. The
# height of the font need not divide it evenly: the first ones then get a
# pixel more
bank_button() {
    local panel room row X Y WIDTH HEIGHT WINDOW
    panel=$(named_dialog '^Vertical$')
    if [[ -n $panel ]] && xprop -id "$panel" WM_WINDOW_ROLE | grep -q '"dopus-button-bank"'; then
        eval "$(window_shell "$panel")"
        room=$((HEIGHT - 16)) row=$(((HEIGHT - 16) / 27))
        xd mousemove "$((X + WIDTH / 2))" \
            "$((Y + 16 + $1 * row + ($1 < room % 27 ? $1 : room % 27) + row / 2))" click 1
    else
        click "754 $((68 + 12 * $1))"
    fi
}

# right_lister: a second lister on the right when there is none (a double
# click on the screen background opens one)
right_lister() {
    lister_window right > /dev/null && return 0
    xd mousemove 1100 600 click --repeat 2 --delay 200 1
    wait_until "$(scaled 10)" lister_window right > /dev/null; pause 2
    lister_window right > /dev/null
}

# make_source <lister window>: that lister the source (a click in its name
# field). It comes to the front first: a window manager raises a lister that
# is clicked, and that one may then lie over the name field
make_source() {
    # WINDOW comes from window_shell, SCREEN stays unused
    # shellcheck disable=SC2034
    local WINDOW X Y WIDTH HEIGHT SCREEN
    eval "$(window_shell "$1")" || return 1
    xd windowraise "$1"; pause 0.5
    xd mousemove $((X + 150)) $((Y + 39)) click 1; pause 0.6
}

# lister_view_as <"id x y w h" of a lister> <offset>: View As of the popup
# menu of the lister title, the item that far below the click (44 Name, 60
# Icon). The lister comes to the front first: a dialog or another lister may
# lie over its title
lister_view_as() {
    local g px py
    read -r -a g <<< "$1"
    px=$((g[1] + 100)) py=$((g[2] + 10))
    xd windowraise "${g[0]}"; pause 0.5
    xd mousemove "$px" "$py" click 1; pause 1
    xd mousedown 3; sleep 0.5
    xd mousemove $((px + 40)) $((py + 44)); sleep 1
    xd mousemove $((px + 160)) $((py + 44)); sleep 0.8
    xd mousemove $((px + 160)) $((py + $2)); sleep 0.8
    xd mouseup 3
}

# activate_lister <left|right>: a click on the lister's title bar; the
# functions of a bank then take it as the source
activate_lister() {
    local g
    read -r -a g <<< "$(lister_window "$1")" || true
    [[ ${#g[@]} == 5 ]] || return 1
    xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1
}

# binary_file <path> <size>: binary data that no type of the MIME database
# claims, the same every time (random bytes may look like a type: a % at the
# start makes MATLAB code, a kind of plain text)
binary_file() {
    python3 -c 'import sys
d = bytearray(0 if i % 20 == 0 else 0x80 + i * 7 % 120 for i in range(int(sys.argv[1])))
d[0:17] = b"\0DOpus test data\0"
sys.stdout.buffer.write(d)' "$2" > "$1"
}

# drag <x1> <y1> <x2> <y2>: press on an entry of the left lister, leave the
# lister sideways in the same row (DOpus starts a drag only then; a vertical
# move selects more rows), go to x2,y2 in steps, release
drag() {
    local i g x
    read -r -a g <<< "$(lister_window left)" || true
    x=$((g[1] + g[3] + 20))
    xd mousemove "$1" "$2"; sleep 0.3
    xd mousedown 1; sleep 0.3
    for i in 1 2 3 4 5; do xd mousemove $(($1 + (x - $1) * i / 5)) "$2"; sleep 0.1; done
    for i in 1 2 3 4 5 6 7 8 9 10; do
        xd mousemove $((x + ($3 - x) * i / 10)) $(($2 + ($4 - $2) * i / 10)); sleep 0.1
    done
    sleep 0.4; xd mouseup 1
}

# The entries of the left lister as PrintDir prints them. remote_cmd keeps
# the lister active, so a device list prints too.
listing() {
    : > "$TEST_WORK/lp.out"
    activate_lister left && remote_cmd PrintDir &&
        wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out" && cat "$TEST_WORK/lp.out"
}

# click_row <y> [more y ...]: select entries of the left lister
click_row() { local y; for y in "$@"; do xd mousemove "$LIST_X" "$y" click 1; pause 0.3; done; }

# A Windows program with an embedded icon, and a recording Wine in the
# private PATH of this run. Selecting a file must never start Wine.
preview_exe() {
    local file=$1 kind=$2 build=$TEST_WORK/preview-exe
    local -a flags
    if [[ ! -x $build ]]; then
        read -r -a flags <<< "$(pkg-config --cflags --libs gdk-pixbuf-2.0)"
        gcc -O2 -Wall "$(dirname "${BASH_SOURCE[0]}")/preview-exe.c" "${flags[@]}" -o "$build" || return 1
    fi
    "$build" "$file" "$kind"
}
preview_wine() {
    cat > "$1" <<'WINE'
#!/bin/sh
echo called > "$TEST_WORK/preview-wine.log"
WINE
    chmod +x "$1"
}

# Two unselected programs with the same MIME type have different icons.
# Sample only the icon column, clear of the picture in the preview.
exe_rows() {
    local shot=$TEST_WORK/row-icons.xwd
    xwd -silent -id "$1" > "$shot" &&
        "$XWDLINES" "$shot" "$2" "$3" "$4" 110 hist |
            awk '$1 == "20c820" && $2 > 32 {green=1}
                 $1 == "ec3080" && $2 > 32 {pink=1}
                 END {exit !(green && pink)}'
}

# Of the last four labels (Type, Size, Access, Path), Type must take
# more rows than Size. Look at their actual baselines in the panel.
wrapped_type() {
    "$XWDLINES" "$1" "$2" "$3" 36 "$4" pos |
        awk '$2 - $1 >= 4 {y[++n]=$1}
             END {exit !(n >= 4 && (y[n-2]-y[n-3]) > 1.5*(y[n-1]-y[n-2]))}'
}

# click "<x> <y>"
click() { local xy; read -r -a xy <<< "$1"; xd mousemove "${xy[0]}" "${xy[1]}" click 1; }

# printed_path <x> <y>: the host path of the file a click there selects
# (alone), as Print hands it to lp (the lp of run-tests.sh records it in
# $TEST_WORK/lp.log); empty: none
printed_path() {
    : > "$TEST_WORK/lp.log"
    click "$BUTTON_NONE"; pause 0.5
    xd mousemove "$1" "$2" click 1; pause 0.3
    dopus_cmd "+Print"
    wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.log"
    sed -n 's/^[^|]*|-- //p' "$TEST_WORK/lp.log" | tail -n 1
}

# printed_entry <x> <y>: the name of that file
printed_entry() { printed_path "$1" "$2" | xargs -r -d '\n' basename; }

# close_reader <name pattern>: closes the text viewer of DOpus (Read) whose
# window title matches. It covers the screen, takes keys once clicked, and q
# closes it. While it reads a file it shows its window more than once, under
# new ids, with moments of none: it counts as closed after 3 seconds without
# its window, each try looks it up again, and its close gadget is the last
# try
reader_gone() {
    local n
    for n in 1 2 3; do
        [[ -z $(xd search --onlyvisible --name "$1" 2>/dev/null | head -n 1) ]] || return 1
        sleep "$(scaled 1)"
    done
}
window_closed() { ! windows_now | grep -qx "$1"; }
close_reader() {
    local f try X Y WIDTH HEIGHT SCREEN WINDOW
    for try in 1 2 3 4 5; do
        reader_gone "$1" && return 0
        wait_screen "$(scaled 10)" 1
        f=$(xd search --onlyvisible --name "$1" 2>/dev/null | head -n 1)
        [[ -n $f ]] || continue
        if xprop -id "$f" WM_CLASS | grep -q '"dopus-dialog"'; then
            focus_gtk_window "$f" && xd key Escape
            wait_until "$(scaled 5)" window_closed "$f"
            continue
        fi
        eval "$(window_shell "$f")"
        xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 1; pause 0.8
        guard && xd key q
        wait_until "$(scaled 5)" window_closed "$f"
    done
    f=$(xd search --onlyvisible --name "$1" 2>/dev/null | head -n 1)
    if [[ -n $f ]]; then
        eval "$(window_shell "$f")"
        xd mousemove $((X + 16)) $((Y + 14)) click 1
        wait_until "$(scaled 10)" reader_gone "$1"
    fi
    reader_gone "$1"
}

# running <pid>: the process exists and is not a zombie (DOpus is a child of
# run-tests.sh, which reaps it only at the end)
running() {
    local st
    st=$(sed 's/.*) //' "/proc/$1/stat" 2>/dev/null) || return 1
    [[ -n $st && ${st:0:1} != Z ]]
}

alive() { running "$DOPUS_PID"; }

# step <name> <status> [detail]: one result line
step() {
    if [[ $2 == 0 ]]; then
        echo "PASS $1"
    else
        echo "FAIL $1${3:+ $3}"
        fails=$((fails + 1))
        shot
    fi
}

# shot: the screen as SHOT_DIR/[memcheck-]<test>-<failure number>.png
shot() {
    [[ -n ${SHOT_DIR:-} ]] || return 0
    local name=${GUI_PREFIX:-}
    name=${name%%:*}
    name=${name:+$name-}$(basename "$0" .sh)-$fails
    mkdir -p "$SHOT_DIR" &&
        xwd -silent -root 2>/dev/null | xwdtopnm 2>/dev/null | pnmtopng > "$SHOT_DIR/$name.png" 2>/dev/null
}

# wait_stable <limit s> <stable s> <command...>: wait until the output of the
# command stays the same for <stable s> (polled every 0.5 s), at most <limit s>
wait_stable() {
    local limit=$1 stable=$2 last="" now same=0 t
    shift 2
    for ((t = 0; t < limit * 2; t++)); do
        now=$("$@" 2>/dev/null)
        if [[ $now == "$last" ]]; then same=$((same + 1)); else same=0; last=$now; fi
        [[ $same -ge $((stable * 2)) ]] && return 0
        sleep 0.5
    done
    return 1
}

# wait_until <limit s> <command...>: until the command succeeds (polled every
# 0.5 s), at most <limit s>. A command DOpus runs only after a lister finished
# reading its directory shows its requester or result later than a fixed pause.
# The tests keep their earlier pauses after these waits: a lister rereads its
# directory after a change, and a click during that hits shifted rows
wait_until() {
    local limit=$1 t
    shift
    for ((t = 0; t < limit * 2; t++)); do
        "$@" > /dev/null 2>&1 && return 0
        sleep 0.5
    done
    return 1
}

# scaled <s>: a time limit in whole seconds, scaled like pause (GUI_WAIT)
scaled() { awk -v s="$1" -v f="$GUI_WAIT" 'BEGIN { printf "%d", s * f + 0.999 }'; }

# xwd_sum <xwd arguments>: checksum of the pixels of an xwd dump (of the
# screen with -root, of one window with -id). xwd leaves the pad byte of each
# 12-byte colormap entry uninitialised, so only the pixels after the header
# and the colormap count: from header_size + ncolors * 12, read from the
# big-endian header (the header holds the window name, its size varies)
xwd_sum() {
    local f h
    f=$(mktemp -p "$TEST_WORK" xwd.XXXXXX)
    xwd -silent "$@" > "$f" 2>/dev/null
    read -r -a h <<< "$(head -c 80 "$f" | od -An -tu4 --endian=big -w80)"
    tail -c +$((h[0] + h[19] * 12 + 1)) "$f" | md5sum
    rm -f "$f"
}

# pie_parts <X window>: "<used> <free>", the pixels of the tops of the used
# and of the free part of the pie of a GTK form in that window
# (Library/linux_dialog_pie.c, in the colours of Disk Info), less the
# squares of its key (12 by 12 pixels inside their border)
pie_parts() {
    local WINDOW X Y WIDTH HEIGHT SCREEN shot=$TEST_WORK/pie.xwd
    eval "$(window_shell "$1")" && xwd -silent -id "$1" > "$shot" || return 1
    "$XWDLINES" "$shot" 0 0 "$WIDTH" "$HEIGHT" hist |
        awk '$1 == "dc4040" { u = $2 } $1 == "4040dc" { f = $2 } END { printf "%d %d\n", u - 144, f - 144 }'
}

# pie_share_ok <used> <free> <used per mille>: a pie of some size whose free
# part has the share of the rest, within 2 percent (the outlines of the
# parts take some pixels)
pie_share_ok() {
    (($1 + $2 > 2000)) &&
        awk -v u="$1" -v f="$2" -v p="$3" 'BEGIN { d = f / (u + f) - (1000 - p) / 1000; exit !(d > -0.02 && d < 0.02) }'
}

# screen_part <left> <top> <width> <height>: that part of the screen as a
# binary PPM (P6), as pnmcut writes it
screen_part() {
    xwd -root -silent 2>/dev/null | xwdtopnm 2>/dev/null |
        pnmcut -left "$1" -top "$2" -width "$3" -height "$4" 2>/dev/null
}

# pixel <x> <y>: the colour of that point of the screen as rrggbb (xwdtopnm
# writes 16 bits per channel for some screens)
pixel() { screen_part "$1" "$2" 1 1 | pamdepth 255 2>/dev/null | tail -c 3 | od -An -tx1 | tr -d ' \n'; }

# Colours of the icon theme fixture (tests/theme.py) on the screen:
# theme_counts prints "<icon name> <pixels> <x> <y>" for each of them (x y
# the middle of those pixels, "- -" without any), theme_pixels <name> the
# pixels of one, theme_centre <name> "x y" of one (nothing without pixels)
THEME_PY=$(dirname "${BASH_SOURCE[0]}")/theme.py
theme_counts() {
    xwd -root -silent > "$TEST_WORK/theme-screen.xwd" 2>/dev/null &&
        python3 "$THEME_PY" count "$TEST_WORK/theme-screen.xwd"
}
theme_pixels() { theme_counts | awk -v n="$1" '$1 == n { print $2 }'; }
theme_centre() { theme_counts | awk -v n="$1" '$1 == n && $3 != "-" { print $3, $4 }'; }

# The List Format editor of a lister (Configure). save_folders_by_name turns
# Always sort directories by name over there (on the Sorting page, which the
# search shows) and saves the format for the directory
format_editor() { gtk_window_named 'List Format'; }
no_format_editor() { [[ -z $(format_editor) ]]; }
focus_format_editor() { focus_gtk_window "$(format_editor)"; }
save_folders_by_name() {
    dopus_cmd "+Configure" && wait_until "$(scaled 15)" focus_format_editor || return 1
    xd key ctrl+f; xd type --delay 25 "directories"; pause 0.5
    xd key alt+n; pause 0.3
    xd key alt+s
    wait_until "$(scaled 10)" no_format_editor
}

# Auto snapshot icon windows: auto_snapshot turns the option over (page Icon
# Layout of the Environment, Use). What DOpus stored in position-info:
# stored <directory> the icon window of a directory as "x y w h", nothing
# without one, stored_icon <key> the place of a desktop icon as "x y",
# has_stored_format <directory> whether it has a list format of its own
auto_snapshot() { gtk_env_page_keys 2 1 alt+a alt+u && wait_screen "$(scaled 20)" 1; }
POSITIONS=$RUN_DIR/DOpus5/System/position-info
position_records() {
    perl -e '
        open my $f, "<:raw", $ARGV[0] or exit; local $/; my $d = <$f>;
        for (my $p = 12; $p + 8 <= length $d;) {
            my ($id, $size) = unpack "a4N", substr $d, $p, 8;
            my $r = substr $d, $p + 8, $size;
            $p += 8 + $size + ($size & 1);
            if ($id eq "POSI" && $r =~ /([^\0]+)\0*$/) {
                my $flags = unpack "N", substr $r, $-[1] - 5, 4;
                # POSITIONF_FORMAT
                print "format\t$1\n" if $flags & 0x80000;
                # POSITIONF_POSITION and POSITIONF_ICON
                next if ($flags & 0x1100000) != 0x1100000;
                printf "window\t%s\t%d %d %d %d\n", $1, unpack "s>4", substr $r, 12, 8;
            } elsif ($id eq "DPOS") {
                printf "icon\t%s\t%d %d\n", unpack("Z*", substr $r, 40), unpack "s>2", $r;
            } elsif ($id eq "ICON") {
                printf "appicon\t%s\t%d %d\n", unpack("Z*", substr $r, 8, 32), unpack "s>2", $r;
            }
        }' "$POSITIONS"
}
stored() { position_records | awk -F '\t' -v name="$(aros_path "$1")/" '$1 == "window" && $2 == name { print $3 }'; }
stored_icon() { position_records | awk -F '\t' -v name="$1" '$1 == "icon" && $2 == name { print $3 }'; }
has_stored_format() { position_records | grep -qxF "$(printf 'format\t%s/' "$(aros_path "$1")")"; }
# stamp <file>: changes with every write of the file
stamp() { stat -c '%y %i' "$1"; }
# drag_to <x> <y> <to x> <to y>: an icon, a title bar or a size gadget with
# the left button
drag_to() {
    xd mousemove "$1" "$2"; pause 0.3
    xd mousedown 1; pause 0.3
    xd mousemove $((($1 + $3) / 2)) $((($2 + $4) / 2)); pause 0.3
    xd mousemove "$3" "$4"; pause 0.5
    xd mouseup 1; pause 0.5
}

# changed_centre <a.pnm> <b.pnm>: "x y", the middle of the pixels that differ
# between two pictures of the same size from screen_part (from their top
# left corner); nothing when they are the same
changed_centre() {
    python3 -c 'import re
import sys
def ppm(name):  # width, height, RGB bytes
    d = open(name, "rb").read(); m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+\d+\s", d)
    return int(m.group(1)), int(m.group(2)), d[m.end():]
w, h, a = ppm(sys.argv[1]); _, _, b = ppm(sys.argv[2])
diff = [i // 3 for i in range(0, w * h * 3, 3) if a[i:i + 3] != b[i:i + 3]]
xs = [i % w for i in diff]; ys = [i // w for i in diff]
print((min(xs) + max(xs)) // 2, (min(ys) + max(ys)) // 2) if diff else None' "$1" "$2"
}

# wait_screen <limit s> <stable s>: until the screen stops changing (DOpus
# done reading a directory or drawing a selection). The stable time scales
# like pause (GUI_WAIT): under sanitizers DOpus pauses longer between redraws.
screen_sum() { xwd_sum -root; }
wait_screen() { wait_stable "$1" "$(scaled "$2")" screen_sum; }

# Checks shared by all tests at their end
finish() {
    alive; step "DOpus still running" $?
    local n
    n=$(grep -c "waits > 5 s" "$DOPUS_LOG" 2>/dev/null)
    step "no Forbid() wait over 5 s" "$([[ ${n:-0} == 0 ]] && echo 0 || echo 1)" "($n)"
    echo "$1: $([[ $fails == 0 ]] && echo PASS || echo FAIL) ($fails failed)"
    [[ $fails == 0 ]]
}
