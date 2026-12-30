#!/usr/bin/env bash
# gui-iconkeys.sh: keys in a lister in icon mode. Typing the start of a name
# selects the icon, the same letter again goes on to the next one, and Return
# opens the icon. The drawers of the test have icons of one colour each, so
# the colours of the selected state in the window tell which one is selected.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
K=$TEST_WORK/iconkeys
rm -rf "$K"; mkdir -p "$K"
icon() { icon_drawer "$K/$1" "$2"; }
icon Amber image-x-generic
icon Apple application-x-executable
icon "Apple pie" text-x-script
icon Łuk user-trash
icon Łąka user-trash-full
icon Zebra drive-harddisk

before=$(lister_ids)
dopus_cmd "+ScanDir $(aros_path "$K")/ NEW MODE=ICON"
opened() { win=$(comm -13 <(echo "$before") <(lister_ids) | head -n 1); [[ -n $win ]]; }
r=1
if wait_until "$(scaled 20)" opened; then
    eval "$(window_shell "$win")"
    # without a window manager the focus follows no click
    xd mousemove $((X + WIDTH / 2)) $((Y + 10)) click 1
    xd windowfocus "$win"
    wait_screen "$(scaled 20)" 2
    selected_icon_is "" && r=0
fi
step "a lister in icon mode opens without a selected icon" $r

name_keys a
selects_icon image-x-generic "a letter selects the first icon with that initial"
name_keys a
selects_icon application-x-executable "the same letter again selects the next one"
name_keys a; name_keys a
selects_icon image-x-generic "past the last one it starts again"
name_keys a p p l e space p
selects_icon text-x-script "a longer name with a space in it"
name_keys a p p l e space p BackSpace BackSpace
selects_icon application-x-executable "Backspace takes characters back"
name_keys z x
selects_icon drive-harddisk "a letter that continues no name leaves the selection"

layout=$(setxkbmap -query | awk '$1 == "layout:" { print $2 }')
setxkbmap -layout pl
if pl_layout; then
    name_keys ISO_Level3_Shift+l ISO_Level3_Shift+a
    selects_icon user-trash-full "Polish letters: ł and ą find Łąka, although AltGr+a alone is All"
    name_keys ISO_Level3_Shift+l ISO_Level3_Shift+a BackSpace
    selects_icon user-trash "Backspace takes the whole ą back: ł finds Łuk"
    name_keys ISO_Level3_Shift+l
    selects_icon user-trash-full "the same Polish letter again selects the next one"
else
    echo "SKIP Polish letters in icon names: the X server did not take the pl layout"
fi
setxkbmap -layout "${layout:-us}"

# the lister of the drawer is smaller than those of lister_ids
zebra() { xd search --onlyvisible --name '\.\.Zebra$' 2>/dev/null | head -n 1; }
zebra_shown() { [[ -n $(zebra) ]]; }
name_keys z Return
r=1; wait_until "$(scaled 10)" zebra_shown && r=0
step "Return opens the icon selected by its name" $r
if [[ $r == 0 ]] && eval "$(window_shell "$(zebra)")"; then
    xd mousemove $((X + 16)) $((Y + 16)) click 1; pause 1
fi
close_new_listers "$before"
finish gui-iconkeys
