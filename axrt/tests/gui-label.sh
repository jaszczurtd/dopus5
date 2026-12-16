#!/usr/bin/env bash
# gui-label.sh: the name of a medium of the desktop changes in its Information
# window through UDisks2 (Library/linux_dialog_udisks.c), here the UDisks2 of
# the tests on the system bus of the run (udisks-fake.c, run-tests.sh). A
# medium the desktop mounted for the user (/media/<user>/<name>, from a
# device file): its Volume is a field with the name UDisks2 gives, a new
# name goes to UDisks2, and a message says that it shows once the medium is
# mounted again. A disk mounted elsewhere keeps its Volume to read, even
# when UDisks2 could rename it. tests/mountns.py mounts a tmpfs over /media
# and /mnt in the mount namespace of DOpus, and the media on them with a
# device file as their source.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
MOUNTNS=$(dirname "${BASH_SOURCE[0]}")/mountns.py
MEDIUM=/media/$(id -un)/DOpusLabel
DEVICE=/dev/dopus-test-disk
PLAIN=/mnt/DOpusPlain
PLAIN_DEVICE=/dev/dopus-test-plain

strip() { screen_part 0 0 205 75 | md5sum; }
is() { [[ $(strip) == "$1" ]]; }
isnt() { [[ $(strip) != "$1" ]]; }
udisks_log=$TEST_WORK/udisks-label.log
: > "$udisks_log"
fake_pid=
if [[ -n ${UDISKS_FAKE:-} ]]; then
    "$UDISKS_FAKE" "$udisks_log" "$DEVICE,ext4,DOpusLabel" "$PLAIN_DEVICE,ext4,DOpusPlain" \
        > "$TEST_WORK/udisks-label.out" 2>&1 &
    fake_pid=$!
    wait_until 5 grep -q '^ready' "$TEST_WORK/udisks-label.out" || { kill "$fake_pid"; fake_pid=; }
fi
# no medium and no UDisks2 left for the next tests after a failure
leave() {
    local d
    for d in "$MEDIUM" /media "$PLAIN" /mnt; do
        grep -q " $d tmpfs " "/proc/$DOPUS_PID/mounts" 2>/dev/null && python3 "$MOUNTNS" "$DOPUS_PID" umount "$d"
    done
    [[ -n $fake_pid ]] && kill "$fake_pid" 2>/dev/null
}
trap leave EXIT
copied() { xd key ctrl+a ctrl+c; pause 0.3; timeout 3 "$CLIPBOARD_PEER" read; }
name_window() { gtk_window_named 'Volume name'; }

wait_screen "$(scaled 20)" 1
screen_part 0 0 205 75 > "$TEST_WORK/label-empty.pnm"
empty=$(md5sum < "$TEST_WORK/label-empty.pnm")

# show <dir> <device> <mount point>: mounts the medium and reads where its
# icon is (mx, my)
show() {
    mx= my=
    python3 "$MOUNTNS" "$DOPUS_PID" mount "$1" --source "$2" "$3" && wait_until "$(scaled 30)" isnt "$empty" &&
        pause 2 || return 1
    screen_part 0 0 205 75 > "$TEST_WORK/label-shown.pnm"
    read -r mx my <<< "$(changed_centre "$TEST_WORK/label-empty.pnm" "$TEST_WORK/label-shown.pnm")"
    [[ -n $mx ]]
}
# information <name>: Icons/Information on the selected icon of the medium;
# its window focused
medium_info() { named_dialog "^Information: $info_name:?$"; }
information() {
    info_name=$1
    xd mousemove "$mx" "$my" click 1; pause 1
    screen_menu_on_selection 118 140 84
    wait_until "$(scaled 10)" medium_info && focus_gtk_window "$(medium_info)"
}
no_information() { [[ -z $(medium_info) ]]; }

r=1 name=none sent=none
if [[ -n $fake_pid ]] && show /media "$DEVICE" "$MEDIUM" && information DOpusLabel; then
    name=$(copied)
    xd key ctrl+a; xd type Renamed; xd key Return
    if wait_until "$(scaled 10)" name_window > /dev/null; then
        sent=$(tail -n 1 "$udisks_log")
        focus_gtk_window "$(name_window)" && xd key Return
        wait_until "$(scaled 10)" no_information && [[ $name == DOpusLabel &&
            $sent == "SetLabel $DEVICE Renamed interactive" ]] && r=0
    fi
fi
step "Information on a medium of the desktop: its name changes through UDisks2 and shows after the next mount" $r \
    "(name $name, UDisks2: $sent)"
pause 1
r=1; python3 "$MOUNTNS" "$DOPUS_PID" umount "$MEDIUM" /media && wait_until "$(scaled 30)" is "$empty" && r=0
step "unmounted, the medium of /media goes from the desktop" $r
pause 1

# under /mnt: not a medium the desktop mounted for the user
r=1 values=()
if [[ -n $fake_pid ]] && show /mnt "$PLAIN_DEVICE" "$PLAIN" && information DOpusPlain; then
    for _ in 1 2 3; do
        xd key Tab; pause 0.3
        [[ $(copied) == DOpusPlain* ]] && break
    done
    values+=("$(copied)")
    xd type x; pause 0.3
    values+=("$(copied)")
    xd key Escape
    wait_until "$(scaled 10)" no_information && [[ ${values[0]} == DOpusPlain* && ${values[1]} == "${values[0]}" ]] &&
        ! grep -q "$PLAIN_DEVICE" "$udisks_log" && r=0
fi
step "a disk mounted under /mnt keeps its Volume to read" $r "(values ${values[*]})"
pause 1
r=1; python3 "$MOUNTNS" "$DOPUS_PID" umount "$PLAIN" /mnt && wait_until "$(scaled 30)" is "$empty" && r=0
step "unmounted, the disk of /mnt goes from the desktop" $r

finish gui-label
