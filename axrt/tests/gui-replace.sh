#!/usr/bin/env bash
# gui-replace.sh: after gui-scenario.sh (two listers), copies a.txt, b.txt
# and c.txt onto a drawer that already has a.txt and b.txt, and answers the
# replace requester (Program/replace.c, an AsyncRequest), a dialog of the
# desktop, with its keys:
# Replace r, Replace All e, Skip s, Skip All k, Keep Both p, Replace If
# Newer l, Abort a (DoSimpleRequest gives each button the first letter no
# button before it has). Each button must do what it says: on 64-bit AROS
# the requester process once handed its long button codes to
# DoSimpleRequest as int, and Skip worked as Replace All, Abort as Skip.
# Keep Both copies the file under a free name (Program/function_support.c),
# Replace If Newer decides by the dates for the rest of the copy. Pause in
# the progress window of the desktop (Library/linux_dialog_helper.c, Alt+P)
# stops the copy at its next block or file until Resume (Alt+R).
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
# copy_all: selects all files of the left lister (All) and copies them
copy_all() {
    goto_dir left "$M/rep-src"
    click "$BUTTON_ALL"; pause 0.5
    click "$BUTTON_COPY"
}
# settled: no dialog, and none for 3 s more
settled() { no_dialog && pause 3 && no_dialog; }

rm -rf "$M"
reset
goto_dir right "$M/rep-dst"

# Skip on a.txt, then the requester for b.txt: Replace
copy_all
r=1
if answer_dialog s && answer_dialog r && wait_until "$(scaled 20)" settled; then
    is a old && is b new && is c new && r=0
fi
alive || r=1
step "replace requester: Skip leaves the file and asks for the next" $r

# Replace All: one requester, both replaced
reset
copy_all
r=1
if answer_dialog e && wait_until "$(scaled 20)" settled; then
    is a new && is b new && is c new && r=0
fi
alive || r=1
step "replace requester: Replace All replaces without asking again" $r

# Skip All: one requester, both kept, c.txt copied
reset
copy_all
r=1
if answer_dialog k && wait_until "$(scaled 20)" settled; then
    is a old && is b old && is c new && r=0
fi
alive || r=1
step "replace requester: Skip All keeps the existing files" $r

# Abort: one requester, nothing copied after it
reset
copy_all
r=1
if answer_dialog a && wait_until "$(scaled 20)" settled; then
    is a old && is b old && is c none && r=0
fi
alive || r=1
step "replace requester: Abort ends the copy" $r

# Keep Both: the new a.txt as "a (2).txt"; "b (2).txt" is there already,
# so the new b.txt goes in as "b (3).txt"
reset
echo "older b" > "$M/rep-dst/b (2).txt"
copy_all
r=1
if answer_dialog p && answer_dialog p && wait_until "$(scaled 20)" settled; then
    is a old && is b old && is c new && [[ $(cat "$M/rep-dst/a (2).txt" 2>/dev/null) == "new a" &&
        $(cat "$M/rep-dst/b (3).txt" 2>/dev/null) == "new b" && $(cat "$M/rep-dst/b (2).txt") == "older b" ]] && r=0
fi
alive || r=1
step "replace requester: Keep Both copies under a free name, a (2).txt and b (3).txt" $r "($(ls "$M/rep-dst" | tr '\n' ','))"

# Replace If Newer: one requester; the older a.txt is replaced, the newer
# b.txt stays
reset
touch -d '-2 days' "$M/rep-dst/a.txt"
touch -d '+2 days' "$M/rep-dst/b.txt"
copy_all
r=1
if answer_dialog l && wait_until "$(scaled 20)" settled; then
    is a new && is b old && is c new && r=0
fi
alive || r=1
step "replace requester: Replace If Newer replaces the older file and keeps the newer one" $r

# Pause while the requester for a.txt waits: after Replace the copy stops
# in a.txt or after it, before b.txt (no requester for it, c.txt not
# copied) until Resume
reset
copy_all
r=1
paused_still() { is b old && is c none && no_dialog; }
if wait_until "$(scaled 20)" new_dialog && wait_until "$(scaled 10)" progress_window; then
    xd windowfocus "$(progress_window)"; pause 0.5
    xd key alt+p; pause 1
    if answer_dialog r && pause 4 && paused_still; then
        xd windowfocus "$(progress_window)"; pause 0.5
        xd key alt+r
        answer_dialog r && wait_until "$(scaled 20)" settled && is a new && is b new && is c new && r=0
    fi
fi
alive || r=1
step "progress window: Pause stops the copy before its next file, Resume finishes it" $r \
    "(a $(cat "$M/rep-dst/a.txt" 2>/dev/null), b $(cat "$M/rep-dst/b.txt" 2>/dev/null), c $(cat "$M/rep-dst/c.txt" 2>/dev/null))"
# A failed step leaves no paused copy for the next test: Abort in the
# requester and in the progress window
if ((r)); then
    has_dialog && answer_dialog a
    if [[ -n $(progress_window) ]]; then
        xd windowfocus "$(progress_window)"; pause 0.5
        xd key alt+a
    fi
    wait_until "$(scaled 20)" settled
fi

finish gui-replace
