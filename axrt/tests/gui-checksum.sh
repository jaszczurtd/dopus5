#!/usr/bin/env bash
# gui-checksum.sh: the command Checksum (Checksums in the User Menu) shows
# the MD5, SHA-1, SHA-256 and SHA-512 sums of the selected files in a window
# of dopus-dialog (role dopus-checksum). Copy puts the SHA-256 sums on the
# clipboard as sha256sum prints them; an MD5 sum pasted into Compare chooses
# MD5, and Copy then gives the list of md5sum. Close closes the window.
# After gui-select.sh.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
C=$TEST_WORK/checksum
rm -rf "$C"; mkdir -p "$C"
printf 'first file\n' > "$C/a one.txt"
seq 1 400000 > "$C/b-two.bin"

r=1
goto_dir left "$C" && r=0
step "the lister shows the drawer" $r
wait_screen "$(scaled 20)" 2
activate_lister left
click "$BUTTON_ALL"; pause 0.5
dopus_cmd "+Checksum"

checksum_window() {
    local id
    id=$(comm -12 <(xd search --onlyvisible --name '^Checksums$' 2>/dev/null | sort) \
        <(xd search --onlyvisible --classname '^dopus-dialog$' 2>/dev/null | sort) | head -n 1)
    [[ -n $id ]] && echo "$id"
}
r=1; wait_until "$(scaled 20)" checksum_window && r=0
win=$(checksum_window)
step "Checksum opens the Checksums window for the selected files" $r "(window ${win:-none})"

# copied <text>: Copy (Alt+C) puts that text on the clipboard; Copy works
# once both files are read
clip() { timeout 3 "$CLIPBOARD_PEER" read 2>/dev/null; }
copied() {
    local n
    for n in $(seq 1 "$(scaled 20)"); do
        focus_gtk_window "$win" && xd key alt+c; pause 0.5
        [[ $(clip) == "$1" ]] && return 0
        pause 0.5
    done
    return 1
}
want=$(cd "$C" && sha256sum 'a one.txt' b-two.bin)
r=1; [[ -n $win ]] && copied "$want" && r=0
step "Copy gives the SHA-256 list of sha256sum" $r "($(clip | head -c 160 | tr '\n' '|'))"

# an MD5 sum typed into Compare chooses MD5
md5=$(md5sum < "$C/b-two.bin" | cut -d' ' -f1)
want=$(cd "$C" && md5sum 'a one.txt' b-two.bin)
r=1
if [[ -n $win ]] && focus_gtk_window "$win"; then
    xd key alt+o; xd type --delay 20 "$md5"; pause 1
    copied "$want" && r=0
fi
step "an MD5 sum in Compare chooses MD5, and Copy gives the list of md5sum" $r "($(clip | head -c 160 | tr '\n' '|'))"

no_checksum_window() { [[ -z $(checksum_window) ]]; }
r=1
if [[ -n $win ]] && focus_gtk_window "$win"; then
    xd key alt+l
    wait_until "$(scaled 10)" no_checksum_window && r=0
fi
step "Close closes the window" $r

goto_dir left "$TEST_WORK"
rm -rf "$C"
finish gui-checksum
