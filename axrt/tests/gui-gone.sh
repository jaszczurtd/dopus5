#!/usr/bin/env bash
# gui-gone.sh: a lister whose directory another program deletes shows the
# nearest directory above it that still exists, as a Linux file manager does;
# before, it kept showing the files of the deleted directory, and functions on
# them did nothing. The lister title ends with the name of the directory shown.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
G=$TEST_WORK/gone

rm -rf "$G"; mkdir -p "$G/sub/deeper"
echo text > "$G/sub/deeper/file.txt"
setpath left "$(aros_path "$G/sub/deeper")"
wait_screen "$(scaled 20)" 1
r=1; showing left deeper && r=0
step "the lister shows the directory" $r "($(lister_title left))"

# two levels go at once
rm -rf "$G/sub"
r=1; wait_until "$(scaled 15)" showing left gone && r=0
step "after the directory is deleted, the lister shows the nearest one above it" $r "($(lister_title left))"

finish gui-gone
