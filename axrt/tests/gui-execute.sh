#!/usr/bin/env bash
# gui-execute.sh: Execute Command takes command lines of the Linux shell and
# runs them in the directory of the source lister; its Terminal button runs
# them in the terminal of the desktop, the Linux command runs one with the
# selected files as arguments, User Menu packs files with it, and NewShell
# opens the terminal. run-tests.sh puts a recording x-terminal-emulator first
# in PATH ("<working directory>|<arguments>" in
# $TEST_WORK/x-terminal-emulator.log), which runs the command it gets after
# -e with its output in $TEST_WORK/x-terminal-emulator.out.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
E=$TEST_WORK/exec
TERM_LOG=$TEST_WORK/x-terminal-emulator.log
TERM_OUT=$TEST_WORK/x-terminal-emulator.out
# files and a directory with characters of the shell in their names: made
# now, as a change in the directory of the lister makes it read the
# directory again, and while it does, it ignores a click into its path field
S="$E/sel \$(touch pwned)"
rm -rf "$E"; mkdir -p "$S"; rm -f "$TERM_LOG" "$TERM_OUT"
for n in '$(touch pwned).txt' '-dash.txt' 'a b.txt' "q'uote.txt"; do echo x > "$S/$n"; done
nothing_ran() { [[ -z $(find "$E" -name pwned) ]]; }
r=1; goto_dir left "$E" && r=0
step "the lister shows the test drawer" $r "($(lister_title left))"
# the left lister is the source
read -r -a g <<< "$(lister_window left)"
xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1

made() { [[ -s $E/pwd.txt ]]; }
execute_command 558 'touch made-by-execute; pwd > pwd.txt'; pause 1
r=1; wait_until "$(scaled 10)" made && [[ -e $E/made-by-execute && $(cat "$E/pwd.txt") == "$E" && ! -e $TERM_LOG ]] && r=0
step "OK runs a command line of the Linux shell in the directory of the source lister, without a terminal" $r "($(cat "$E/pwd.txt" 2>/dev/null))"

shown() { grep -qF "$1" "$TERM_OUT" 2>/dev/null; }
execute_command 628 'echo terminal-$((40 + 2))'; pause 1
r=1; wait_until "$(scaled 10)" shown "terminal-42" && grep -q "^$E|-e " "$TERM_LOG" && r=0
step "Terminal runs it in the terminal of the desktop, in that directory" $r "($(head -n 1 "$TERM_LOG" 2>/dev/null))"

# the end of the terminal (exit status, Enter) runs also after a syntax
# error in the command line
: > "$TERM_OUT"
execute_command 628 "echo 'unbalanced"; pause 1
r=1; wait_until "$(scaled 10)" shown "Press Enter to close" && r=0
step "the terminal shows the end also after a syntax error" $r "($(tr '\n' ' ' < "$TERM_OUT" 2>/dev/null))"

# The Linux command (a DOpus function, here from Execute Command with "+"):
# the selected files are the arguments of its command line, "$@", and the
# source directory is in $DOPUS_SOURCE; names with characters of the shell
# reach the program as they are, nothing runs from them, and a name that
# starts with "-" is no option
goto_dir left "$S"
wait_screen "$(scaled 20)" 1
xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1
click "$BUTTON_ALL"; pause 1
dopus_cmd "+Linux printf '<%s>' \"\$@\" \"\$DOPUS_SOURCE\" > args.txt"
got() { [[ -s $S/args.txt ]]; }
want="<\$(touch pwned).txt><./-dash.txt><a b.txt><q'uote.txt><$S>"
r=1; wait_until "$(scaled 10)" got && [[ $(cat "$S/args.txt") == "$want" ]] && nothing_ran && r=0
step "the Linux command gets the selected files and the source directory unchanged" $r "($(cat "$S/args.txt" 2>/dev/null))"

# User Menu, Pack tar.gz: the Linux command in the terminal, with the
# archive name asked for (with an apostrophe); the archive holds the selected
# files by their names. Menu strip of the screen: User Menu at x 224, Pack
# tar.gz at y 207
: > "$TERM_LOG"; : > "$TERM_OUT"
click "$BUTTON_ALL"; pause 1
xd mousemove 150 700 click 1; pause 0.4
xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 224 16; sleep 0.3
xd mousemove 234 207; sleep 0.3; xd mouseup 3
A="$S/Bob's pack.tar.gz"
r=1
if wait_until "$(scaled 20)" requester_window; then
    pause 1
    # the text field of the requester, 42 pixels above its bottom edge (the
    # buttons are below it): the requester opens without it active, and
    # letters typed then are the keys of the buttons (c is Cancel)
    read -r _ rx ry rw rh <<< "$(requester_window)"
    xd mousemove $((rx + rw / 2)) $((ry + rh - 42)) click 1; pause 0.3
    guard && xd type --delay 40 "Bob's pack" && xd key Return
    packed() { tar -tzf "$A" > /dev/null 2>&1; }
    wait_until "$(scaled 20)" packed && pause 1
    want=$(printf '%s\n' '$(touch pwned).txt' './-dash.txt' 'a b.txt' 'args.txt' "q'uote.txt" | sort)
    [[ $(tar -tzf "$A" 2>/dev/null | sort) == "$want" ]] && shown "a b.txt" && nothing_ran && r=0
fi
step "User Menu Pack tar.gz packs the selected files in a terminal" $r "($(tar -tzf "$A" 2>/dev/null | tr '\n' ' '))"

# NewShell (Opus menu): the terminal alone, in that directory
: > "$TERM_LOG"
xd mousemove 150 700 click 1; pause 0.4
xd mousedown 3; sleep 0.3; xd mousemove 15 15; sleep 0.3; xd mousemove 60 84; sleep 0.3; xd mouseup 3
termed() { grep -qF "$1" "$TERM_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" termed "$S|" && [[ $(tail -n 1 "$TERM_LOG") == "$S|" ]] && r=0
step "NewShell opens the terminal of the desktop" $r "($(tail -n 1 "$TERM_LOG" 2>/dev/null))"

finish gui-execute
