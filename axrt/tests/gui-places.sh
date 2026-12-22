#!/usr/bin/env bash
# gui-places.sh: the assigns of the device list follow the Device List page
# of the Environment editor in GTK (Modules/configopus/config_environment_native.c,
# the place list of Library/linux_dialog_helper.c; Program/linux_places.c).
# Without a list of its own the device list shows the places of the system
# in their order, HOME first (not sorted by name). A place added on the page
# (a name and a directory, typed with "//" and "." the editor cleans up)
# appears after Use, and entering it shows its directory, also for a
# directory with ':' in its name, as GVfs names its locations; moved up, it comes
# before the place above it; HOME removed goes from the list. Save writes the
# list (PLCE chunks, the directory in the home directory on HOME:), Defaults
# puts the system layout back, and LoadEnvironment of the saved environment
# brings the list of its own back, without a damaged place ("Bad/Name") that
# would keep the editor from opening. Show mounted media off hides a medium
# from the device list (in the mount namespace of run-tests.sh,
# tests/mountns.py); the medium stays an assign and on the desktop (the strip
# of the disk icons, top left, as in gui-media.sh). A medium named like an
# assign of the runtime (/mnt/c, C:) stays out of the device list. Cancel
# changes nothing. The editor refuses a place named like an assign of the
# runtime (Fonts) and takes HOME with HOME:, which the device list shows.
# Defaults and Save at the end: the saved environment has no list of its own
# again. A local bookmark of GTK then is a place before Recent (and Trash,
# once a Delete made it), a remote one is not, and Recent shows a recently
# used file of the desktop (recently-used.xbel;
# Program/linux_places_desktop_host.c).
# The device list in the left lister, its rows counted and entered (a double
# click) with XWDLINES; the editor driven with its keys: Alt+L the list,
# Alt+N and Alt+I the name and the directory, Alt+A Add, Alt+R Remove, Alt+V
# Move up, Alt+D Defaults, Alt+M Show mounted media, Alt+U Use, Alt+S Save,
# Escape Cancel.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
MOUNTNS=$(dirname "${BASH_SOURCE[0]}")/mountns.py
MEDIUM=/mnt/DOpusTestPlace
ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
P=$TEST_WORK/places
HOME_DIR=$(realpath -ms "$(getent passwd "$(id -u)" | cut -d: -f6)")
# The title abbreviates parent directories only below the first level.
# In the Ubuntu build container the account's home is /root.
HOME_TITLE="ROOT (/):"
if [[ $HOME_DIR == /*/* ]]; then HOME_TITLE+=..; fi
HOME_TITLE+=$(basename "$HOME_DIR")
# the AmigaDOS path the editor makes of $P/Stuff dir
P_CLEAN=$(realpath -ms "$P")
if [[ $P_CLEAN == "$HOME_DIR"/* ]]; then
    STUFF_PATH="HOME:${P_CLEAN#"$HOME_DIR"/}/Stuff dir"
else
    STUFF_PATH="ROOT:${P_CLEAN#/}/Stuff dir"
fi
shot=$TEST_WORK/places.xwd
rm -rf "$P"; mkdir -p "$P/Stuff dir"; echo marker > "$P/Stuff dir/marker.txt"
# the volumes come first: RAM Disk and ROOT (gui-devlist.sh)
VOLUMES=2

# row_tops: "<top> <bottom>" of each row of the device list in the left
# lister, from the column of the names (gui-devlist.sh): the icons of drives
# and assigns fill their rows and touch. A band of one or two pixel rows is
# the line above the list (pen 0, which a lister background of pen 0 hid),
# not a row. devlist_show shows it there until its rows stay:
# DeviceList in a lister that shows the device list already opens another
# lister, and an open device list reads the places again by itself after
# Use (Program/linux_places.c)
row_tops() {
    local g
    read -r -a g <<< "$(lister_window left)" || return 1
    xwd -root -silent > "$shot" &&
        "$XWDLINES" "$shot" $((g[1] + ROW_STEP + 13)) $((g[2] + 75)) 100 $((g[4] - 140)) pos | awk '$2 - $1 > 1'
}
devlist_show() {
    # Trash has its own lister commands. Leave the view before DeviceList.
    if showing left Trash; then goto_dir left "$P"; fi
    showing left "Device List" || dopus_cmd "+DeviceList"
    wait_until "$(scaled 10)" showing left "Device List"
    wait_stable "$(scaled 15)" 2 row_tops
}
devlist_count() { devlist_show; row_tops | wc -l; }
# row_title <row from 0, negative from the end>: the title of the left lister
# after a double click on that row of the device list ("ROOT (/):..Desktop"); a
# lister that reads the list again ignores the click, so up to three tries
left_moved() { [[ $(lister_title left) != "Device List" ]]; }
row_title() {
    local g rows top bottom
    devlist_show
    for _ in 1 2 3; do
        read -r -a g <<< "$(lister_window left)" || return 1
        mapfile -t rows < <(row_tops)
        [[ ${#rows[@]} -gt 0 ]] || return 1
        read -r top bottom <<< "${rows[$1]}"
        xd mousemove $((g[1] + 40)) $(((top + bottom) / 2)) click --repeat 2 --delay 150 1
        wait_until "$(scaled 5)" left_moved && break
    done
    pause 2
    lister_title left
}
# saved_places: the PLCE chunks of the saved environment, "NAME=path"
saved_places() {
    python3 -c 'import struct, sys
d = open(sys.argv[1], "rb").read()
pos = 12
while pos + 8 <= len(d):
    cid, size = d[pos:pos + 4], struct.unpack(">I", d[pos + 4:pos + 8])[0]
    if cid == b"PLCE":
        name, path = d[pos + 8:pos + 8 + size].split(b"\0")[:2]
        print(name.decode(errors="replace") + "=" + path.decode(errors="replace"))
    pos += 8 + size + (size & 1)' "$ENV_FILE" 2>/dev/null
}
saved() { [[ $(stat -c %Y "$ENV_FILE" 2>/dev/null) != "$before" ]]; }
strip() { screen_part 0 0 205 75 | md5sum; }
is() { [[ $(strip) == "$1" ]]; }
isnt() { [[ $(strip) != "$1" ]]; }

# places_page: Settings/Environment... in GTK, the group Devices and Places
# (the fifth of the list); its first tab, Device List, edits the places
gtk_env_editor() {
    local window
    window=$(env_editor) && xprop -id "$window" WM_CLASS | grep -q '"dopus-dialog"' && printf '%s\n' "$window"
}
places_page() {
    gtk_env_open || return 1
    for _ in 1 2 3 4; do xd key Down; pause 0.3; done
    pause 1
}
# place_row <Home|End>: the first or the last row of the place list (the
# key of the text above the list leads into it)
place_row() { xd key alt+l; pause 0.5; xd key "$1"; pause 0.5; }
# close_editor <key>: the key that closes the editor (Use, Save, Cancel)
close_editor() {
    xd key "$1"
    wait_until "$(scaled 20)" no_env_editor || return 1
    pause 3
}
# DOpusTestPlace: is the first checkbox on the Hidden disks and media tab
# (the second of the group).
toggle_desktop_medium() {
    places_page || return 1
    gtk_env_tab 1
    xd mousemove $((X + 240)) $((Y + 71)) click 1; pause 0.5
    close_editor "$1"
}
add_place() { # <name> <directory>, over what the entries hold
    xd key alt+n; pause 0.3; xd key ctrl+a; xd type --delay 40 "$1"
    xd key alt+i; pause 0.3; xd key ctrl+a; xd type --delay 40 "$2"
    xd key alt+a; pause 1
}

listers_before=$(lister_ids)
goto_dir left "$P"
n0=$(devlist_count)
first0=$(row_title "$VOLUMES")
second0=$(row_title $((VOLUMES + 1)))
last0=$(row_title -1)
r=1
if [[ $first0 == "$HOME_TITLE" && $second0 == "ROOT (/):.."* ]]; then
    if [[ -d $TRASH/files ]]; then
        [[ $last0 == Trash ]] && r=0
    else
        [[ $last0 == "ROOT (/):.."* ]] && r=0
    fi
fi
step "the device list shows the places of the system in their order, HOME first" $r \
    "(first places ${first0:-?}, ${second0:-?}, last ${last0:-?}, $n0 rows)"

r=1
places_page && add_place TestPlace "$P//./Stuff dir/" && close_editor alt+u && r=0
n=$(devlist_count)
t=$(row_title -1)
[[ $n == $((n0 + 1)) && $t == *"..Stuff dir" ]] || r=1
step "a place added on the Device List page and Use: last in the device list" $r \
    "($n rows, last ${t:-?})"
r=1; listing | grep -q 'marker\.txt' && r=0
step "entering the new place shows its directory" $r

# A place in a directory with ':' in its name, as GVfs names its locations
# (AmigaDOS has the ':' as U+F03A): last in the device list, its title
# with ':', entering it shows its directory; removed again
mkdir -p "$P/sftp:host=a.example"; echo m > "$P/sftp:host=a.example/colon-marker.txt"
r=1
places_page && add_place ColonPlace "$P/sftp:host=a.example" && close_editor alt+u && r=0
t=$(row_title -1)
[[ $t == *"..sftp:host=a.example" ]] || r=1
step "a place in a directory with ':' in its name: last in the device list" $r "(last ${t:-?})"
r=1; listing | grep -q 'colon-marker\.txt' && r=0
step "entering that place shows its directory" $r
r=1
places_page && place_row End && xd key alt+r && pause 0.5 && close_editor alt+u && r=0
t=$(row_title -1)
[[ $t == *"..Stuff dir" ]] || r=1
step "that place removed: the place before it is last again" $r "(last ${t:-?})"

r=1
places_page && place_row End && xd key alt+v && pause 0.5 && close_editor alt+u && r=0
t=$(row_title -1)
t2=$(row_title -2)
[[ $t == "$last0" && $t2 == *"..Stuff dir" ]] || r=1
step "the place moved up comes before the place above it" $r "(last ${t:-?}, before it ${t2:-?})"

r=1
places_page && place_row Home && xd key alt+r && pause 0.5 && close_editor alt+u && r=0
n=$(devlist_count)
t=$(row_title "$VOLUMES")
[[ $n == "$n0" && $t == "$second0" ]] || r=1
step "HOME removed from the list goes from the device list" $r "($n rows, first place ${t:-?})"

before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
sleep 1.1
r=1
places_page && close_editor alt+s && wait_until "$(scaled 20)" saved && r=0
list=$(saved_places)
grep -qxF "TestPlace=$STUFF_PATH" <<< "$list" && ! grep -q "^HOME=" <<< "$list" || r=1
step "Save writes the list of its own, the directory cleaned up" $r "($(tr '\n' ' ' <<< "$list"))"

r=1
places_page && xd key alt+d && pause 0.5 && close_editor alt+u && r=0
n=$(devlist_count)
t=$(row_title "$VOLUMES")
[[ $n == "$n0" && $t == "$first0" ]] || r=1
step "Defaults and Use: the places of the system again" $r "($n rows, first place ${t:-?})"

# A damaged place at the end of the saved environment: a slash in its name
python3 -c 'import struct, sys
d = bytearray(open(sys.argv[1], "rb").read())
data = b"Bad/Name\0HOME:\0"
d += b"PLCE" + struct.pack(">I", len(data)) + data + b"\0" * (len(data) & 1)
d[4:8] = struct.pack(">I", len(d) - 8)
open(sys.argv[1], "wb").write(d)' "$ENV_FILE"
dopus_cmd "+LoadEnvironment $(aros_path "$ENV_FILE")"
wait_screen "$(scaled 30)" 2
pause 3
# the listers of the environment open again under new ids
listers_before=$(lister_ids)
t=$(row_title -2)
t2=$(row_title "$VOLUMES")
r=1; [[ $t == *"..Stuff dir" && $t2 == "$second0" ]] && places_page && close_editor Escape && r=0
step "LoadEnvironment of the saved environment brings its list back, the damaged place left out" $r \
    "(${t:-?}, first place ${t2:-?})"

# A medium (tests/mountns.py, in the mount namespace of run-tests.sh only),
# and one on /mnt/c that the device list leaves out: C: is an assign of the
# runtime
c=$(devlist_count)
empty=$(strip)
if python3 "$MOUNTNS" "$DOPUS_PID" mount /mnt "$MEDIUM" /mnt/c 2>/dev/null; then
    wait_until "$(scaled 30)" isnt "$empty"
    pause 3
    for _ in 1 2 3; do
        n=$(devlist_count)
        [[ $n == $((c + 1)) ]] && break
    done
    t=$(row_title -1)
    r=1; [[ $n == $((c + 1)) && $t == *"..${MEDIUM##*/}" ]] && r=0
    step "a mounted medium comes after the places, none for the medium named C" $r "($n rows, last ${t:-?})"
    r=1
    places_page && xd key alt+m && pause 0.5 && close_editor alt+u && r=0
    n=$(devlist_count)
    [[ $n == "$c" ]] || r=1
    step "Show mounted media off hides the medium" $r "($n rows, $c without the medium)"
    r=1
    setpath left "${MEDIUM##*/}:" && wait_until "$(scaled 10)" showing left "..${MEDIUM##*/}" && r=0
    t=$(lister_title left)
    pause 2
    isnt "$empty" || r=1
    step "hidden from the device list, the medium stays an assign and on the desktop" $r "(${t:-?})"
    r=1
    places_page && xd key alt+m && pause 0.5 && close_editor alt+u && r=0
    n=$(devlist_count)
    [[ $n == $((c + 1)) ]] || r=1
    step "Show mounted media on shows it again" $r "($n rows)"
    r=1
    toggle_desktop_medium alt+s && wait_until "$(scaled 15)" is "$empty" && r=0
    n=$(devlist_count)
    [[ $n == $((c + 1)) ]] || r=1
    step "Save on the Hidden disks and media tab hides the desktop icon and keeps the device list entry" $r
    r=1
    toggle_desktop_medium alt+u && wait_until "$(scaled 15)" isnt "$empty" && r=0
    step "clearing the saved checkbox on the second tab restores the desktop icon" $r
    # the lister leaves the medium, which then unmounts
    goto_dir left "$P"
    for _ in 1 2 3; do
        python3 "$MOUNTNS" "$DOPUS_PID" umount "$MEDIUM" /mnt/c /mnt && break
        pause 2
    done
    pause 3
else
    echo "SKIP Show mounted media: no mount namespace"
fi

r=1
places_page && add_place CancelPlace "$P" && close_editor Escape && r=0
n=$(devlist_count)
[[ $n == "$n0" ]] || r=1
step "a place added and Cancel change nothing" $r "($n rows)"

# Fonts is an assign of the runtime: the editor refuses it for another
# directory, and takes HOME with HOME:, which the device list shows
before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
sleep 1.1
r=1
places_page && add_place Fonts "$P" && add_place HOME "~" && close_editor alt+s &&
    wait_until "$(scaled 20)" saved && r=0
list=$(saved_places)
n=$(devlist_count)
t=$(row_title -1)
grep -qx "HOME=HOME:" <<< "$list" && ! grep -qi "^Fonts=" <<< "$list" && ! grep -q "^Bad/Name=" <<< "$list" &&
    [[ $n == $((n0 + 1)) && $t == "$HOME_TITLE" ]] || r=1
step "a place named like an assign of the runtime only for that assign: HOME with HOME:, no Fonts" $r \
    "($n rows, last ${t:-?}, saved: $(tr '\n' ' ' <<< "$list" | cut -c1-120))"

before=$(stat -c %Y "$ENV_FILE" 2>/dev/null)
sleep 1.1
r=1
places_page && xd key alt+d && pause 0.5 && close_editor alt+s && wait_until "$(scaled 20)" saved && r=0
list=$(saved_places)
n=$(devlist_count)
t=$(row_title "$VOLUMES")
[[ -z $list && $n == "$n0" && $t == "$first0" ]] || r=1
step "Defaults and Save: the places of the system, no list of its own in the saved environment" $r \
    "($n rows, first place ${t:-?}, saved: $(tr '\n' ' ' <<< "$list" | cut -c1-80))"
# The bookmarks of GTK and the recently used files of the test HOME, those
# of other tests put back at the end
BOOKMARKS=${XDG_CONFIG_HOME:-$HOME/.config}/gtk-3.0/bookmarks
XBEL=${XDG_DATA_HOME:-$HOME/.local/share}/recently-used.xbel
file_uri() { python3 -c 'import sys, urllib.parse; print("file://" + urllib.parse.quote(sys.argv[1]))' "$1"; }
for f in "$BOOKMARKS" "$XBEL"; do
    [[ -e $f ]] && mv "$f" "$f.places-test"
done
mkdir -p "${BOOKMARKS%/*}" "${XBEL%/*}"
printf '%s Test bookmark\nsftp://example.com/home Remote bookmark\n' "$(file_uri "$P/Stuff dir")" > "$BOOKMARKS"
printf '<?xml version="1.0" encoding="UTF-8"?>\n<xbel version="1.0">\n<bookmark href="%s" modified="%s"/>\n</xbel>\n' \
    "$(file_uri "$P/Stuff dir/marker.txt")" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" > "$XBEL"
n=$(devlist_count)
place_names=$(listing)
recent_link=$XDG_CACHE_HOME/dopus5/recent/marker.txt
r=1; [[ ! -L $recent_link ]] && r=0
step "opening the device list leaves the links in Recent alone" $r
# Trash, once a Delete made it, comes after Recent
after=0; [[ -d $TRASH/files ]] && after=1
t=$(row_title $((-2 - after)))
t2=$(row_title $((-1 - after)))
r=1
[[ $n == $((n0 + 1)) && $t == *"..Stuff dir" && $t2 == *"..recent" ]] && grep -q "Test bookmark" <<< "$place_names" &&
    ! grep -q "Remote bookmark" <<< "$place_names" && r=0
step "a local GTK bookmark is a place before Recent, a remote one is not" $r \
    "($n rows of $((n0 + 1)), ${t:-?}, last ${t2:-?}; bookmarks listed: $(grep -c 'bookmark' <<< "$place_names"))"
r=1; [[ $recent_link -ef "$P/Stuff dir/marker.txt" ]] && listing | grep -q 'marker\.txt' && r=0
step "Recent shows a recently used file of the desktop" $r
rm -f "$BOOKMARKS" "$XBEL"
for f in "$BOOKMARKS" "$XBEL"; do
    [[ -e $f.places-test ]] && mv "$f.places-test" "$f"
done
n=$(devlist_count)
r=1; [[ $n == "$n0" ]] && r=0
step "the bookmark gone: the places of the system again" $r "($n rows)"

goto_dir left "$P"
# a lister a double click in the device list may have opened goes again
close_new_listers "$listers_before"

finish gui-places
