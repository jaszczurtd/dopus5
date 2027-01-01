#!/usr/bin/env bash
# gui-dual.sh: near the end (it closes the listers of the other tests;
# gui-tray.sh comes after it). Without a lister, Lister/Dual Lister of the
# menu of the screen opens a new dual lister; both its panels show the
# device list, the right one from the start without a directory of its own
# (Program/lister_dual.c gives an empty panel the device list of the
# other). A path typed into that panel opens the directory; DOpus once
# dereferenced the missing directory to return to (check_special_buffer())
# and died. The menu of the right button over the path field of a panel
# copies the Linux path of that panel's drawer, which the field shows too
# and takes typed in. The Trash view in a panel has the row of its buttons
# under the field titles of that panel, and shows a file the other panel
# deletes into the Trash.
# Menu items and separators are about 16 pixels high, from y 52.
# The lister watches only the drawer of its active panel: MakeDir with a
# path into the drawer of the other panel adds the folder to that panel's
# list (add_file_entry()), which nothing reads again; with Always sort
# folders by name and the files by date, newest first, it goes in by name.
# An archive opens in one panel while the other one keeps the drawer of the
# archive. Settings/Save Layout keeps both panels in the environment file.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/dual-panel

rm -rf "$M"; mkdir -p "$M/files-only"; echo x > "$M/files-only/a.txt"

# Lister/Close All, then Lister/Dual Lister
screen_menu 70 80 116
gone_all() { [[ -z $(lister_window left) && -z $(lister_window right) ]]; }
wait_until "$(scaled 20)" gone_all
before=$(windows_now)
screen_menu 70 80 196
opened() { [[ -n $(new_windows "$before") ]]; }
r=1
if wait_until "$(scaled 20)" opened; then
    pause 3
    dual=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$dual")"
    # the path field of the right panel, at the bottom of its half
    xd mousemove $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "$(aros_path "$M")"; xd key Return
        pause 3
        shows() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *dual-panel ]]; }
        alive && wait_until "$(scaled 10)" shows && r=0
    fi
fi
step "a path typed into the right panel of a new dual lister on the device list" $r

# The panel owns the buffer that path went into: FreeCaches frees only the
# buffers that no lister shows
if (( r == 0 )); then
    r=1
    : > "$TEST_WORK/lp.out"
    remote_cmd FreeCaches; pause 1
    remote_cmd PrintDir
    wait_until "$(scaled 10)" grep -q '^files-only ' "$TEST_WORK/lp.out" && alive && shows && r=0
    step "FreeCaches leaves the directory of that panel alone" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 200))"
fi

# Repaint one folder by selecting it after a panel with only files was active.
folder_centre() {
    xwd -id "$dual" -silent > "$TEST_WORK/dual.xwd" &&
        python3 "$THEME_PY" count "$TEST_WORK/dual.xwd" |
        awk '$1 == "folder" && $2 > 0 { print $3, $4 }'
}
files_shown() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *files-only ]]; }
if (( r == 0 )); then
    r=1
    xd mousemove $((X + WIDTH / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "$M/files-only"; xd key Return
        if wait_until "$(scaled 10)" files_shown && wait_screen "$(scaled 10)" 1 &&
            read -r fx fy < <(folder_centre); then
            xd mousemove --window "$dual" "$fx" "$fy" click 1
            wait_until "$(scaled 10)" shows && wait_screen "$(scaled 10)" 1 &&
                [[ $(folder_centre) == "$fx $fy" ]] && r=0
        fi
    fi
fi
step "selecting a folder in the other panel keeps its name icon" $r

clipboard() { timeout 3 "$CLIPBOARD_PEER" read; }
clip_is() { [[ $(clipboard) == "$1" ]]; }
if (( r == 0 )); then
    r=1
    path_menu $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) 3 && wait_until "$(scaled 12)" clip_is "$M" &&
        path_menu $((X + WIDTH / 4)) $((Y + HEIGHT - 35)) 3 &&
        wait_until "$(scaled 12)" clip_is "$M/files-only" && r=0
    step "Copy Path of the path field menu of each panel copies its drawer" $r "($(clipboard))"
    # Select All and Ctrl+C: the text of each field, its drawer as Linux
    # shows it; Return reads the same drawer again
    field_is() {
        path_menu "$1" $((Y + HEIGHT - 35)) 1 && xd key ctrl+c &&
            wait_until "$(scaled 12)" clip_is "$2/"
        local found=$?
        xd key Return; pause 1
        return $found
    }
    r=1
    field_is $((X + WIDTH * 3 / 4)) "$M" && field_is $((X + WIDTH / 4)) "$M/files-only" && r=0
    step "the path field of each panel shows its drawer as a Linux path" $r "($(clipboard))"
else
    echo "SKIP Copy Path of the panels: the panels do not show their drawers"
fi

# A drawer for the right panel: folders by date, newest first, cdir adir,
# and a file; the order is the one {O} of a button passes, with every entry
# selected
W=$TEST_WORK/dual-sort
S=$W/drawer
rm -rf "$W"; mkdir -p "$S/adir" "$S/cdir"; echo x > "$S/zfile"
touch -d '2020-01-01 12:00' "$S/adir"
touch -d '2020-01-02 12:00' "$S/cdir"
touch -d '2020-02-01 12:00' "$S/zfile"
cat > "$W/record" <<'RECORD'
#!/usr/bin/env bash
names=()
while (( $# > 0 )) && [[ $1 != END ]]; do
    names+=("${1%/}")
    shift
done
echo "${names[*]}" > "$(dirname "$0")/order.tmp"
mv "$(dirname "$0")/order.tmp" "$(dirname "$0")/order"
RECORD
chmod +x "$W/record"
BANK=$W/dual.bank
buttons=("Date|0|0|Set sort date"
         "Dirs first|0|0|Set separate dirsfirst"
         "By name|0|0|Set flags +dirsbyname"
         "Reverse|0|0|Set flags +reverse"
         "Folder|0|0|MakeDir \"$(aros_path "$S")/bbdir\" NOICON"
         "Order|32|1|../record {O} END"
         "All|0|0|All"
         "None|0|0|None")
press() {
    local label i
    for label in "$@"; do
        for i in "${!buttons[@]}"; do
            [[ ${buttons[i]%%|*} == "$label" ]] || continue
            xd mousemove "$bx" $((by + 12 * i)) click 1; pause 0.8
        done
    done
}
order() {
    rm -f "$W/order"
    press All Order
    wait_until "$(scaled 10)" test -s "$W/order" && cat "$W/order"
    press None
}
active_is() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *"$1" ]]; }
# panel <left|right> <title end>: a click in the empty part of the list of
# that panel makes it the active one, its drawer in the title
panel() {
    local x=$((X + WIDTH / 4))
    [[ $1 == right ]] && x=$((X + WIDTH * 3 / 4))
    xd mousemove "$x" $((Y + HEIGHT * 2 / 3)) click 1; pause 0.5
    wait_until "$(scaled 10)" active_is "$2"
}
drawer_shown() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *drawer ]]; }
if (( r == 0 )); then
    r=1
    eval "$(window_shell "$dual")"
    # the menu of the screen (Execute Command for LoadButtons and
    # CloseButtons) from the desktop right of the dual lister
    SCREEN_SPOT="$((X + WIDTH + 100)) 700"
    stage="the drawer of the right panel"
    xd mousemove $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "$(aros_path "$S")"; xd key Return
        wait_until "$(scaled 10)" drawer_shown && r=0
    fi
    (( r == 0 )) && stage="the bank"
    if (( r == 0 )) && load_bank "$BANK" "Dual sort" "${buttons[@]}"; then
        read -r bx by < <(eval "$(test_bank_window 'Dual sort')"; echo $((X + WIDTH / 2)) $((Y + 13)))
        press Date "Dirs first" "By name" Reverse
        before_add=$(order)
        r=1
        stage="the left panel"
        if panel left files-only; then
            press Folder
            stage="MakeDir"
            wait_until "$(scaled 10)" test -d "$S/bbdir" && stage="the right panel" && panel right drawer &&
                stage="the order" && got=$(order) &&
                [[ $before_add == "adir cdir zfile" && $got == "adir bbdir cdir zfile" ]] && r=0
        fi
        close_bank "$BANK" "Dual sort"
    else
        r=1
    fi
    step "MakeDir into the drawer of the other panel puts the folder in by name" $r \
        "(order: ${got:-?}, before: ${before_add:-?}; up to $stage)"
else
    echo "SKIP MakeDir into the other panel: the panels do not show their drawers"
fi

# The Trash view in the right panel: the row of its buttons under the field
# titles of that panel (103 pixels below the top of the window, as in a
# lister of its own); Empty Trash there asks first, Escape keeps the items
trash_shown() { [[ $(xd getwindowname "$dual" 2>/dev/null) == *Trash ]]; }
r=1
if [[ -n ${dual:-} ]]; then
    eval "$(window_shell "$dual")"
    xd mousemove $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 35)) click 1; pause 0.5
    if guard; then
        xd key ctrl+x; xd type --delay 40 "Trash:"; xd key Return
        if wait_until "$(scaled 10)" trash_shown; then
            pause 2
            xd mousemove $((X + WIDTH * 7 / 8)) $((Y + 103)) click 1
            answer_dialog Escape && wait_until "$(scaled 10)" no_dialog && r=0
        fi
    fi
fi
step "the Trash view in a panel of a dual lister: Empty Trash of its buttons asks first" $r \
    "($(xd getwindowname "${dual:-0}" 2>/dev/null))"

# A file of the left panel goes into the Trash (Delete with its name, the
# left panel active): the Trash view of the right panel then shows it. The
# lister reads the view again once it is free; PrintDir lists the active
# panel, made the right one once (a click on each look might open an item)
GONE=dual-gone.txt
dual_rows() { : > "$TEST_WORK/lp.out"; remote_cmd PrintDir && wait_until "$(scaled 10)" test -s "$TEST_WORK/lp.out"; }
view_has_gone() { dual_rows && grep -q "^${GONE//./\\.} " "$TEST_WORK/lp.out"; }
if (( r == 0 )) && trash_keeps; then
    r=1
    echo gone > "$M/files-only/$GONE"
    if panel left files-only; then
        dopus_cmd "+Delete \"$(aros_path "$M/files-only/$GONE")\" QUIET"
        wait_until "$(scaled 20)" trashed "$M/files-only/$GONE" && panel right Trash &&
            wait_until "$(scaled 15)" view_has_gone && r=0
    fi
    step "a file deleted from the other panel: the Trash view of the right panel shows it" $r \
        "($(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"
    rm -f "$TRASH/files/$GONE" "$TRASH/info/$GONE.trashinfo"
else
    echo "SKIP a Delete beside the Trash view: the view is not in the right panel, or the disk is too full for the Trash"
fi

# Both panels on the drawer of an archive: the panel where it opens gets a
# list of its own
D="$TEST_WORK/dual layout"
rm -rf "$D"; mkdir -p "$D/shared drawer" "$D/left panel" "$D/right panel"
echo entry > "$D/entry.txt"
echo left > "$D/left panel/in-left.txt"; echo right > "$D/right panel/in-right.txt"
python3 "$(dirname "${BASH_SOURCE[0]}")/lha.py" --root "$D" "$D/shared drawer/pack.lha" "$D/entry.txt"
# show <left|right> <drawer>: the drawer in the path field of that panel, which
# leaves a view like the Trash, too
show() {
    local x=$((X + WIDTH / 4))
    [[ $1 == right ]] && x=$((X + WIDTH * 3 / 4))
    xd mousemove "$x" $((Y + HEIGHT - 35)) click 1; pause 0.5
    guard || return 1
    xd key ctrl+x; xd type --delay 40 "$(aros_path "$2")"; xd key Return
    wait_until "$(scaled 10)" active_is "${2##*/}" && wait_screen "$(scaled 10)" 1
}
panel_lists() { dual_rows && grep -q "^$1 " "$TEST_WORK/lp.out"; }
panel_title() { xd getwindowname "$dual" 2>/dev/null; }
r=1
if [[ -n ${dual:-} ]] && show left "$D/shared drawer" && show right "$D/shared drawer" &&
    panel left 'shared drawer'; then
    xd mousemove $((X + 60)) $((Y + 99)) click --repeat 2 --delay 100 1
    wait_until "$(scaled 15)" active_is 'XADopus: pack.lha' && wait_screen "$(scaled 10)" 1 &&
        panel right 'shared drawer' && panel_lists pack.lha && ! grep -q '^entry.txt ' "$TEST_WORK/lp.out" && r=0
fi
step "an archive opened in one of two panels with its drawer leaves the other panel as it was" $r \
    "($(panel_title): $(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 300))"

# Settings/Save Layout, Lister/Close All, and the saved environment again
ENV_FILE=$(realpath -m "$TEST_WORK/../run/DOpus5/Environment/default")
r=1
if [[ -n ${dual:-} ]] && cp -p "$ENV_FILE" "$D/environment" && show left "$D/left panel" &&
    show right "$D/right panel"; then
    saved() { ! cmp -s "$ENV_FILE" "$D/environment" && grep -qa 'right panel' "$ENV_FILE"; }
    reopened() { dual=$(named_window 'right panel$' | cut -d' ' -f1); [[ -n $dual ]]; }
    stage="Save Layout"
    screen_menu 158 196 281
    if wait_until "$(scaled 20)" saved; then
        pause 1
        screen_menu 70 80 116
        wait_until "$(scaled 20)" gone_all
        stage="LoadEnvironment"
        remote_cmd "LoadEnvironment \"$(aros_path "$ENV_FILE")\""
        if wait_until "$(scaled 30)" reopened && wait_screen "$(scaled 30)" 2; then
            eval "$(window_shell "$dual")"
            stage="the panels"
            wait_until "$(scaled 10)" panel_lists in-right.txt && panel left 'left panel' &&
                wait_until "$(scaled 10)" panel_lists in-left.txt && [[ -z $(named_window 'left panel$' | grep -v "^$dual ") ]] &&
                r=0
        fi
    fi
    cp -p "$D/environment" "$ENV_FILE"
fi
step "Save Layout keeps both panels of a dual lister, which the environment opens again" $r \
    "(${stage:-?}: $(panel_title), $(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 200))"

# The cache list in a panel that showed the device list from its start, which
# has no buffer behind that list
screen_menu 70 80 116
wait_until "$(scaled 20)" gone_all
before=$(windows_now)
screen_menu 70 80 196
r=1 stage="a new dual lister"
if wait_until "$(scaled 20)" opened; then
    pause 3
    dual=$(new_windows "$before" | head -n 1)
    eval "$(window_shell "$dual")"
    stage="the left panel"
    if show left "$D/left panel" && show left "$D/right panel"; then
        stage="the cache list"
        xd mousemove $((X + WIDTH * 3 / 4)) $((Y + HEIGHT * 2 / 3)) click 1; pause 0.5
        remote_cmd CacheList
        cached() { dual_rows && grep -q '/left panel' "$TEST_WORK/lp.out"; }
        wait_until "$(scaled 10)" cached && r=0
    fi
fi
step "the cache list in a panel that showed the device list from its start" $r \
    "($stage: $(tr '\n' '|' < "$TEST_WORK/lp.out" 2>/dev/null | head -c 200))"

finish gui-dual
