#!/usr/bin/env bash
# gui-copy-tree.sh: Copy of a drawer whose tree has the names of a Linux
# source tree, after gui-longnames.sh: names that differ only in case,
# names with the characters of AmigaDOS patterns, nested drawers with names
# longer than a FileInfoBlock holds (two of them alike in their first 107
# characters), a deep path, UTF-8 and Latin-1 names, symbolic links (to a
# file, to a drawer, dangling, a loop), which copy as links, a drawer of
# 3000 files and an empty one: each copies whole, with no question. A name
# with a colon, which AmigaDOS cannot reach, asks once and is left out; the
# rest of its drawer copies. Last the whole tree is copied at once. Each
# requester is saved as a screenshot and skipped; the copy is compared with
# its source.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
T=$TEST_WORK/tree
S=$T/src
D=$TEST_WORK/tree-dst
D2=$TEST_WORK/tree-all

part() { printf "$1-%02d-" $(seq 1 "$2"); }
make_tree() {
    local i p
    rm -rf "$T" "$D" "$D2"; mkdir -p "$S" "$D" "$D2"
    mkdir -p "$S/case/Pod" "$S/case/pod"
    echo upper > "$S/case/hp2621A"; echo lower > "$S/case/hp2621a"
    echo P > "$S/case/Pod/x"; echo p > "$S/case/pod/y"
    mkdir -p "$S/links"
    echo target > "$S/links/target.txt"
    ln -s target.txt "$S/links/file-link"
    ln -s ../case "$S/links/dir-link"
    ln -s missing "$S/links/broken"
    ln -s loop "$S/links/loop"
    mkdir -p "$S/names/json [names]*?" "$S/names/cli-check #% "$'\xc5\xbc'
    for i in '~tilde.pcb' 'a~b' '(paren)' '[bracket]' 'hash#x' 'quest?x' 'star*x' 'pct%x' "quote'x" 'pipe|x'; do
        echo "$i" > "$S/names/$i"
    done
    mkdir -p "$S/colon"
    echo c > "$S/colon/colon:x"; echo a > "$S/colon/after"
    echo j > "$S/names/json [names]*?/f"; echo c > "$S/names/cli-check #% "$'\xc5\xbc/f'
    p="$S/long/L1-$(part long-drawer 10)end/L2-$(part long-drawer 9)end"
    mkdir -p "$p"; echo deep > "$p/F-$(part long-name 12)end.txt"
    p="$S/long/P-$(part same-prefix 9)"
    mkdir -p "${p}one" "${p}two"; echo one > "${p}one/f"; echo two > "${p}two/f"
    p=$S/deep
    for i in $(seq 1 12); do p="$p/level-$i-$(part deep 3)"; done
    mkdir -p "$p"; echo bottom > "$p/bottom.txt"
    mkdir -p "$S/utf8"
    echo u > "$S/utf8/za"$'\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87'.txt
    echo l > "$S/utf8/"$'\xe9t\xe9'.txt
    mkdir -p "$S/many"
    for i in $(seq 1 3000); do echo "$i" > "$S/many/file-$i"; done
    mkdir -p "$S/empty"
}

make_tree
r=1; right_lister && goto_dir left "$S" && goto_dir right "$D" && r=0
step "the listers show the tree and the empty destination" $r
wait_screen "$(scaled 20)" 2

# copy_one <drawer> <row>: Copy of one drawer of the tree (the row of the
# left lister, which lists the drawers by name) to the destination; each
# requester is saved and skipped, the copy ends when the destination stays
# the same for 10 s with no requester open; sets asked
state() { find "$D" -printf '%p %s\n' 2>/dev/null | md5sum; }
copy_one() {
    local id last now still=0
    asked=0 last=$(state)
    click "$BUTTON_NONE"; pause 0.5
    click_row $((ROW1 + $2 * ROW_STEP)); pause 0.5
    click "$BUTTON_COPY"
    for _ in $(seq 1 300); do
        if id=$(dialog_window); then
            asked=$((asked + 1))
            mkdir -p "$SHOT_DIR"
            xwd -silent -id "$id" 2>/dev/null | xwdtopnm 2>/dev/null |
                pnmtopng > "$SHOT_DIR/copy-tree-$1-$asked.png" 2>/dev/null
            xd windowfocus "$id"; pause 0.5; xd key s; pause 1
            still=0; continue
        fi
        now=$(state)
        if [[ $now == "$last" ]]; then
            still=$((still + 1)); ((still >= 10)) && break
        else
            still=0 last=$now
        fi
        sleep 1
    done
}

# compare <name> <source> <copy> <requesters expected>: the copy is its
# source, but for the name with a colon
compare() {
    diff -r --no-dereference "$2" "$3" > "$TEST_WORK/copy-tree-$1.diff" 2>&1
    grep -v "^Only in $S/colon: colon:x\$" "$TEST_WORK/copy-tree-$1.diff" > "$TEST_WORK/copy-tree-$1.rest"
    r=1
    [[ ! -s $TEST_WORK/copy-tree-$1.rest && $asked == "$4" ]] && r=0
    step "Copy of $1: the same as its source, $4 requesters" $r \
        "($asked requesters, $(wc -l < "$TEST_WORK/copy-tree-$1.diff") lines of differences)"
    sed -n 1,12p "$TEST_WORK/copy-tree-$1.diff" | LC_ALL=C sed 's/[^[:print:]\t]/?/g'
}

row=0
for c in case colon deep empty links long many names utf8; do
    copy_one "$c" $row
    row=$((row + 1))
    n=0; [[ $c == colon ]] && n=1
    compare "$c" "$S/$c" "$D/$c" $n
done

# The whole tree at once, from its parent drawer
r=1; goto_dir left "$T" && goto_dir right "$D2" && r=0
step "the listers show the parent of the tree and a new destination" $r
copy_one all 0
compare all "$S" "$D2/src" 1

finish gui-copy-tree
