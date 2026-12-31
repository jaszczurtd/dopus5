#!/usr/bin/env bash
# gui-ftp-transfer.sh: files from and to an FTP server (ftp-server.c on
# 127.0.0.1, whose replies come as late as over a network): a lister of the
# server, and Copy in both directions with a file larger than 42 MB, whose
# percentage the module computes in another way (Modules/ftp/ftp_lister_xfer.c).
# At the end a lister of the root directory of the server closes, too, whose
# icon would have an empty name.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/ftp
TITLE=FTP:127.0.0.1
DELAY=${FTP_DELAY:-50}

rm -rf "$W"; mkdir -p "$W/server/pub" "$W/local"
head -c 48M /dev/urandom > "$W/server/pub/down.bin"
head -c 48M /dev/urandom > "$W/local/up.bin"
"$FTP_SERVER" "$W/server" "$W/log" "$DELAY" > "$W/port" 2>&1 &
server=$!
trap 'kill "$server"' EXIT
wait_until 5 grep -q '^port' "$W/port"
port=$(sed -n 's/^port //p' "$W/port")

ftp_lister() { xd search --onlyvisible --name "^$TITLE\$" | head -n 1; }
local_lister() { lister_window left | cut -d' ' -f1; }
# transfer <source lister> <destination lister> <file>: Copy of that file.
# The lister of the server lies over the right half of the other one
transfer() {
    local before
    make_source "$2" && make_source "$1" && wait_screen "$(scaled 10)" 1 || return 1
    before=$(screen_sum)
    remote_cmd "Select $3" && wait_until "$(scaled 10)" repainted "$before" || return 1
    remote_cmd Copy
}
repainted() { [[ $(screen_sum) != "$1" ]]; }
# arrived <command> <file>: the server has done that transfer, both
# directories hold the same file, and no dialog is open
arrived() { grep -q "^done $1 " "$W/log" && cmp -s "$W/server/pub/$2" "$W/local/$2" && no_dialog; }

# connect [<option>]: a lister of the server, with its directory read
listed() { [[ $(grep -c '^LIST' "$W/log") -gt $1 ]]; }
connect() {
    local lists
    lists=$(grep -c '^LIST' "$W/log")
    remote_cmd "FTPConnect HOST=127.0.0.1 PORT=$port USER=test PASS=test $1" &&
        wait_until "$(scaled 20)" ftp_lister && wait_until "$(scaled 10)" listed "$lists"
}
no_ftp_lister() { [[ -z $(ftp_lister) ]]; }

r=1
goto_dir left "$W/local" && activate_lister left && connect DIR=pub && r=0
alive || r=1
step "FTPConnect opens a lister of the server" $r "($(tr '\n' ' ' < "$W/log"))"
wait_screen "$(scaled 10)" 1

r=1
transfer "$(ftp_lister)" "$(local_lister)" down.bin && wait_until "$(scaled 60)" arrived RETR down.bin && r=0
alive || r=1
step "Copy fetches a file from the server" $r "($(grep '^done' "$W/log"))"
wait_screen "$(scaled 10)" 1

r=1
transfer "$(local_lister)" "$(ftp_lister)" up.bin && wait_until "$(scaled 60)" arrived STOR up.bin && r=0
alive || r=1
step "Copy sends a file to the server" $r "($(grep '^done' "$W/log"))"
wait_screen "$(scaled 10)" 1

r=1; connect && wait_screen "$(scaled 10)" 1 && r=0
alive || r=1
step "a second lister shows the root directory of the server" $r

r=1; remote_cmd "FTPQuit FORCE" && wait_until "$(scaled 20)" no_ftp_lister && r=0
pause 3
alive && ! grep -q '^CoreDumping:.*1' "/proc/$DOPUS_PID/status" || r=1
step "FTP Quit closes both" $r
grep '^done' "$W/log"
goto_dir left "$TEST_WORK"
rm -rf "$W/server" "$W/local"
finish gui-ftp-transfer
