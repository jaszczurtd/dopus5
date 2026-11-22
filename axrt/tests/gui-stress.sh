#!/usr/bin/env bash
# After gui-scenario.sh: scrolls a directory of 400 files with the wheel and
# moves the right lister window over the left one and back.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/many

rm -rf "$M"; mkdir -p "$M"
for i in $(seq -w 1 400); do echo "$i" > "$M/file$i.txt"; done
setpath left "$(aros_path "$M")/"; pause 1.5
xd mousemove "$LIST_X" 300
for _ in $(seq 1 15); do xd click --repeat 12 --delay 15 5; xd click --repeat 12 --delay 15 4; done
pause 1
alive; step "scroll 400 entries" $?

# the right lister window
right="" rx=0 ry=0
read -r right rx ry _ <<< "$(lister_window right)" || true
if [[ -n $right ]]; then
    for _ in 1 2 3; do
        for x in $(seq "$rx" -40 60); do xd windowmove "$right" "$x" "$ry"; done
        for x in $(seq 60 40 "$rx"); do xd windowmove "$right" "$x" "$ry"; done
    done
    pause 1
    alive; step "move window over lister (3 x)" $?
else
    step "move window over lister" 1 "(right lister window not found)"
fi

finish gui-stress
