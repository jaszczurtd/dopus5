#!/usr/bin/env bash
# gui-shell.sh: on Linux an AmigaDOS instruction of a button, a menu or a
# filetype is a command line of the Linux shell (Program/function_script.c,
# function_parse.c). A bank of tests/bank.py, opened with LoadButtons, has
# such buttons: the codes put in host paths and names quoted for the shell
# (names with characters of the shell stay as they are, nothing runs from
# them, also within $(...) or backquotes in "..."; "./" before a leading
# "-"), a soft link is the link, {s} and {d} directories, {o-} a name
# without its suffix, and a line too long for the maximum line length runs
# nothing; the flags
# of the function choose the directory (CD destination), a terminal (output
# window, wait for close: the end with the exit status) and output to a
# file (DOpus's text viewer). run-tests.sh puts a recording
# x-terminal-emulator first in PATH, which runs what it gets after -e.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
T=$(dirname "${BASH_SOURCE[0]}")
W=$TEST_WORK/shell
S="$W/sel \$(touch pwned)"
D=$W/dest
TERM_OUT=$TEST_WORK/x-terminal-emulator.out
rm -rf "$W"; mkdir -p "$S" "$D"; rm -f "$TERM_OUT"
# shellcheck disable=SC2016 # names with characters of the shell, literally
for n in '!;touch pwned.txt' '$(touch pwned).txt' '-dash.txt' 'a b.txt' "q'uote.txt"; do echo x > "$S/$n"; done
echo x > "$D/target.txt"; ln -s "$D/target.txt" "$S/zlink"
nothing_ran() { [[ -z $(find "$W" -name 'pwned*') ]]; }
LONG=$(printf 'x%.0s' $(seq 1 560))

# the bank: one column at the top right
BANK=$W/shell.bank
python3 "$T/bank.py" "$TEST_WORK/../run/DOpus5/Buttons/Vertical" "$BANK" "Shell test" 1000 60 140 \
    "args|0|1|printf '<%s>' {O} > args.txt" \
    "paths|0|1|printf '<%s>' {f} {s} {d} > paths.txt" \
    "strip|0|1|printf '<%s>' {o-} > strip.txt" \
    "subst|0|1|printf '<%s>' \"\$(basename {o})\" > subst.txt" \
    "backq|0|1|printf '<%s>' \"\`basename {o}\`\" > backq.txt" \
    "links|0|1|printf '<%s>' {F} > links.txt" \
    "long|0|1|printf '<%s>' {f} > long.txt # $LONG" \
    "term|65537|1|echo terminal-\$((40 + 2))" \
    "dest|64|1|pwd > pwd.txt" \
    "file|2|1|echo output-to-file"

# a destination lister on the right, the source on the left
lister_window right > /dev/null || { xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2; }
goto_dir right "$D"
goto_dir left "$S"
dopus_cmd "+LoadButtons $(aros_path "$BANK")"
bank() {
    local w
    w=$(xd search --onlyvisible --name '^Shell test$' 2>/dev/null | head -n 1)
    [[ -n $w ]] && xd getwindowgeometry --shell "$w" 2>/dev/null
}
r=1; wait_until "$(scaled 20)" bank && r=0
step "the test bank opens" $r
eval "$(bank)"
bx=$((X + WIDTH / 2)) by=$((Y + 13))
# press <button number>: the left lister is the source, all of it selected
press() {
    read -r -a g <<< "$(lister_window left)"
    xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1
    click "$BUTTON_ALL"; pause 1
    xd mousemove "$bx" $((by + 12 * $1)) click 1
}

press 0
got() { [[ -s $1 ]]; }
want="<!;touch pwned.txt><\$(touch pwned).txt><./-dash.txt><a b.txt><q'uote.txt><zlink>"
r=1; wait_until "$(scaled 10)" got "$S/args.txt" && [[ $(cat "$S/args.txt") == "$want" ]] && nothing_ran && r=0
step "{O} gives the selected names, quoted for the shell" $r "($(cat "$S/args.txt" 2>/dev/null))"

press 1
want="<$S/!;touch pwned.txt><$S/><$D/>"
r=1; wait_until "$(scaled 10)" got "$S/paths.txt" && [[ $(cat "$S/paths.txt") == "$want" ]] && nothing_ran && r=0
step "{f}, {s} and {d} give host paths" $r "($(cat "$S/paths.txt" 2>/dev/null))"

press 2
r=1; wait_until "$(scaled 10)" got "$S/strip.txt" && [[ $(cat "$S/strip.txt") == "<!;touch pwned>" ]] && nothing_ran && r=0
step "{o-} gives the name without its suffix" $r "($(cat "$S/strip.txt" 2>/dev/null))"

# shellcheck disable=SC2016 # a label
for b in 3:subst:'$(...)' 4:backq:backquotes; do
    IFS=: read -r n f what <<< "$b"
    press "$n"
    r=1; wait_until "$(scaled 10)" got "$S/$f.txt" && [[ $(cat "$S/$f.txt") == "<!;touch pwned.txt>" ]] && nothing_ran && r=0
    step "a name within $what in \"...\" stays one word, nothing runs from it" $r "($(cat "$S/$f.txt" 2>/dev/null))"
done

press 5
r=1; wait_until "$(scaled 10)" got "$S/links.txt" && grep -qF "<$S/zlink>" "$S/links.txt" &&
    ! grep -qF "target.txt" "$S/links.txt" && r=0
step "a soft link goes in as the link, not as its target" $r "($(cat "$S/links.txt" 2>/dev/null))"

# A line longer than the maximum line length: nothing runs (the name went
# in before, the end of the line was left out)
press 6
pause 3
r=1; [[ ! -e $S/long.txt ]] && r=0
step "a line too long for the maximum line length runs nothing" $r

press 7
shown() { grep -qF "$1" "$TERM_OUT" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" shown "terminal-42" && wait_until "$(scaled 5)" shown "Press Enter to close" && r=0
step "output window and wait for close: a terminal that shows the end" $r "($(tr '\n' ' ' < "$TERM_OUT" 2>/dev/null))"

press 8
r=1; wait_until "$(scaled 10)" got "$D/pwd.txt" && [[ $(cat "$D/pwd.txt") == "$D" ]] && r=0
step "CD destination runs it in the destination directory" $r "($(cat "$D/pwd.txt" 2>/dev/null))"

press 9
reader() { xd search --onlyvisible --name 'sh-out' 2>/dev/null | head -n 1; }
no_reader() { [[ -z $(reader) ]]; }
r=1; wait_until "$(scaled 15)" reader && r=0
step "output to a file goes to the text viewer" $r
# the viewer fills the screen: its close gadget in the top left corner
if [[ $r == 0 ]]; then
    eval "$(xd getwindowgeometry --shell "$(reader)" 2>/dev/null)"
    xd mousemove $((X + 16)) $((Y + 16)) click 1
fi
r=1; wait_until "$(scaled 10)" no_reader && r=0
step "the text viewer closes" $r

# the other tests need the screen as it was
dopus_cmd "+CloseButtons shell.bank"
no_bank() { ! bank > /dev/null; }
r=1; wait_until "$(scaled 10)" no_bank && r=0
step "the test bank closes" $r

finish gui-shell
