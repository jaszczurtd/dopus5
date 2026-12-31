#!/usr/bin/env bash
# gui-autosnapshot.sh: Auto snapshot icon windows, an option of the page Icon
# Layout of the Environment, off at first. With it the window of a lister in
# icon mode is stored when the user moved or resized it, and an icon where a
# drag put it, both without Snapshot. The stored places are read from
# position-info.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
A=$TEST_WORK/autosnap
DESK_FILE=$HOME/Desktop/dopus-autosnap.txt
LONG_FILE=$A/a_text_file_with_a_name_longer_than_an_AppIcon_label
HELPER=$RUN_DIR/DOpus5/dopus-dialog
rm -rf "$A"; mkdir -p "$A/first" "$A/second" "$A/other" "$A/icons" "$A/Case" "$A/case" "$A/format"
icon_drawer "$A/icons/Amber" image-x-generic
binary_file "$A/icons/plain" 4096

# lister_of <directory>: its lister as "<id> <x> <y> <w> <h>";
# open_icons <directory>: opens it in icon mode; box: its place and size
lister_of() { named_window "[/.]$(basename "$1")/?\$"; }
open_icons() {
    dopus_cmd "+ScanDir $(aros_path "$1")/ NEW MODE=ICON"
    wait_until "$(scaled 20)" lister_of "$1" > /dev/null && wait_screen "$(scaled 20)" 2
}
box() { local g; read -r -a g <<< "$(lister_of "$1")"; echo "${g[*]:1}"; }
box_is() { [[ $(box "$1") == "$2" ]]; }
stored_is() { [[ $(stored "$1") == "$2" ]]; }
no_lister_of() { ! lister_of "$1" > /dev/null; }
# place <directory> <x> <y> <w> <h>: as the user does, by the title bar and
# the size gadget; "placed" has the box the window got. A window manager may
# hold an edge at the one of another window up to 16 pixels away; without one
# the window has to be exactly there
hold=0
xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id' && hold=16
placed_near() { # <directory> <x> <y> <w> <h>
    local g
    read -r -a g <<< "$(lister_of "$1")"
    [[ ${#g[@]} == 5 ]] || return 1
    placed=${g[*]:1}
    (($2 - g[1] <= hold && g[1] - $2 <= hold && $3 - g[2] <= hold && g[2] - $3 <= hold)) &&
        (($2 + $4 - g[1] - g[3] <= hold && g[1] + g[3] - $2 - $4 <= hold)) &&
        (($3 + $5 - g[2] - g[4] <= hold && g[2] + g[4] - $3 - $5 <= hold))
}
place() {
    local g
    read -r -a g <<< "$(lister_of "$1")"
    [[ ${#g[@]} == 5 ]] || return 1
    xd windowraise "${g[0]}"; pause 0.3
    drag_to $((g[1] + 100)) $((g[2] + 10)) $(($2 + 100)) $(($3 + 10))
    read -r -a g <<< "$(lister_of "$1")"
    drag_to $((g[1] + g[3] - 5)) $((g[2] + g[4] - 5)) $(($2 + $4 - 5)) $(($3 + $5 - 5))
    wait_until "$(scaled 5)" placed_near "$@" && return
    echo "window at $(box "$1"), not at $2 $3 $4 $5"
    return 1
}
# gadget <"id x y w h" of a window> <offset from its right side, or close>
gadget() {
    local g
    read -r -a g <<< "$1"
    [[ ${#g[@]} == 5 ]] || return 1
    xd windowraise "${g[0]}"; pause 0.3
    if [[ $2 == close ]]; then
        xd mousemove $((g[1] + 16)) $((g[2] + 16)) click 1
    else
        xd mousemove $((g[1] + g[3] - $2)) $((g[2] + 15)) click 1
    fi
    pause 1
}
close_icons() { gadget "$(lister_of "$1")" close && wait_until "$(scaled 10)" no_lister_of "$1" && pause 0.5; }

# the desktop above the windows, where a new icon appears
grab() { screen_part 60 0 640 48 > "$TEST_WORK/autosnap-$1.pnm"; }
strip_changed() { grab now; ! cmp -s "$TEST_WORK/autosnap-now.pnm" "$TEST_WORK/autosnap-$1.pnm"; }
strip_back() { ! strip_changed "$1"; }

# --- off
r=1
if open_icons "$A/first" && place "$A/first" 200 90 420 330; then
    close_icons "$A/first" && [[ -z $(stored "$A/first") ]] && r=0
fi
step "without the option a moved icon window is not stored" $r "(stored: $(stored "$A/first"))"

r=1; auto_snapshot && r=0
step "the page Icon Layout of the Environment turns the option on" $r

# --- windows
r=1; before=$(stamp "$POSITIONS")
open_icons "$A/first" && close_icons "$A/first" && [[ $(stamp "$POSITIONS") == "$before" ]] && r=0
step "an icon window nobody moved is not stored" $r "(stored: $(stored "$A/first"))"

r=1
if open_icons "$A/first" && place "$A/first" 230 110 430 340; then
    now=$(box "$A/first")
    close_icons "$A/first" && wait_until "$(scaled 5)" stored_is "$A/first" "$now" && r=0
fi
step "a moved and resized icon window is stored when it closes" $r "(window ${now:-?}, stored: $(stored "$A/first"))"

r=1; before=$(stamp "$POSITIONS")
open_icons "$A/first" && wait_until "$(scaled 5)" box_is "$A/first" "${now:-none}" && r=0
step "it opens there again" $r "(window $(box "$A/first"))"
r=1; close_icons "$A/first" && [[ $(stamp "$POSITIONS") == "$before" ]] && r=0
step "closed where it opened, nothing is written" $r

r=1
if open_icons "$A/first" && place "$A/first" 260 130 440 320; then
    now=$(box "$A/first")
    lister_view_as "$(lister_of "$A/first")" 44
    wait_until "$(scaled 10)" stored_is "$A/first" "$now" && r=0
fi
step "leaving icon mode stores the window" $r "(window ${now:-?}, stored: $(stored "$A/first"))"
r=1
if place "$A/first" 300 150 450 350; then
    close_icons "$A/first" && stored_is "$A/first" "${now:-none}" && r=0
fi
step "a window moved in name mode is not stored" $r "(stored: $(stored "$A/first"))"
# DOpus keeps that view and place for the session; the next window that is
# stored writes the whole list
r=1
if open_icons "$A/other" && place "$A/other" 210 100 430 350 && close_icons "$A/other" &&
    wait_until "$(scaled 5)" stored_is "$A/other" "$placed" && stored_is "$A/first" "${now:-none}"; then
    r=0
fi
step "nor is it with the window of another directory" $r "(stored: $(stored "$A/first"))"
r=1; kept=$(stored "$A/first")
if open_icons "$A/first"; then
    lister_view_as "$(lister_of "$A/first")" 44
    named() { [[ $(box "$A/first") != "$kept" ]]; }
    if wait_until "$(scaled 10)" named && wait_screen "$(scaled 10)" 1 && place "$A/first" 280 140 460 380; then
        lister_view_as "$(lister_of "$A/first")" 60
        wait_screen "$(scaled 10)" 2
        close_icons "$A/first" && stored_is "$A/first" "$kept" && r=0
    fi
fi
step "nor is it after a change to icon mode" $r "(stored before: ${kept:-none}, now: $(stored "$A/first"))"

# In Icon Action mode the lister has a toolbar and takes commands, so another
# directory comes into the same window
r=1; before=$(stamp "$POSITIONS")
if open_icons "$A/first"; then
    now=$(box "$A/first")
    lister_view_as "$(lister_of "$A/first")" 76
    action_shown() { [[ $(box "$A/first") != "$now" ]]; }
    wait_until "$(scaled 10)" action_shown && wait_screen "$(scaled 10)" 1 &&
        [[ $(stamp "$POSITIONS") == "$before" ]] && r=0
fi
step "the change to Icon Action stores nothing" $r "(window ${now:-?}, then $(box "$A/first"))"
r=1
if place "$A/first" 240 100 450 360; then
    now=$(box "$A/first")
    activate=$(lister_of "$A/first"); make_source "${activate%% *}"
    remote_cmd "ScanDir $(aros_path "$A/second")/"
    if wait_until "$(scaled 10)" lister_of "$A/second" > /dev/null; then
        no_lister_of "$A/first" && wait_until "$(scaled 5)" stored_is "$A/first" "$now" && close_icons "$A/second" &&
            [[ -z $(stored "$A/second") ]] && r=0
    fi
fi
step "another directory in the lister stores the window of the first and not of the second" $r \
    "(window ${now:-?}, stored: $(stored "$A/first"); second: $(stored "$A/second"))"

r=1
if open_icons "$A/first" && place "$A/first" 220 80 430 370; then
    now=$(box "$A/first")
    wait_screen "$(scaled 10)" 1; grab open
    gadget "$(lister_of "$A/first")" 61
    wait_until "$(scaled 10)" stored_is "$A/first" "$now" && no_lister_of "$A/first" && r=0
fi
step "iconify stores the window" $r "(window ${now:-?}, stored: $(stored "$A/first"))"
r=1
if wait_until "$(scaled 10)" strip_changed open; then
    pause 1; grab icon
    read -r x y <<< "$(changed_centre "$TEST_WORK/autosnap-icon.pnm" "$TEST_WORK/autosnap-open.pnm")"
    [[ -n $y ]] && xd mousemove $((x + 60)) "$y" click --repeat 2 --delay 120 1
    wait_until "$(scaled 10)" lister_of "$A/first" > /dev/null && close_icons "$A/first" &&
        wait_until "$(scaled 10)" strip_back open && r=0
fi
step "a double-click on its icon opens it again" $r "(icon at ${x:-?},${y:-?})"

r=1; before=$(stamp "$POSITIONS")
zoomed() { [[ $(box "$A/first") != "$now" ]]; }
if open_icons "$A/first" && place "$A/first" 250 120 435 345; then
    now=$(box "$A/first")
    gadget "$(lister_of "$A/first")" 37
    wait_until "$(scaled 5)" zoomed && zoom=$(box "$A/first") && close_icons "$A/first" &&
        [[ $(stamp "$POSITIONS") == "$before" ]] && r=0
fi
step "a zoomed window is not stored" $r "(window ${now:-?}, zoomed ${zoom:-no}, stored: $(stored "$A/first"))"
r=1; now=$(stored "$A/first")
if open_icons "$A/second" && place "$A/second" 270 90 440 350 && close_icons "$A/second" &&
    wait_until "$(scaled 5)" stored_is "$A/second" "$placed" && stored_is "$A/first" "${now:-none}"; then
    r=0
fi
step "nor is it with the next window that is stored" $r "(before ${now:-none}, now $(stored "$A/first"))"

r=1
if open_icons "$A/Case" && place "$A/Case" 170 120 400 320 && case_placed=$placed && close_icons "$A/Case" &&
    open_icons "$A/case" && place "$A/case" 250 110 490 370 && close_icons "$A/case" &&
    wait_until "$(scaled 5)" stored_is "$A/case" "$placed" && stored_is "$A/Case" "$case_placed"; then
    r=0
fi
step "directories whose names differ in case have a place each" $r \
    "(Case: $(stored "$A/Case"), case: $(stored "$A/case"))"

# Its window left the directory a place for the session, which the format
# saved for it does not take along
r=1
if open_icons "$A/format" && close_icons "$A/format" && open_icons "$A/format"; then
    lister_view_as "$(lister_of "$A/format")" 44
    wait_screen "$(scaled 10)" 2
    activate=$(lister_of "$A/format"); make_source "${activate%% *}"
    save_folders_by_name && wait_until "$(scaled 5)" has_stored_format "$A/format" && [[ -z $(stored "$A/format") ]] && r=0
fi
step "a list format saved for a directory does not store its window" $r "(stored: $(stored "$A/format"))"
close_icons "$A/format"

# --- icons in a lister: Amber has an icon file, plain has none
is_png() { [[ $(head -c 4 "$1" | od -An -tx1) == ' 89 50 4e 47' ]]; }
r=1 image=$(stamp "$A/icons/Amber.info")
if open_icons "$A/icons"; then
    read -r x y <<< "$(theme_centre image-x-generic)"
    if [[ -n $y ]]; then
        drag_to "$x" "$y" $((x + 130)) $((y + 120))
        icon_written() { [[ $(stamp "$A/icons/Amber.info") != "$image" ]]; }
        wait_until "$(scaled 10)" icon_written && is_png "$A/icons/Amber.info" && r=0
    fi
fi
step "a dragged icon is stored in its .info, still a PNG" $r "(icon at ${x:-?},${y:-?}; $(file -b "$A/icons/Amber.info"))"
r=1; moved=
close_icons "$A/icons" && open_icons "$A/icons" && moved=$(theme_centre image-x-generic) &&
    [[ $moved == "$((x + 130)) $((y + 120))" ]] && r=0
step "in the lister opened again the icon is there with its image" $r "(from $x $y to $moved)"
r=1; image=$(stamp "$A/icons/Amber.info")
read -r x y <<< "$(theme_centre application-x-generic)"
if [[ -n $y ]]; then
    drag_to "$x" "$y" $((x + 250)) $((y + 60))
    pause 1; moved=$(theme_centre application-x-generic@selected)
    [[ $moved == "$((x + 250)) $((y + 60))" && ! -e $A/icons/plain.info && $(stamp "$A/icons/Amber.info") == "$image" ]] && r=0
fi
step "a dragged file without an .info gets none, and the icons beside it are not written" $r \
    "(from ${x:-?} ${y:-?} to ${moved:-?}: $(cd "$A/icons" && printf '%s ' *))"
close_icons "$A/icons"
# The list of caches shows directories with the default icon, which must not
# replace the one a directory has of its own. Without the caches of earlier
# tests there is room for the icon to be dropped
remote_cmd "FreeCaches"
r=1 moved=
image=$(cksum < "$A/icons/Amber.info")
if open_icons "$A/icons/Amber"; then
    list=$(lister_of "$A/icons/Amber")
    lister_view_as "$list" 76
    wait_screen "$(scaled 10)" 1
    make_source "${list%% *}"
    remote_cmd "CacheList"
    wait_screen "$(scaled 10)" 1
    # Typing its name selects the icon of Amber
    xd windowfocus "${list%% *}"
    name_keys a m b
    cache_icon() { [[ -n $(theme_centre folder@selected) ]]; }
    if wait_until "$(scaled 10)" cache_icon; then
        read -r x y <<< "$(theme_centre folder@selected)"
        drag_to "$x" "$y" $((x + 90)) $((y + 70))
        pause 1; moved=$(theme_centre folder@selected)
        [[ $moved == "$((x + 90)) $((y + 70))" && $(cksum < "$A/icons/Amber.info") == "$image" ]] && r=0
    fi
    read -r -a list <<< "$list"
    xd windowraise "${list[0]}" mousemove $((list[1] + 16)) $((list[2] + 16)) click 1
    pause 1
fi
step "an icon dragged in the list of caches leaves the icon file of its directory alone" $r \
    "(from ${x:-?} ${y:-?} to ${moved:-?}; $(file -b "$A/icons/Amber.info"))"

# --- icons on the desktop
wait_screen "$(scaled 20)" 1
grab empty
echo "a file on the desktop" > "$DESK_FILE"
key=desktop:${DESK_FILE##*/}
r=1 first= second=
if wait_until "$(scaled 30)" strip_changed empty; then
    pause 2
    grab icon
    read -r x y <<< "$(changed_centre "$TEST_WORK/autosnap-icon.pnm" "$TEST_WORK/autosnap-empty.pnm")"
    if [[ -n $y ]]; then
        x=$((x + 60))
        drag_to "$x" "$y" $((x + 90)) "$y"
        first_stored() { first=$(stored_icon "$key"); [[ -n $first ]]; }
        wait_until "$(scaled 10)" first_stored
        drag_to $((x + 90)) "$y" $((x + 130)) "$y"
        second_stored() { second=$(stored_icon "$key"); [[ -n $second && $second != "$first" ]]; }
        wait_until "$(scaled 10)" second_stored && ((${second% *} == ${first% *} + 40)) &&
            [[ ! -e $DESK_FILE.info ]] && r=0
    fi
fi
step "an icon dragged on the desktop is stored in the position list" $r \
    "(first ${first:-none}, then ${second:-none})"
rm -f "$DESK_FILE" "$DESK_FILE.info"
wait_until "$(scaled 30)" strip_back empty

# An AppIcon: the label in its record has room for 31 characters
appicon_records() { position_records | awk -F '\t' '$1 == "appicon"' | wc -l; }
appicon_places() { position_records | awk -F '\t' '$1 == "appicon" { print $3 }'; }
# The text viewer of DOpus, which opens without the helper, gives its AppIcon
# the whole name of the file (a lister cuts it to the length of the record)
viewer() { named_window "^${LONG_FILE##*/} "; }
no_viewer() { ! viewer > /dev/null; }
printf 'text\n' > "$LONG_FILE"
r=1 first= second=
grab empty
mv "$HELPER" "$HELPER.real" && "$HELPER.real" --send --command "Read $(aros_path "$LONG_FILE")"
wait_until "$(scaled 15)" viewer > /dev/null; pause 1
mv "$HELPER.real" "$HELPER"
if gadget "$(viewer)" 61 && wait_until "$(scaled 10)" no_viewer && wait_until "$(scaled 10)" strip_changed empty; then
    pause 1; grab icon
    read -r x y <<< "$(changed_centre "$TEST_WORK/autosnap-icon.pnm" "$TEST_WORK/autosnap-empty.pnm")"
    if [[ -n $y ]]; then
        x=$((x + 60))
        drag_to "$x" "$y" $((x + 200)) "$y"
        appicon_stored() { first=$(appicon_places); [[ -n $first ]]; }
        wait_until "$(scaled 10)" appicon_stored
        drag_to $((x + 200)) "$y" $((x + 240)) "$y"
        appicon_moved() { second=$(appicon_places); [[ -n $second && $second != "$first" ]]; }
        wait_until "$(scaled 10)" appicon_moved && [[ $(appicon_records) == 1 ]] &&
            ((${second% *} == ${first% *} + 40)) && r=0
    fi
fi
step "an AppIcon with a long name has one record, whose place follows it" $r \
    "(first ${first:-none}, then ${second:-none})"
if [[ -n $second ]]; then
    xd mousemove $((x + 240)) "$y" click --repeat 2 --delay 120 1
    wait_until "$(scaled 10)" viewer > /dev/null && gadget "$(viewer)" close
fi

r=1; before=$(stamp "$POSITIONS")
if auto_snapshot && open_icons "$A/first" && place "$A/first" 210 95 425 335 && close_icons "$A/first" &&
    [[ $(stamp "$POSITIONS") == "$before" ]]; then
    r=0
fi
step "off again, a moved window leaves the stored one" $r "(stored: $(stored "$A/first"))"
finish gui-autosnapshot
