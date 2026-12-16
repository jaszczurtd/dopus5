#!/usr/bin/env bash
# gui-info.sh: the pop-up menu of a drawer in the left lister.
# Get sizes on a drawer of 40000 files: the bar of the progress window
# (dopus-dialog, role dopus-progress) fills step by step while the drawer is
# scanned, not at once, and the lister shows the size of the drawer at the
# end. Information on a drawer of Linux: the Information window of the Linux
# desktop (dopus-dialog), not the icon information of Intuition, with what
# Linux tells of the drawer (fields read through the clipboard); read only
# access for others chosen there and OK change its permissions. A drawer
# with an Amiga icon of its own keeps the icon information, which edits
# that icon.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
I=$TEST_WORK/info
rm -rf "$I"
mkdir -p "$I/a-dir/sub" "$I/c-dir"
head -c 3000 /dev/zero > "$I/a-dir/one"
head -c 5000 /dev/zero > "$I/a-dir/two"
head -c 2000 /dev/zero > "$I/a-dir/sub/three"
chmod 0755 "$I/a-dir"
echo text > "$I/b-file.txt"
# c-dir has an icon of its own (the default drawer icon of the run directory)
cp "$TEST_WORK/../run/USERSYS/Prefs/Env-Archive/SYS/def_Drawer.info" "$I/c-dir.info"
# a2-big: 400 drawers of 100 files (sparse, sizes of 1000 bytes and more)
python3 -c 'import os, sys
for d in range(400):
    os.makedirs("%s/d%03d" % (sys.argv[1], d))
    for f in range(100):
        with open("%s/d%03d/f%02d" % (sys.argv[1], d, f), "wb") as o:
            o.truncate(1000 + d * 100 + f)' "$I/a2-big"
big_bytes=$(find "$I/a2-big" -type f -printf "%s\n" | awk '{ s += $1 } END { print s }')

goto_dir left "$I"
wait_screen "$(scaled 20)" 1
popup_shown_after() { [[ -n $(new_windows "$1") ]]; }
# popup_item <row y> <item y>: hold the right button on a row of the left
# lister, release it on the item in the mapped pop-up window. A lister
# that reads its drawer again (after a change on the disk) opens no menu:
# then once the screen is still, up to two more tries
popup_item() {
    local before try menu
    for try in 1 2 3; do
        before=$(windows_now)
        xd mousemove "$LIST_X" "$1"; pause 0.3; xd mousedown 3
        if wait_until "$(scaled 5)" popup_shown_after "$before"; then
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
# Item centres from the top of a drawer's pop-up menu.
ITEM_INFO=42 ITEM_GETSIZES=172
# listing: the entries of the left lister as PrintDir prints them
listing() {
    : > "$TEST_WORK/lp.out"
    activate_lister left
    dopus_cmd "+PrintDir"
    wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out"
    cat "$TEST_WORK/lp.out"
}
# progress_window: the progress window of the lister (dopus-dialog, role
# dopus-progress), as its X window id
progress_window() {
    local id
    for id in $(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null); do
        if [[ $(xprop -id "$id" -notype WM_WINDOW_ROLE 2>/dev/null) == 'WM_WINDOW_ROLE = "dopus-progress"' ]]; then
            echo "$id"
            return 0
        fi
    done
    return 1
}
# bar_percent <window>: how full the progress bar of that window is (xwdlines)
bar_percent() {
    local X Y WIDTH HEIGHT SCREEN WINDOW
    eval "$(window_shell "$1")"
    xwd -silent -id "$1" > "$TEST_WORK/bar.xwd" 2> /dev/null &&
        "$XWDLINES" "$TEST_WORK/bar.xwd" 0 0 "$WIDTH" "$HEIGHT" bar 2> /dev/null
}

# Get sizes on a2-big; the bar while the window is open
samples=()
popup_item "$ROW2" "$ITEM_GETSIZES"
wait_until "$(scaled 10)" progress_window
while win=$(progress_window); do
    p=$(bar_percent "$win") && [[ -n $p ]] && samples+=("$p")
    sleep 0.2
done
r=1
[[ ${#samples[@]} -ge 2 && ${samples[0]} -lt 90 && ${samples[-1]} -gt ${samples[0]} ]] && r=0
step "Get sizes: the progress bar fills while the drawer is scanned" $r "(percent: ${samples[*]})"
size=$(listing | awk '$1 == "a2-big" { gsub(",", "", $2); print $2 }')
r=1; [[ $size == "$big_bytes" ]] && r=0
step "Get sizes: the size of the drawer" $r "($size, files $big_bytes)"

# Information on a-dir (the first row)
info_dialog() { named_dialog '^Information: a-dir$'; }
no_info_dialog() { [[ -z $(info_dialog) ]]; }
# field: the text of the focused field of the dialog, through the clipboard
field() {
    xd key ctrl+a ctrl+c; pause 0.3
    timeout 3 "$CLIPBOARD_PEER" read
}
# field_from <text>: the values of the window are text to read, and its
# default button has the keyboard when it opens; Tab goes round to the
# value with that text
field_from() {
    for _ in {1..6}; do
        xd key Tab; pause 0.3
        [[ $(field) == "$1" ]] && return 0
    done
    return 1
}
before=$(windows_now)
popup_item "$ROW1" "$ITEM_INFO"
r=1; id=""
if wait_until "$(scaled 20)" info_dialog > /dev/null; then
    id=$(info_dialog)
    pause 1
    [[ -z $(new_windows "$before") ]] && r=0
fi
step "Information on a drawer: the window of the Linux desktop, no window of Intuition" $r

# The fields from the first: Name, Type, Location, Contents, Modified,
# Accessed, Owner, Group, File system, Free space, Permissions
fields=()
if [[ -n $id ]] && wait_until "$(scaled 5)" focus_gtk_window "$id" && field_from a-dir; then
    fields+=(a-dir)
    for _ in {2..11}; do
        xd key Tab; pause 0.3
        fields+=("$(field)")
    done
fi
mode=$(stat -c %a "$I/a-dir")
want=("a-dir" "Folder (inode/directory)" "$(realpath "$I")" "" "" "" \
    "$(id -un) ($(id -u))" "$(id -gn) ($(id -g))" "" "" "$(stat -c %A "$I/a-dir") ($(printf %04o "0$mode"))")
r=0
for i in 0 1 2 6 7 10; do [[ ${fields[i]-} == "${want[i]}" ]] || r=1; done
[[ ${fields[3]-} =~ ^4\ items,\ totalling\ 10[.,]0\ kB\ \(10[,.]?000\ bytes\)$ ]] || r=1
[[ -n ${fields[4]-} && -n ${fields[5]-} && ${fields[8]-} == *" on /"* && ${fields[9]-} == *" of "* ]] || r=1
step "Information on a drawer: name, type, location, contents, owner, group and permissions of Linux" $r \
    "($(printf '[%s] ' "${fields[@]}"))"

# Access by others (its key t): the fifth choice, Read (the first, No
# access, then four down); then OK
r=1
if [[ -n $id ]] && focus_gtk_window "$id"; then
    xd key alt+t; pause 0.3
    xd key Home Down Down Down Down; pause 0.3
    xd key alt+o
    wait_until "$(scaled 10)" no_info_dialog && pause 1 &&
        [[ $(stat -c %a "$I/a-dir") == 754 ]] && alive && r=0
fi
step "Information: read only for others and OK set the permissions of the drawer" $r \
    "(mode $mode -> $(stat -c %a "$I/a-dir"))"
[[ -n $(info_dialog) ]] && focus_gtk_window "$(info_dialog)" && xd key Escape
chmod 0755 "$I/a-dir"
# the lister reads the drawer again after the change
wait_screen "$(scaled 10)" 1

# c-dir (the third row: the lister shows the drawers first) with an icon of
# its own: the icon information, closed with its close button
icon_window() { named_window 'c-dir'; }
no_icon_window() { [[ -z $(icon_window) ]]; }
before=$(windows_now)
menu=shown
popup_item "$ROW3" "$ITEM_INFO" || menu=none
r=1 g=() shown=""
if wait_until "$(scaled 20)" icon_window > /dev/null; then
    pause 2
    shown=$(named_dialog '^Information: c-dir$')
    read -r -a g <<< "$(icon_window)"
    xd mousemove $((g[1] + 16)) $((g[2] + 16)) click 1
    wait_until "$(scaled 10)" no_icon_window && [[ -z $shown ]] && r=0
else
    shown=$(named_dialog '^Information: c-dir$')
fi
[[ -n $shown ]] && focus_gtk_window "$shown" && xd key Escape
names=$(for w in $(new_windows "$before"); do xd getwindowname "$w" 2>/dev/null; done | paste -sd ,)
step "Information on a drawer with an icon of its own: the icon information, which closes" $r \
    "(menu: $menu; icon window: ${g[*]:-none}; Linux dialog: ${shown:-none}; new windows: ${names:-none})"

# Icons / Information on the selected ROOT disk, through the screen menu.
xd mousemove 97 31 click 1; pause 0.5
screen_menu_on_selection 111 156 84
r=1; fields=()
volume_dialog() { named_dialog '^Information: ROOT:$'; }
if wait_until "$(scaled 10)" volume_dialog && focus_gtk_window "$(volume_dialog)" && field_from ROOT:; then
    fields=(ROOT:)
    for _ in {1..9}; do
        xd key Tab; pause 0.2
        fields+=("$(field)")
        [[ ${fields[-1]} == "$(findmnt -no FSTYPE /)" ]] && break
    done
    [[ ${fields[0]} == ROOT: && " ${fields[*]} " == *" / "* && ${fields[-1]} == "$(findmnt -no FSTYPE /)" ]] && r=0
fi
step "Icons/Information opens a GTK dialog for ROOT showing the selected volume, mount and file system" "$r" \
    "($(printf '[%s] ' "${fields[@]}"))"

# The used and the available space of / as a pie: its parts in the share of
# the Use% of df (in tenths of a percent, rounded up)
r=1 parts=() permille=
if [[ -n $(volume_dialog) ]]; then
    read -r used avail < <(df -B1 --output=used,avail / | tail -n 1)
    permille=$(((used * 1000 + used + avail - 1) / (used + avail)))
    read -r -a parts <<< "$(pie_parts "$(volume_dialog)")"
    pie_share_ok "${parts[@]}" "$permille" && r=0
    focus_gtk_window "$(volume_dialog)" && xd key Escape
fi
step "Information on ROOT shows its used and available space as a pie in the share of df" "$r" \
    "(pie ${parts[*]:-none}, used $permille per mille)"

rm -rf "$I"
finish gui-info
