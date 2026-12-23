#!/usr/bin/env bash
# gui-longnames.sh: names of Linux longer than the 107 characters of a
# FileInfoBlock (up to 255 bytes), after gui-wrap.sh. The runtime cuts them
# there; DOpus takes them whole from the directory (Program/linux_launch.c,
# buffers.c), the runtime takes a cut name back (AxRT 079), and the
# functions keep room for them (FUNC_PATH_LEN). Print hands the whole names
# to lp (the lp of run-tests.sh records them in $TEST_WORK/lp.log), also
# inside a drawer of a long name; Copy copies a long file and a long drawer
# with a long file in it, and the destination lister shows the copy whole;
# a double-click hands the whole path to xdg-open; an in-place edit renames
# a long file; Delete PERMANENT deletes one. Edits of UTF-8 names and of a
# UTF-8 path in the path field keep whole characters, also after a click
# into the field and a paste cut to its size. With the pl layout of X,
# AltGr+a types "ą" in both, names sort with the case of "ą" folded, and
# Copy Path gives UTF-8 to a clipboard that offers no Latin-1.
# Each long entry takes three rows of the lister (gui-wrap.sh).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
L=$TEST_WORK/long
R=$TEST_WORK/long-dst
OPEN_LOG=$TEST_WORK/xdg-open.log

part() { printf "$1-%02d-" $(seq 1 "$2"); }
name_a="a-$(part long-name 11)end.txt"     # 152 characters
name_b="b-$(part long-name 14)end.txt"     # 191
name_c="c-$(part long-name 18)end.txt"     # 243
name_d="d-$(part long-drawer 8)end"        # 125
name_e="e-$(part long-name 12)end.txt"     # 165
rm -rf "$L" "$R"; mkdir -p "$L/$name_d" "$R"
for f in "$name_a" "$name_b" "$name_c" "$L/$name_d/$name_e"; do
    case $f in /*) echo long > "$f" ;; *) echo long > "$L/$f" ;; esac
done

# no dialog left open after a step that failed (an error requester of
# DOpus would take the clicks of the next steps)
dismiss() {
    no_dialog && return 0
    xd windowfocus "$(dialog_window)"; pause 0.5; xd key Escape
    wait_until "$(scaled 5)" no_dialog
}

# row_entry <row>: the file a click on that row of the left lister selects,
# as Print hands it to lp
row_entry() { printed_entry "$LIST_X" $((ROW1 + $1 * ROW_STEP)); }

r=1; right_lister && goto_dir left "$L" && goto_dir right "$R" && r=0
step "the listers show the drawers of long names" $r
wait_screen "$(scaled 20)" 2
# the rows of the right lister lie that far below those of the left one; a
# click near its right edge (another lister may cover its left part) still
# selects the entry of the row
read -r _ _ left_y _ <<< "$(lister_window left)" || true
read -r right_id right_x right_y right_w _ <<< "$(lister_window right)" || true
RIGHT_ROW_X=$((${right_x:-0} + ${right_w:-0} - 100))
RIGHT_DY=$((${right_y:-0} - ${left_y:-0}))

# the drawer d-... in rows 0-2, then a-..., b-..., c-... in three rows each
e3=$(row_entry 3); e6=$(row_entry 6); e9=$(row_entry 9)
r=1; [[ $e3 == "$name_a" && $e6 == "$name_b" && $e9 == "$name_c" ]] && r=0
step "names of 152, 191 and 243 characters stay whole: Print hands them to lp" $r \
    "(${#e3}, ${#e6}, ${#e9} characters)"

# Copy b-... to the right lister: the copy has the whole name, and the
# destination lister shows it whole (the drawer is empty: b-... in rows 0-2)
# The right lister may still be OFF after the preceding test. Make it
# the source first so it becomes the destination when the left takes over.
make_source "$right_id"
click "$BUTTON_NONE"; pause 0.5
click_row $((ROW1 + 6 * ROW_STEP))
click "$BUTTON_COPY"
copied() { [[ -s $R/$name_b ]]; }
r=1; wait_until "$(scaled 20)" copied && r=0
step "Copy copies a file of 191 characters with its name" $r
dismiss
pause 2
activate_lister right   # the source for Print
eb=$(printed_entry "$RIGHT_ROW_X" $((ROW1 + RIGHT_DY)))
r=1; [[ $eb == "$name_b" ]] && r=0
step "the destination lister shows the copy with its whole name" $r "(${#eb} characters)"

# Copy the drawer d-... (with e-... in it)
click "$BUTTON_NONE"; pause 0.5
click_row "$ROW1"
click "$BUTTON_COPY"
tree_copied() { [[ -s $R/$name_d/$name_e ]]; }
r=1; wait_until "$(scaled 20)" tree_copied && r=0
step "Copy copies a drawer of 125 characters with a file of 165 in it" $r
dismiss
pause 2

# into the drawer d-... (a double-click): the path of the lister keeps the
# long name, Print hands the whole path of e-... to lp
click "$BUTTON_NONE"; pause 0.5
xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
wait_screen "$(scaled 20)" 2
pe=$(printed_path "$LIST_X" "$ROW1")
r=1; [[ $pe == "$L/$name_d/$name_e" ]] && r=0
step "inside a drawer of 125 characters Print hands the whole path to lp" $r "(${#pe} characters)"
r=1; goto_dir left "$L" && r=0
step "back to the drawer of long names" $r
wait_screen "$(scaled 20)" 2

# a double-click on c-...: xdg-open gets its whole path
: > "$OPEN_LOG"
click "$BUTTON_NONE"; pause 0.5
xd mousemove "$LIST_X" $((ROW1 + 9 * ROW_STEP)) click --repeat 2 --delay 120 1
opened() { grep -qF "$L/$name_c" "$OPEN_LOG" 2>/dev/null; }
r=1; wait_until "$(scaled 10)" opened && r=0
step "a double-click hands the whole path of a long file to xdg-open" $r
dismiss
click "$BUTTON_NONE"; pause 0.5

# in-place edit (middle button) of a-...: one more character (the lister
# active first: the keys go to it)
activate_lister left
xd mousemove "$LIST_X" $((ROW1 + 3 * ROW_STEP)) click 2; pause 1
xd key shift+Right; xd type X; xd key Return; pause 2
r=1; [[ -f $L/${name_a}X && ! -e $L/$name_a ]] && r=0
step "an in-place edit renames a file of 152 characters" $r
dismiss
wait_screen "$(scaled 10)" 1

# Delete PERMANENT of b-...: Proceed (p), then Delete (d) in the requester
# that names the file (before, wider than the screen, it did not open and
# Delete ended as Aborted); both are dialogs of the desktop
click "$BUTTON_NONE"; pause 0.5
click_row $((ROW1 + 6 * ROW_STEP))
dopus_cmd "+Delete PERMANENT"
gone_b() { [[ ! -e $L/$name_b ]]; }
r=1; answer_dialog p && answer_dialog d && wait_until "$(scaled 20)" gone_b && r=0
step "Delete deletes a file of 191 characters (the requester with its name opens)" $r
dismiss

# UTF-8 names, which the lister draws a character at a time: the keys of an
# in-place edit and of the path field move over and delete whole characters,
# so no name or path gets a byte of a character cut off (before, Backspace
# after "ś" left its first byte, Left then a key went into the middle of
# "ć", and the field turned to Latin-1 at once)
U=$TEST_WORK/utf8-edit
P=$TEST_WORK/utf8-path
goose=$'g\xc4\x99\xc5\x9b'                # gęś
z=$'za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87'   # zażółć
d=$'ma\xc4\x87'                           # mać
rm -rf "$U" "$P"; mkdir -p "$U" "$P/$d"
echo 1 > "$U/$goose"; echo 2 > "$U/plain"; echo 3 > "$U/$z"
valid_utf8() { printf '%s' "$1" | iconv -f UTF-8 -t UTF-8 > /dev/null 2>&1; }
names_hex() { (cd "$1" && for f in *; do printf '%s ' "$(printf '%s' "$f" | od -An -tx1 | tr -d ' \n')"; done); }

r=1; goto_dir left "$U" && r=0
step "the lister shows the drawer of UTF-8 names" $r
wait_screen "$(scaled 20)" 2
activate_lister left
# rows: gęś, plain, zażółć
xd mousemove "$LIST_X" "$ROW1" click 2; pause 1
xd key shift+Right BackSpace Return; pause 2
r=1; [[ -f $U/$'g\xc4\x99' ]] && r=0
step "Backspace at the end of a UTF-8 name deletes its last character" $r "($(names_hex "$U"))"
dismiss; wait_screen "$(scaled 10)" 1
xd mousemove "$LIST_X" "$ROW3" click 2; pause 1
xd key shift+Right Left; xd type X; xd key Return; pause 2
r=1; [[ -f $U/$'za\xc5\xbc\xc3\xb3\xc5\x82X\xc4\x87' ]] && r=0
step "Left then a key in a UTF-8 name inserts before its last character" $r "($(names_hex "$U"))"
dismiss; wait_screen "$(scaled 10)" 1
r=0; for f in "$U"/*; do valid_utf8 "${f##*/}" || r=1; done
step "the names stay valid UTF-8" $r

# The path field: Backspace twice after "mać/", the field copied to the Linux
# clipboard after each step (Ctrl+A, Ctrl+C)
r=1; goto_dir left "$P" && r=0
step "the lister shows the drawer with a UTF-8 drawer in it" $r
wait_screen "$(scaled 20)" 2
xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
r=1; wait_until "$(scaled 10)" showing left "$d" && r=0
step "a double-click enters the UTF-8 drawer" $r
wait_screen "$(scaled 10)" 1
read -r -a geo <<< "$(lister_window left)" || true
copied=()
if [[ ${#geo[@]} == 5 ]]; then
    xd mousemove $((geo[1] + 196)) $((geo[2] + geo[4] - 35)) click 1; pause 0.4
    xd key shift+Right
    for _ in 1 2 3; do
        xd key ctrl+a ctrl+c; pause 1
        copied+=("$(timeout 3 "$CLIPBOARD_PEER" read)")
        xd key shift+Right BackSpace; pause 0.3
    done
    xd key Escape
    xd mousemove "$LIST_X" $((geo[2] + geo[4] - 80)) click 1; pause 0.5
fi
ends=$(for c in "${copied[@]}"; do printf '[%s] ' "$(printf '%s' "$c" | tail -c 6 | od -An -tx1 | tr -d '\n')"; done)
r=1
if [[ ${#copied[@]} == 3 && ${copied[0]} == *"$d"* ]]; then
    r=0
    for c in "${copied[@]}"; do valid_utf8 "$c" || r=1; done
fi
step "Backspace in the path field keeps the path valid UTF-8" $r "($ends)"

# Clicks into the path field put the cursor between whole characters: an X
# typed after each of ten clicks along a drawer name of "ż" leaves the path
# valid UTF-8 (AxRT 090 measures a click as UTF-8 text; before, one cell per
# byte put the cursor inside a character). Both bytes of "ż" have a glyph of
# their own in Latin-1, so the cells per byte do not add up to whole
# characters. A short path, so that the name fills the right half of the
# field
C8=$(mktemp -d /tmp/dopus-utf8.XXXXXX)
cname=$(for _ in $(seq 1 40); do printf '\xc5\xbc'; done)
mkdir -p "$C8/$cname"
clicked=
if goto_dir left "$C8"; then
    wait_screen "$(scaled 20)" 2
    xd mousemove "$LIST_X" "$ROW1" click --repeat 2 --delay 120 1
    if wait_until "$(scaled 10)" showing left "$cname"; then
        wait_screen "$(scaled 10)" 1
        read -r -a geo <<< "$(lister_window left)" || true
        if [[ ${#geo[@]} == 5 ]]; then
            for k in $(seq 9 18); do
                xd mousemove $((geo[1] + geo[3] * k / 20)) $((geo[2] + geo[4] - 35)) click 1; pause 0.3
                xd type X; pause 0.2
            done
            xd key ctrl+a ctrl+c; pause 1
            clicked=$(timeout 3 "$CLIPBOARD_PEER" read)
            xd key Escape
            xd mousemove "$LIST_X" $((geo[2] + geo[4] - 80)) click 1; pause 0.5
        fi
    fi
fi
# the X typed are those after the name of the drawer of mktemp, which may
# have an X of its own
typed=${clicked#*"${C8##*/}"}
xs=${typed//[^X]/}
r=1; [[ -n $clicked && ${#xs} == 10 ]] && valid_utf8 "$clicked" && r=0
step "an X typed after clicks into the path field goes between whole characters" $r \
    "(${#xs} X, $(printf '%s' "$clicked" | tail -c 24 | od -An -tx1 | tr -d '\n'))"

# Ctrl+V of more than the path field takes (510 bytes), the cut inside "ć":
# the field keeps whole characters (Library/button_class.c; before, the first
# byte of "ć" stayed at its end)
aaa=$(head -c 509 /dev/zero | tr '\0' a)
ready=$TEST_WORK/clipboard-owner
pasted=
clipboard_released() { ! kill -0 "$owner" 2>/dev/null; }
read -r -a geo <<< "$(lister_window left)" || true
if [[ ${#geo[@]} == 5 ]]; then
    rm -f "$ready"
    timeout 60 "$CLIPBOARD_PEER" write "$aaa"$'\xc4\x87'xyz > "$ready" &
    owner=$!
    if wait_until "$(scaled 10)" test -s "$ready"; then
        pause 2
        xd mousemove $((geo[1] + 196)) $((geo[2] + geo[4] - 35)) click 1; pause 0.4
        xd key ctrl+a ctrl+v; pause 1
        xd key ctrl+a ctrl+c
        # The writer exits on SelectionClear. Until then a read can still
        # return the original overlong text instead of the field contents.
        wait_until "$(scaled 5)" clipboard_released && pasted=$(timeout 3 "$CLIPBOARD_PEER" read)
    fi
    kill "$owner" 2> /dev/null || true
    wait "$owner" 2> /dev/null || true
    xd key Escape
    xd mousemove "$LIST_X" $((geo[2] + geo[4] - 80)) click 1; pause 0.5
fi
r=1; [[ $pasted == "$aaa" ]] && r=0
step "Ctrl+V of more than the path field takes keeps whole characters" $r \
    "($(printf '%s' "$pasted" | wc -c) bytes, ending $(printf '%s' "$pasted" | tail -c 3 | od -An -tx1 | tr -d ' \n'))"

# Removing the displayed directory earlier can reset the path during paste.
rm -rf "$C8"

# The pl layout of X, from which AxRT builds its keymap: AltGr+a types "ą"
# in an in-place edit and in the path field. Names sort with the case of
# letters beyond ASCII folded ("ąa" before "Ąb"; before, the bytes of "Ą"
# came first), the title of the lister and Copy Path carry UTF-8, and the
# clipboard offers UTF8_STRING without STRING (Latin-1). The display has its
# own layout again afterwards. An X server that does not take the layout
# skips the AltGr steps, and a double-click opens the drawer ą instead
K=$TEST_WORK/utf8-pl
a_ogonek=$'\xc4\x85'
rm -rf "$K"; mkdir -p "$K/sort" "$K/$a_ogonek"
echo 1 > "$K/sort/b"; echo 2 > "$K/sort/${a_ogonek}a"; echo 3 > "$K/sort/"$'\xc4\x84'b
layout=$(setxkbmap -query | awk '$1 == "layout:" { print $2 }')
setxkbmap -layout pl
keys=; pl_layout && keys=yes
r=1; goto_dir left "$K/sort" && r=0
step "the lister shows the drawer of names with ą and Ą" $r
wait_screen "$(scaled 20)" 2
order=$(for y in "$ROW1" "$ROW2" "$ROW3"; do printf '%s ' "$(printed_entry "$LIST_X" "$y")"; done)
r=1; [[ $order == "b ${a_ogonek}a "$'\xc4\x84'"b " ]] && r=0
step "names sort with the case of ą and Ą folded" $r "($order)"
click "$BUTTON_NONE"; pause 0.5
if [[ $keys ]]; then
    activate_lister left
    xd mousemove "$LIST_X" "$ROW1" click 2; pause 1
    xd key shift+Right ISO_Level3_Shift+a Return; pause 2
    r=1; [[ -f $K/sort/b$a_ogonek ]] && r=0
    step "AltGr+a of the pl layout types ą in an in-place edit" $r "($(names_hex "$K/sort"))"
    dismiss; wait_screen "$(scaled 10)" 1
    read -r -a geo <<< "$(lister_window left)" || true
    r=1
    if [[ ${#geo[@]} == 5 ]]; then
        xd mousemove $((geo[1] + 196)) $((geo[2] + geo[4] - 35)) click 1; pause 0.4
        if guard; then
            xd key ctrl+x; xd type --delay 40 "$(aros_path "$K")/"; xd key ISO_Level3_Shift+a Return
            wait_until "$(scaled 10)" showing left "$a_ogonek" && r=0
        fi
    fi
    step "AltGr+a types ą in the path field, and the lister title shows it" $r "($(lister_title left))"
else
    echo "SKIP AltGr+a in an in-place edit and in the path field: the X server did not take the pl layout"
    # the drawers sort and ą, in this order
    r=1
    if goto_dir left "$K"; then
        wait_screen "$(scaled 20)" 2
        xd mousemove "$LIST_X" "$ROW2" click --repeat 2 --delay 120 1
        wait_until "$(scaled 10)" showing left "$a_ogonek" && r=0
    fi
    step "a double-click opens the drawer ą, and the lister title shows it" $r "($(lister_title left))"
fi
wait_screen "$(scaled 10)" 1
targets=
read -r -a geo <<< "$(lister_window left)" || true
copied_utf8() { [[ $(timeout 3 "$CLIPBOARD_PEER" read) == "$K/$a_ogonek" ]]; }
# the owner refuses STRING (exit 1), rather than giving UTF-8 for it
string_refused() { timeout 3 "$CLIPBOARD_PEER" read STRING > /dev/null; [[ $? == 1 ]]; }
r=1
if [[ ${#geo[@]} == 5 ]] && path_menu $((geo[1] + 196)) $((geo[2] + geo[4] - 35)) 3 &&
    wait_until "$(scaled 12)" copied_utf8; then
    targets=$(timeout 3 "$CLIPBOARD_PEER" read TARGETS | sort | tr '\n' ' ')
    grep -qx UTF8_STRING <<< "${targets// /$'\n'}" && ! grep -qx STRING <<< "${targets// /$'\n'}" &&
        string_refused && r=0
fi
step "Copy Path of the drawer ą: UTF-8 in the clipboard, which offers and gives no STRING" $r "(targets: $targets)"
setxkbmap -layout "${layout:-us}"
finish gui-longnames
