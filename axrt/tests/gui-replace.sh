#!/usr/bin/env bash
# gui-replace.sh: after gui-scenario.sh (two listers), copies a.txt, b.txt
# and c.txt onto a drawer that already has a.txt and b.txt, and answers the
# replace requester (Program/replace.c, an AsyncRequest) with its keys:
# Replace r, Replace All e, Skip s, Skip All k, Abort a (DoSimpleRequest
# gives each button the first letter no button before it has). Each button
# must do what it says: on 64-bit AROS the requester process once handed its
# long button codes to DoSimpleRequest as int, and Skip worked as Replace
# All, Abort as Skip.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/replace

# reset: new files in rep-src, old a.txt and b.txt in rep-dst (the drawers
# stay: the listers show them; names of their own, as goto_dir knows a
# drawer by its last name)
reset() {
    mkdir -p "$M/rep-src" "$M/rep-dst"
    rm -f "$M"/rep-src/* "$M"/rep-dst/*
    local f
    for f in a b c; do echo "new $f" > "$M/rep-src/$f.txt"; done
    for f in a b; do echo "old $f" > "$M/rep-dst/$f.txt"; done
}
# is <file> <new|old|none>: state of a file in dst
is() {
    case $2 in
    none) [[ ! -e $M/rep-dst/$1.txt ]] ;;
    *) [[ $(cat "$M/rep-dst/$1.txt" 2>/dev/null) == "$2 $1" ]] ;;
    esac
}
# answer <key>: waits for a replace requester other than the one answered
# before (last_req), activates it and presses the key
last_req=
new_requester() { local id; read -r id _ <<< "$(requester_window)" && [[ $id != "$last_req" ]]; }
answer() {
    wait_until "$(scaled 20)" new_requester || return 1
    pause 1.2
    read -r last_req _ <<< "$(requester_window)" || return 1
    xd windowfocus "$last_req"; pause 0.5
    xd key "$1"
}
# copy_all: selects all files of the left lister (All) and copies them
copy_all() {
    goto_dir left "$M/rep-src"
    click "$BUTTON_ALL"; pause 0.5
    click "$BUTTON_COPY"
}
# settled: no requester, and none for 3 s more
settled() { no_requester && pause 3 && no_requester; }

rm -rf "$M"
reset
goto_dir right "$M/rep-dst"

# Skip on a.txt, then the requester for b.txt: Replace
copy_all
r=1
if answer s && answer r && wait_until "$(scaled 20)" settled; then
    is a old && is b new && is c new && r=0
fi
alive || r=1
step "replace requester: Skip leaves the file and asks for the next" $r

# Replace All: one requester, both replaced
reset; last_req=
copy_all
r=1
if answer e && wait_until "$(scaled 20)" settled; then
    is a new && is b new && is c new && r=0
fi
alive || r=1
step "replace requester: Replace All replaces without asking again" $r

# Skip All: one requester, both kept, c.txt copied
reset; last_req=
copy_all
r=1
if answer k && wait_until "$(scaled 20)" settled; then
    is a old && is b old && is c new && r=0
fi
alive || r=1
step "replace requester: Skip All keeps the existing files" $r

# Abort: one requester, nothing copied after it
reset; last_req=
copy_all
r=1
if answer a && wait_until "$(scaled 20)" settled; then
    is a old && is b old && is c none && r=0
fi
alive || r=1
step "replace requester: Abort ends the copy" $r

finish gui-replace
