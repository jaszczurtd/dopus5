#!/usr/bin/env bash
# gui-eliza.sh: "help me eliza!" in Execute Command opens the console of the
# CLI (a GTK window of dopus-dialog) with Eliza awake, as the CLI of DOpus
# has her after that line: the banner, the line and her greeting, then the
# prompt. Lines typed after the prompt get her answers, "joshua" and the end
# of eliza mode work as in the CLI, and "quit" closes the console. The test
# reads the whole text of the console through the clipboard (Ctrl+A,
# Ctrl+C).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

console() { gtk_window_named 'DOpus 5 CLI'; }
no_console() { [[ -z $(console) ]]; }
consoles() { xd search --onlyvisible --name '^DOpus 5 CLI$' 2>/dev/null | wc -l; }

transcript() {
    focus_gtk_window "$(console)" || return 1
    xd key ctrl+a ctrl+c
    timeout 3 "$CLIPBOARD_PEER" read
}
transcript_is() { [[ $(transcript) == "$1" ]]; }

# say <line> <answer>: types the line after the prompt; the console then
# shows the answer and the prompt again
expected=
say() {
    focus_gtk_window "$(console)" || return 1
    xd type --delay 40 "$1"
    xd key Return
    expected+="$1"$'\n'"$2> "
    wait_until "$(scaled 10)" transcript_is "$expected"
}
detail() { printf '(%s)' "$(transcript | tail -n 3 | tr '\n' '|')"; }

expected=$'\nDirectory Opus 5 Command Line Interpreter v0.04\n© Copyright 1998 by Jonathan Potter\n\n'
expected+=$'> help me eliza!\nHow can I help you?\n\n> '
r=1
execute_command ok 'help me eliza!' && wait_until "$(scaled 20)" console &&
    wait_until "$(scaled 10)" transcript_is "$expected" && r=0
step "Execute Command wakes Eliza in the console of the CLI" $r "$(detail)"

r=1; say 'I feel sad' $'Do you often feel sad   \n' && r=0
step "Eliza answers a line with the rest of it" $r "$(detail)"

# A line of punctuation only is empty for Eliza; she must still find the
# keywords of the next line
r=1; say '?' $'What does that suggest to you?\n' && say 'thank you' $'You\'re welcome\n' && r=0
step "Eliza finds keywords after a line of punctuation only" $r "$(detail)"

r=1; say 'joshua' $'Greetings Professor Falken.\n' && say 'shut up' $'Ok. If you feel that way I\'ll shut up....\n' && r=0
step "joshua, and shut up ends eliza mode" $r "$(detail)"

r=1; say 'hello' $'Unknown command.\n' && r=0
step "without Eliza a line is an unknown command" $r "$(detail)"

# Execute Command again: the console that is up comes to the front
r=1
execute_command ok 'help me eliza!' && pause 2 && [[ $(consoles) == 1 ]] && transcript_is "$expected" && r=0
step "help me eliza! again keeps the one console" $r "($(consoles) consoles)"

r=1; say 'help me eliza!' $'How can I help you?\n\n' && r=0
step "help me eliza! in the console wakes her again" $r "$(detail)"

r=1
if focus_gtk_window "$(console)"; then
    xd type --delay 40 quit
    xd key Return
    wait_until "$(scaled 10)" no_console && alive && r=0
fi
step "quit closes the console" $r

finish gui-eliza
