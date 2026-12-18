#!/usr/bin/env bash
# gui-hidden.sh: hidden files and folders (names starting with a dot, which
# the emul-handler of AxRT gives the H bit) in listers, after gui-wrap.sh.
# By default a lister leaves them out. Show hidden files and directories on the
# Lister Display page of the Environment (in GTK) and Use, with the lister on
# the drawer above, show them when it goes back to the drawer, kept in the
# buffer cache (Program/buffers.c, lister_dir.c): the name, the other
# columns and the icon in the Name column at 30 percent of their colour over
# the background (Program/lister_show.c), compared with the pixels of the
# entries beside them (topaz 8 has no smoothing, so the text has one
# colour). Opacity (%) beside the option, 70 and Use: the open lister draws
# them at 70 percent, at 0 in the background colour, and back at 30.
# Selected, a hidden file has the full colours of a selected file.
# An icon lister (ScanDir NEW MODE=ICON SHOWALL) draws the icon and the
# label of a hidden folder at 30 percent too (Program/backdrop_render.c),
# and selected, in full colour; another opacity keeps that selection, as
# the listers only draw their icons again (Program/main_reset.c). Option
# off and Use: both open listers leave
# them out again (Program/lister_proc.c), Show All included. Ctrl+H in a
# lister and the command Set HIDDEN on|off show and hide them too.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
H=$TEST_WORK/hidden
rm -rf "$H"; mkdir -p "$H/pdir" "$H/.hdir"
for f in afile.txt .hfile.txt zfile.txt; do echo x > "$H/$f"; done
shot=$TEST_WORK/hidden.xwd

# row_entry <row from the top of the list>: the file a click on that row
# selects, as Print hands it to lp (empty: none, also for a folder)
row_entry() { printed_entry "$LIST_X" $((ROW1 + $1 * ROW_STEP)); }
rows() { local i; for i in "$@"; do printf '%s,' "$(row_entry "$i")"; done; }

# mix <rrggbb> <rrggbb> [percent]: that percent (default 30) of the first
# colour over the second
mix() {
    local i out='' p=${3:-30}
    [[ $1 =~ ^[0-9a-f]{6}$ && $2 =~ ^[0-9a-f]{6}$ ]] || return 1
    for i in 0 2 4; do
        out+=$(printf '%02x' $(((16#${1:i:2} * p + 16#${2:i:2} * (100 - p) + 50) / 100)))
    done
    echo "$out"
}
# near <rrggbb> <rrggbb>: every channel within 2 (alpha blending rounds)
near() {
    local i d
    [[ $1 =~ ^[0-9a-f]{6}$ && $2 =~ ^[0-9a-f]{6}$ ]] || return 1
    for i in 0 2 4; do
        d=$((16#${1:i:2} - 16#${2:i:2}))
        ((d >= -2 && d <= 2)) || return 1
    done
}

# Colours in the left lister on the screen in $shot (LX its left edge):
# colours <row> <x> <w>: those of that part of the row (from 4 pixels above
# ROW1, below the line under the column titles), the most common first;
# ink <row>: the text colour of the Name column, the first that is not the
# background; icon <row>: the colour of the icon in the Name column
colours() { "$XWDLINES" "$shot" "$2" $((ROW1 - 4 + $1 * ROW_STEP)) "$3" "$ROW_STEP" hist | awk '{ print $1 }'; }
ink() { colours "$1" $((LX + 22)) 90 | grep -vx "$bg" | head -n 1; }
icon() { colours "$1" $((LX + 6)) 12 | head -n 1; }
screen_shot() { wait_screen "$(scaled 10)" 1; xwd -root -silent > "$shot"; }

r=1
goto_dir left "$H" && r=0
step "the lister shows the drawer of hidden files" $r
wait_screen "$(scaled 20)" 2
read -r _ LX _ <<< "$(lister_window left)"

# folders first (Print gives nothing for them): pdir, then the files
got=$(rows 1 2 3)
r=1; [[ $got == "afile.txt,zfile.txt,," ]] && r=0
step "by default the lister leaves out hidden files and folders" $r "(rows 1 to 3: $got)"

# the drawer stays in the buffer cache while the lister shows the one above
r=1
goto_dir left "$TEST_WORK" && gtk_env_keys alt+w alt+u && wait_screen "$(scaled 20)" 2 && goto_dir left "$H" && r=0
wait_screen "$(scaled 20)" 2
got=$(rows 2 3 4)
[[ $got == ".hfile.txt,afile.txt,zfile.txt," ]] || r=1
step "Show hidden files and directories and Use: the drawer from the buffer cache shows them" $r "(rows 2 to 4: $got)"

# rows: .hdir, pdir, .hfile.txt, afile.txt (row 8 is empty)
click "$BUTTON_NONE"; pause 0.5
screen_shot
bg=$(colours 8 $((LX + 22)) 90 | head -n 1)
t0=$(ink 0) t1=$(ink 1) t2=$(ink 2) t3=$(ink 3)
r=1; [[ -n $t0 && $t0 == "$(mix "$t1" "$bg")" && -n $t2 && $t2 == "$(mix "$t3" "$bg")" ]] && r=0
step "hidden names have 30 percent of the colour of the others" $r \
    "(.hdir $t0, pdir $t1, .hfile.txt $t2, afile.txt $t3, background $bg)"
i0=$(icon 0) i1=$(icon 1) i2=$(icon 2) i3=$(icon 3)
r=1; [[ $i0 != "$i1" ]] && near "$i0" "$(mix "$i1" "$bg")" && near "$i2" "$(mix "$i3" "$bg")" && r=0
step "and their icons too" $r "(.hdir $i0, pdir $i1, .hfile.txt $i2, afile.txt $i3)"

# opacity <percent>: typed into Opacity (%) of the GTK editor, then Use
opacity() {
    local k digits=()
    for ((k = 0; k < ${#1}; k++)); do digits+=("${1:k:1}"); done
    gtk_env_keys alt+a ctrl+a "${digits[@]}" alt+u && wait_screen "$(scaled 20)" 2
}
r=1; opacity 70 && r=0
screen_shot
t0=$(ink 0) i0=$(icon 0) i1=$(icon 1) t2=$(ink 2)
[[ -n $t0 && $t0 == "$(mix "$t1" "$bg" 70)" && -n $t2 && $t2 == "$(mix "$t3" "$bg" 70)" ]] &&
    near "$i0" "$(mix "$i1" "$bg" 70)" || r=1
step "Opacity (%) 70 and Use: hidden names and icons at 70 percent" $r \
    "(.hdir $t0 icon $i0, .hfile.txt $t2, pdir $t1 icon $i1, afile.txt $t3)"
r=1; opacity 0 && r=0
screen_shot
t0=$(ink 0) i0=$(icon 0) t2=$(ink 2)
[[ -z $t0 && -z $t2 ]] && near "$i0" "$bg" || r=1
step "Opacity (%) 0: hidden names and icons in the background colour" $r \
    "(.hdir text ${t0:-none} icon $i0, .hfile.txt text ${t2:-none}, background $bg)"
r=1; opacity 30 && r=0
screen_shot
t0=$(ink 0)
[[ -n $t0 && $t0 == "$(mix "$t1" "$bg")" ]] || r=1
step "and Opacity (%) 30 again: 30 percent" $r "(.hdir $t0)"

# selected_row <row>: the two colours of the name and the icon, selected
selected_row() {
    click "$BUTTON_NONE"; pause 0.5
    xd mousemove "$LIST_X" $((ROW1 + $1 * ROW_STEP)) click 1; pause 0.5
    screen_shot
    echo "$(colours "$1" $((LX + 22)) 90 | head -n 2 | sort | tr '\n' ' ')$(icon "$1")"
}
visible=$(selected_row 3)
hidden=$(selected_row 2)
click "$BUTTON_NONE"; pause 0.5
r=1; [[ -n $hidden && $hidden == "$visible" ]] && r=0
step "a selected hidden file has the full colours of a selected file" $r "(.hfile.txt $hidden, afile.txt $visible)"

# The icon lister: icon_counts gives the pixels of the folder icon, the
# dimmed folder icon, the selected folder icon (the theme of run-tests.sh:
# one colour each) and the dimmed label (black on the lister background)
before=$(lister_ids)
dopus_cmd "+ScanDir $(aros_path "$H")/ NEW MODE=ICON SHOWALL"
new_lister() { [[ -n $(comm -13 <(echo "$before") <(lister_ids)) ]]; }
wait_until "$(scaled 20)" new_lister
icon_win=$(comm -13 <(echo "$before") <(lister_ids) | head -n 1)
wait_screen "$(scaled 30)" 3
FOLDER=5a0ac8 FOLDER_SEL=ad85e4
icon_counts() {
    # WINDOW comes from window_shell, SCREEN stays unused
    # shellcheck disable=SC2034
    local WINDOW X Y WIDTH HEIGHT SCREEN hist back c
    eval "$(window_shell "$icon_win")" || return 1
    wait_screen "$(scaled 10)" 1
    xwd -silent -id "$icon_win" > "$shot" || return 1
    hist=$("$XWDLINES" "$shot" 0 0 "$WIDTH" "$HEIGHT" hist)
    back=$(head -n 1 <<< "$hist" | cut -d' ' -f1)
    for c in "$FOLDER" "$(mix "$FOLDER" "$back")" "$FOLDER_SEL" "$(mix 000000 "$back")"; do
        printf '%d ' "$(awk -v c="$c" '$1 == c { print $2 }' <<< "$hist")"
    done
}
read -r folder dim sel label <<< "$(icon_counts)"
r=1; ((folder >= 2000 && dim >= 2000 && label >= 50)) && r=0
step "an icon lister (Show All) shows the hidden folder and labels at 30 percent" $r \
    "(folder $folder, dimmed $dim, labels $label pixels)"

# Change the opacity before selecting anything. At zero the old label must
# disappear too. Back at 30%, blending over leftover ink would darken it.
r=1
if opacity 0 && read -r _ dim0 _ label0 <<< "$(icon_counts)" && opacity 30 &&
    read -r _ dim_again _ label_again <<< "$(icon_counts)"; then
    ((dim0 == 0 && label0 + 50 <= label && dim_again == dim && label_again == label)) && r=0
fi
step "Opacity 0 clears unselected icons and labels, 30 restores their colours" $r \
    "(label pixels $label, at zero ${label0:-?}, restored ${label_again:-?})"

# the first icon (.hdir) in the top left corner of the lister
eval "$(window_shell "$icon_win")"
xd mousemove $((X + 33)) $((Y + 60)) click 1; pause 1
read -r folder dim sel _ <<< "$(icon_counts)"
r=1; ((sel >= 2000 && dim == 0)) && r=0
step "a selected hidden icon has full colour" $r "(selected $sel, dimmed $dim pixels)"
# Another opacity keeps the selection of the icon lister: the listers draw
# their icons again without reading them anew
sel0=$sel sel70= sel30=
r=1
if opacity 70 && read -r _ _ sel70 _ <<< "$(icon_counts)" && opacity 30 &&
    read -r _ _ sel30 _ <<< "$(icon_counts)"; then
    ((sel0 >= 2000 && sel70 == sel0 && sel30 == sel0)) && r=0
fi
step "Opacity (%) 70 and 30 again keep the selected icon of the icon lister" $r \
    "(selected $sel0, at 70 percent ${sel70:-?}, at 30 again ${sel30:-?} pixels)"
xd mousemove $((X + 200)) $((Y + 400)) click 1; pause 1

r=1
gtk_env_keys alt+w alt+u && r=0
wait_screen "$(scaled 20)" 2
read -r folder dim sel label_off <<< "$(icon_counts)"
((folder >= 2000 && dim == 0 && sel == 0 && label_off + 50 <= label)) || r=1
close_new_listers "$before"
wait_screen "$(scaled 10)" 1
got=$(rows 1 2 3)
[[ $got == "afile.txt,zfile.txt,," ]] || r=1
step "the option off and Use: both listers leave them out again, Show All included" $r \
    "(icons: folder $folder, dimmed $dim, selected $sel, labels $label_off; rows 1 to 3: $got)"
click "$BUTTON_NONE"; pause 0.5

# Ctrl+H in a lister (no key of the user has it) shows hidden files and
# folders in every lister and hides them again, as the option does; the
# command Set HIDDEN on|off does the same
hidden_rows() {
    wait_screen "$(scaled 20)" 2
    got=$(rows "$@")
}
read -r -a g <<< "$(lister_window left)"
xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1
xd key ctrl+h; hidden_rows 2 3 4
r=1; [[ $got == ".hfile.txt,afile.txt,zfile.txt," ]] && r=0
step "Ctrl+H in a lister shows hidden files and folders" $r "(rows 2 to 4: $got)"
xd mousemove $((g[1] + 200)) $((g[2] + 10)) click 1; pause 1
xd key ctrl+h; hidden_rows 1 2 3
r=1; [[ $got == "afile.txt,zfile.txt,," ]] && r=0
step "and Ctrl+H again leaves them out" $r "(rows 1 to 3: $got)"
dopus_cmd "+Set HIDDEN on"; hidden_rows 2 3 4
r=1; [[ $got == ".hfile.txt,afile.txt,zfile.txt," ]] && r=0
step "Set HIDDEN on shows them" $r "(rows 2 to 4: $got)"
dopus_cmd "+Set HIDDEN off"; hidden_rows 1 2 3
r=1; [[ $got == "afile.txt,zfile.txt,," ]] && r=0
step "Set HIDDEN off leaves them out" $r "(rows 1 to 3: $got)"
click "$BUTTON_NONE"; pause 0.5
rm -f "$shot"
finish gui-hidden
