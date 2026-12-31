#!/usr/bin/env bash
# gui-ftp-transfer.sh: files from and to an FTP server (ftp-server.c on
# 127.0.0.1, whose replies come as late as over a network): a lister of the
# server, and Copy in both directions with a file larger than 42 MB, whose
# percentage the module computes in another way (Modules/ftp/ftp_lister_xfer.c).
# When the server refuses the data connection, Copy asks whether to try again,
# and Move keeps the file.
# A lister of the root directory of the server closes, too, whose icon would
# have an empty name. The first connection of the module uses the saved options.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/ftp
TITLE=FTP:127.0.0.1
DELAY=${FTP_DELAY:-50}

rm -rf "$W"; mkdir -p "$W/server/pub" "$W/local"
head -c 48M /dev/urandom > "$W/server/pub/down.bin"
head -c 48M /dev/urandom > "$W/local/up.bin"
echo down > "$W/server/pub/down.txt"
echo up > "$W/local/up.txt"
: > "$W/server/pub/down.empty"
: > "$W/local/up.empty"
: > "$W/local/next.empty"
mkdir "$W/server/index"
yes "down.bin a file" | head -c 3000 > "$W/server/index/INDEX"
"$FTP_SERVER" "$W/server" "$W/log" "$DELAY" > "$W/port" 2>&1 &
server=$!
trap 'kill "$server"' EXIT
wait_until 5 grep -q '^port' "$W/port"
port=$(sed -n 's/^port //p' "$W/port")

ftp_lister() { xd search --onlyvisible --name "^$TITLE\$" | head -n 1; }
local_lister() { lister_window left | cut -d' ' -f1; }
# transfer <source lister> <destination lister> <file> [Move]: Copy of that file.
# The lister of the server lies over the right half of the other one
transfer() {
    local before
    make_source "$2" && make_source "$1" && wait_screen "$(scaled 10)" 1 || return 1
    before=$(screen_sum)
    remote_cmd "Select $3" && wait_until "$(scaled 10)" repainted "$before" || return 1
    # the lister takes no command until Select has ended
    wait_screen "$(scaled 10)" 1
    remote_cmd "${4:-Copy}"
}
repainted() { [[ $(screen_sum) != "$1" ]]; }
# arrived <command> <file>: the server has done that transfer, both
# directories hold the same file, and no dialog is open
arrived() { grep -q "^done $1 " "$W/log" && cmp -s "$W/server/pub/$2" "$W/local/$2" && no_dialog; }

# refused_transfer <source lister> <destination lister> <command> <file> <refused>:
# that Copy while the server refuses every data connection, then Try Again
# while it refuses only the commands <refused>
refused_transfer() {
    echo EPSV PASV PORT > "$W/log.refuse"
    transfer "$1" "$2" "$4" && wait_until "$(scaled 20)" new_dialog || return 1
    echo "$5" > "$W/log.refuse"
    answer_dialog t && wait_until "$(scaled 20)" arrived "$3" "$4"
}

# connect [<option>] [<scheme>]: a lister of the server, with its directory read
listed() { [[ $(grep -c '^LIST' "$W/log") -gt $1 ]]; }
connect() {
    local lists
    lists=$(grep -c '^LIST' "$W/log")
    remote_cmd "FTPConnect HOST=${2:-}127.0.0.1 PORT=$port USER=test PASS=test $1" &&
        wait_until "$(scaled 20)" ftp_lister && wait_until "$(scaled 10)" listed "$lists"
}
no_ftp_lister() { [[ -z $(ftp_lister) ]]; }
# ftp_quit: FTPQuit; the module does not take a command before it has ended
module_gone() { ! grep -qsx dopus_ftp "/proc/$DOPUS_PID"/task/*/comm; }
ftp_quit() {
    remote_cmd "FTPQuit FORCE" && wait_until "$(scaled 20)" no_ftp_lister && wait_until "$(scaled 20)" module_gone
}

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

r=1
refused_transfer "$(ftp_lister)" "$(local_lister)" RETR down.txt EPSV &&
    [[ $(grep -E '^(PASV|PORT)' "$W/log" | tail -n 1) == PASV ]] && r=0
alive || r=1
step "Copy from the server asks after a refused data connection" $r
if has_dialog; then answer_dialog a; fi
wait_screen "$(scaled 10)" 1

r=1
refused_transfer "$(local_lister)" "$(ftp_lister)" STOR up.txt "" && r=0
alive || r=1
step "Copy to the server asks, too" $r
if has_dialog; then answer_dialog a; fi
wait_screen "$(scaled 10)" 1

# An empty file is as large as nothing at all, which arrives after an error
skipped_move() {
    echo EPSV PASV PORT > "$W/log.refuse"
    transfer "$1" "$2" "$3" Move && answer_dialog s && wait_until "$(scaled 20)" no_dialog &&
        wait_screen "$(scaled 10)" 1
}
r=1
skipped_move "$(local_lister)" "$(ftp_lister)" up.empty && [[ -e $W/local/up.empty ]] &&
    skipped_move "$(ftp_lister)" "$(local_lister)" down.empty && [[ -e $W/server/pub/down.empty ]] && r=0
rm -f "$W/log.refuse"
alive || r=1
step "Move keeps an empty file that Skip leaves out" $r "($(cd "$W" && ls -d ./*/*.empty ./server/pub/*.empty 2> /dev/null | tr '\n' ' '))"
if has_dialog; then answer_dialog a; fi
wait_screen "$(scaled 10)" 1

# the file left out above is still selected
r=1
moved() { [[ -e $W/server/pub/$1 && ! -e $W/local/$1 ]]; }
both_moved() { moved up.empty && moved next.empty; }
transfer "$(local_lister)" "$(ftp_lister)" next.empty Move && wait_until "$(scaled 20)" both_moved && r=0
alive || r=1
step "Move sends empty files and deletes them here" $r
if has_dialog; then answer_dialog a; fi
wait_screen "$(scaled 10)" 1

r=1; connect && wait_screen "$(scaled 10)" 1 && r=0
alive || r=1
step "a second lister shows the root directory of the server" $r

r=1; ftp_quit && r=0
pause 3
alive && ! grep -q '^CoreDumping:.*1' "/proc/$DOPUS_PID/status" || r=1
step "FTP Quit closes both" $r

# The module fetches the file INDEX of a directory by default, but not one
# larger than the option INDEXSIZE. The options of the start before stay in
# memory, so each of the two starts needs other ones.
config=$TEST_WORK/../run/DOpus5/System/ftp.config
index_fetched() { grep -q '^RETR INDEX' "$W/log"; }
r=1
echo INDEXSIZE=1 > "$config"
connect DIR=index ftp:// && pause 3 && ! index_fetched && ftp_quit && r=0
rm -f "$config"
((r)) || { r=1; connect DIR=index ftp:// && wait_until "$(scaled 20)" index_fetched && r=0; }
pause 2
ftp_quit && alive || r=1
step "the first connection uses the saved options" $r "($(grep -c '^RETR INDEX' "$W/log") times INDEX)"
grep '^done' "$W/log"
goto_dir left "$TEST_WORK"
rm -rf "$W/server" "$W/local"
finish gui-ftp-transfer
