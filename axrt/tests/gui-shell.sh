#!/usr/bin/env bash
# gui-shell.sh: on Linux an AmigaDOS instruction of a button, a menu or a
# filetype is a command line of the Linux shell (Program/function_script.c,
# function_parse.c). A bank of tests/bank.py, opened with LoadButtons, has
# such buttons: the codes put in host paths and names quoted for the shell
# (names with characters of the shell stay as they are, nothing runs from
# them, also within $(...) or backquotes in "..."; "./" before a leading
# "-"; a ':' of a Linux name stays ':', also in names copied to the
# clipboard), a soft link is the link, {s} and {d} directories, {o-} a name
# without its suffix, and a line too long for the maximum line length runs
# nothing; the flags
# of the function choose the directory (CD destination), a terminal (output
# window, wait for close: the end with the exit status) and output to a
# file (DOpus's text viewer). run-tests.sh puts a recording
# x-terminal-emulator first in PATH, which runs what it gets after -e.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/shell
S="$W/sel \$(touch pwned)"
D=$W/dest
TERM_OUT=$TEST_WORK/x-terminal-emulator.out
rm -rf "$W"; mkdir -p "$S" "$D"; rm -f "$TERM_OUT"
# shellcheck disable=SC2016 # names with characters of the shell, literally
for n in '!;touch pwned.txt' '$(touch pwned).txt' '-dash.txt' 'a b.txt' 'c:olon.txt' "q'uote.txt"; do echo x > "$S/$n"; done
echo x > "$D/target.txt"; ln -s "$D/target.txt" "$S/zlink"
nothing_ran() { [[ -z $(find "$W" -name 'pwned*') ]]; }
LONG=$(printf 'x%.0s' $(seq 1 560))

# A doubled opening brace encodes one literal byte. The editor can save
# longer source instructions when the expanded command fits the configured limit.
literal=$(printf '%0360d' 0)
literal=${literal//0/\{}
encoded=${literal//\{/\{\{}
shell_template="printf '%s' '' > size1023.txt"
long_digits=$((1023 - ${#shell_template}))
long_value=$(printf "%0${long_digits}d" 0)
var_value=$(printf '%0700d' 0)
var_file=$RUN_DIR/USERSYS/Prefs/Env-Archive/DOpusShellLimitTest
printf '%s' "$var_value" > "$var_file"
line_at_limit() {
    local prefix="printf complete > $2" pad
    printf -v pad '%*s' "$(($1 - ${#prefix}))" ''
    printf '%s%s' "$prefix" "$pad"
}

# a destination lister on the right, the source on the left
lister_window right > /dev/null || { xd mousemove 1100 600 click --repeat 2 --delay 200 1; pause 2; }
goto_dir right "$D"
goto_dir left "$S"
# the bank: one column at the top right
BANK=$W/shell.bank
r=1
load_bank "$BANK" "Shell test" \
    "args|0|1|printf '<%s>' {O} > args.txt" \
    "paths|0|1|printf '<%s>' {f} {s} {d} > paths.txt" \
    "strip|0|1|printf '<%s>' {o-} > strip.txt" \
    "subst|0|1|printf '<%s>' \"\$(basename {o})\" > subst.txt" \
    "backq|0|1|printf '<%s>' \"\`basename {o}\`\" > backq.txt" \
    "links|0|1|printf '<%s>' {F} >> links.txt" \
    "long|0|1|printf '<%s>' {f} > long.txt # $LONG" \
    "term|65537|1|echo terminal-\$((40 + 2))" \
    "dest|64|1|pwd > pwd.txt" \
    "file|2|1|echo output-to-file" \
    "encoded|32|1|printf '%s' '$encoded' > complete.txt" \
    "511|32|1|$(line_at_limit 511 size511.txt)" \
    "512|32|1|$(line_at_limit 512 size512.txt){vDOpusShellUnsetTest}" \
    "513|32|1|$(line_at_limit 513 size513.txt)" \
    "1023|32|1|printf '%s' '$long_value' > size1023.txt" \
    "var|32|1|printf '%s' '{vDOpusShellLimitTest}' > variable.txt" && r=0
step "the test bank opens" $r
eval "$(test_bank_window "Shell test")"
bx=$((X + WIDTH / 2)) by=$((Y + 13))
# press <button number>: the left lister is the source, all of it selected
press() {
    activate_lister left
    click "$BUTTON_ALL"; pause 1
    xd mousemove "$bx" $((by + 12 * $1)) click 1
}

press 0
got() { [[ -s $1 ]]; }
want="<!;touch pwned.txt><\$(touch pwned).txt><./-dash.txt><a b.txt><c:olon.txt><q'uote.txt><zlink>"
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
# Long absolute paths split {F} into several commands. Wait for the last
# selected name before checking the paths from all batches.
r=1; wait_until "$(scaled 10)" grep -qF "<$S/zlink>" "$S/links.txt" &&
    ! grep -qF "target.txt" "$S/links.txt" && r=0
step "a soft link goes in as the link, not as its target" $r "($(cat "$S/links.txt" 2>/dev/null))"
r=1; grep -qF "<$S/c:olon.txt>" "$S/links.txt" && r=0
step "a host path of a name with ':' keeps the ':'" $r "($(cat "$S/links.txt" 2>/dev/null))"

# Shift with Right Amiga (the right Windows key) and C: the names of the
# selected entries go to the clipboard, which Linux programs get with ':'
clip_has() { timeout 3 "$CLIPBOARD_PEER" read | grep -qxF "$1"; }
activate_lister left
click "$BUTTON_ALL"; pause 1
# With Marco the All button can take keyboard focus. The lister handles
# the shortcut, so focus it again after changing the selection.
activate_lister left
xd key shift+Super_R+c
r=1; wait_until "$(scaled 10)" clip_has 'c:olon.txt' && r=0
step "names copied to the clipboard keep the ':' of a Linux name" $r \
    "($(timeout 3 "$CLIPBOARD_PEER" read 2>/dev/null | tr '\n' ' '))"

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
r=1; close_reader 'sh-out' && r=0
step "the text viewer closes" $r

press 10
r=1; wait_until "$(scaled 10)" got "$S/complete.txt" && [[ $(cat "$S/complete.txt") == "$literal" ]] && r=0
step "a source instruction longer than 512 bytes expands and executes in full" $r

for n in 511 512; do
    press "$((n - 500))"
    r=1; wait_until "$(scaled 10)" got "$S/size$n.txt" && [[ $(cat "$S/size$n.txt") == complete ]] && r=0
    step "a $n-byte command fits the configured 512-byte limit" $r
done
press 13
pause 2
r=1; [[ ! -e $S/size513.txt ]] && r=0
step "an over-limit literal command is refused as a whole" $r
press 15
pause 2
r=1; [[ ! -e $S/variable.txt ]] && r=0
step "a variable that expands beyond the limit is refused as a whole" $r

# GTK Environment, Terminal tab (the first of the group Programs, the
# seventh of the list), Max. line length. Use applies the value only to
# this session. Restore the original limit before the next test.
set_line_limit() {
    local editor
    screen_menu 158 186 96
    wait_until "$(scaled 20)" env_editor >/dev/null || { echo "Environment did not open"; return 1; }
    editor=$(env_editor)
    wait_until "$(scaled 5)" focus_gtk_window "$editor" || { echo "Environment did not gain focus"; return 1; }
    xd mousemove --window "$editor" 46 25 click 1 key Home
    xd key --repeat 6 --delay 100 Down
    pause 0.6
    xd key alt+l ctrl+a ctrl+c
    pause 0.3
    local current
    current=$(timeout 3 "$CLIPBOARD_PEER" read)
    if [[ $current != "$2" ]]; then
        echo "Expected Max. line length $2, read '$current'"
        xd key Escape
        return 1
    fi
    xd key ctrl+a BackSpace
    xd type --clearmodifiers --delay 60 "$1"
    xd key ctrl+a ctrl+c; pause 0.3
    current=$(timeout 3 "$CLIPBOARD_PEER" read)
    if [[ $current != "$1" ]]; then
        echo "Expected the edited limit $1, read '$current'"
        xd key Escape
        return 1
    fi
    xd key Tab
    pause 0.3; xd key alt+u
    wait_until "$(scaled 12)" no_env_editor
}
r=1; var_result=1
if set_line_limit 1024 512; then
    press 14
    wait_until "$(scaled 10)" got "$S/size1023.txt" && [[ $(cat "$S/size1023.txt") == "$long_value" ]] && r=0
    press 15
    wait_until "$(scaled 10)" got "$S/variable.txt" && [[ $(cat "$S/variable.txt") == "$var_value" ]] && var_result=0
fi
step "raising Max. line length executes the entire 1023-byte instruction" $r
step "a 700-byte variable expands in full at the higher limit" $var_result
rm -f -- "$var_file"
r=1; set_line_limit 512 1024 && r=0
step "the default command line limit is restored" $r

# the other tests need the screen as it was
r=1; close_bank "$BANK" "Shell test" && r=0
step "the test bank closes" $r

finish gui-shell
