#!/usr/bin/env bash
# gui-copy-stress.sh [rounds]: after gui-scenario.sh, copies a tree of 968
# files (8 of 24 MB) between the two listers in the background while shell
# commands create and delete files in both watched directories and both
# listers are scrolled; compares the copy with diff -r.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
ROUNDS=${1:-1}
M=$TEST_WORK/copy

make_tree() {
    local d f b
    rm -rf "$M"; mkdir -p "$M/src" "$M/dst"
    for d in $(seq 1 12); do
        mkdir -p "$M/src/dir$d/sub"
        for f in $(seq 1 60); do head -c $(((RANDOM % 64 + 1) * 1024)) /dev/urandom > "$M/src/dir$d/f$f.bin"; done
        for f in $(seq 1 20); do head -c $(((RANDOM % 16 + 1) * 1024)) /dev/urandom > "$M/src/dir$d/sub/s$f.bin"; done
    done
    for b in $(seq 1 8); do head -c $((24 * 1024 * 1024)) /dev/urandom > "$M/src/big$b.bin"; done
}

# files appear and vanish in both watched directories every 50 ms
churn() {
    local i=0
    while [[ -e $M/.churn ]]; do
        echo $i > "$M/src/ext_$((i % 7)).tmp"; echo $i > "$M/dst/ext_$((i % 5)).tmp"
        [[ $((i % 3)) == 0 ]] && rm -f "$M/src/ext_$(((i + 3) % 7)).tmp" "$M/dst/ext_$(((i + 2) % 5)).tmp"
        i=$((i + 1)); sleep 0.05
    done
    rm -f "$M"/src/ext_*.tmp "$M"/dst/ext_*.tmp
}

dst_state() { echo "$(find "$M/dst" -type f ! -name 'ext_*' | wc -l)-$(du -sb --exclude='ext_*' "$M/dst" | cut -f1)"; }
# the copy may start after the source lister finished a reread; a lost
# command never starts it, and the round fails on the empty destination
dst_started() { [[ -n $(find "$M/dst" -mindepth 1 ! -name 'ext_*' -print -quit) ]]; }

for r in $(seq 1 "$ROUNDS"); do
    make_tree
    setpath right "$(aros_path "$M/dst")/" && setpath left "$(aros_path "$M/src")/"
    pause 1
    wait_screen 300 2
    # the churn starts after the selection, so only unselected files vanish.
    # All and Copy are buttons of the bank: one click each, without typing
    # into the Execute Command requester while the listers reread
    click "$BUTTON_ALL"
    wait_screen 120 2
    touch "$M/.churn"; churn & cpid=$!
    click "$BUTTON_COPY"
    for _ in $(seq 1 20); do
        xd mousemove "$LIST_X" 300 click --repeat 6 --delay 20 5 click --repeat 6 --delay 20 4
        xd mousemove 1000 450 click --repeat 6 --delay 20 5 click --repeat 6 --delay 20 4
        sleep 0.3
    done
    # the copy has finished when the destination does not change for 6 s
    wait_until "$(scaled 60)" dst_started
    wait_stable 600 6 dst_state
    rm -f "$M/.churn"; wait $cpid
    r1=1; diff -r -x 'ext_*' "$M/src" "$M/dst" > /dev/null 2>&1 && r1=0
    step "round $r: copy with churn and scrolling ($(find "$M/src" -type f | wc -l) files)" $r1
    alive; step "round $r: DOpus alive" $?
done

finish gui-copy-stress
