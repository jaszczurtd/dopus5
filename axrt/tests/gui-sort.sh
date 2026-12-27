#!/usr/bin/env bash
# gui-sort.sh: folders in name order while the files sort by date, after
# gui-hidden.sh. The drawer has folders and files whose dates go in another
# order than their names. Sort by date with Directories First sorts the
# folders by date too; the flag dirsbyname of the list format
# (SORT_DIRS_BY_NAME, Program/buffers_sort.c) keeps them A to Z in both
# directions of the files: when the flag or the direction changes
# (lister_resort()), on a reread after another program adds a file, for a
# folder and a file that DOpus adds, with Files First, and from Mix back to
# Directories First. Flag off: the folders go by date again. Always sort
# folders by name in the GTK List Format editor (Configure), saved for the
# drawer: a new lister on the drawer opens with it while the first lister
# has the flag off. Hidden files and folders (names with a dot) go where
# Place of hidden entries on the Lister Display page of the Environment
# says: above the others of their kind (as before), below them, also in a
# reversed list and for a new hidden file, or mixed in by name without
# their dots.
# The order is the one {O} of a button passes, with every entry selected.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/sort
S=$W/drawer
rm -rf "$W"; mkdir -p "$S"
# folders by date: cdir adir bdir; files by date: bfile cfile afile
for f in afile bfile cfile; do echo x > "$S/$f"; done
mkdir "$S/adir" "$S/bdir" "$S/cdir"
touch -d '2020-01-02 12:00' "$S/adir"
touch -d '2020-01-03 12:00' "$S/bdir"
touch -d '2020-01-01 12:00' "$S/cdir"
touch -d '2020-02-03 12:00' "$S/afile"
touch -d '2020-02-01 12:00' "$S/bfile"
touch -d '2020-02-02 12:00' "$S/cfile"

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

BANK=$W/sort.bank
buttons=("Date|0|0|Set sort date"
         "Dirs first|0|0|Set separate dirsfirst"
         "Files first|0|0|Set separate filesfirst"
         "Mix|0|0|Set separate mix"
         "By name|0|0|Set flags +dirsbyname"
         "By key|0|0|Set flags -dirsbyname"
         "Reverse|0|0|Set flags +reverse"
         "Forward|0|0|Set flags -reverse"
         "Folder|0|0|MakeDir bbdir NOICON"
         "File|0|0|MakeFile dfile NOICON"
         "Order|32|1|../record {O} END"
         "Name|0|0|Set sort name"
         "Hidden file|0|0|MakeFile .bbfile NOICON"
         "Show hidden|0|0|Set hidden on"
         "No hidden|0|0|Set hidden off")
r=1
goto_dir left "$S" && load_bank "$BANK" "Sorting" "${buttons[@]}" && r=0
step "the sorting bank opens over the drawer" $r
eval "$(test_bank_window 'Sorting')"
bx=$((X + WIDTH / 2)); by=$((Y + 13))

# press <label>...: the buttons of the bank with those labels
press() {
    local label i
    for label in "$@"; do
        for i in "${!buttons[@]}"; do
            [[ ${buttons[i]%%|*} == "$label" ]] || continue
            xd mousemove "$bx" $((by + 12 * i)) click 1; pause 0.8
        done
    done
}
# order: the entries of the source lister in list order
order() {
    rm -f "$W/order"
    click "$BUTTON_ALL"; pause 0.5
    press Order
    wait_until "$(scaled 10)" test -s "$W/order" && cat "$W/order"
    click "$BUTTON_NONE"; pause 0.5
}
# expect <name> <order>: one step; a reread after a change of the drawer
# comes a moment later, so the order may take a few tries
expect() {
    local got tries=4
    while :; do
        got=$(order)
        [[ $got == "$2" ]] && break
        ((--tries > 0)) || break
        pause 1
    done
    r=1; [[ $got == "$2" ]] && r=0
    step "$1" $r "(order: $got)"
}

read -r left _ <<< "$(lister_window left)"
make_source "$left"
press Date "Dirs first" "By key" Forward
expect "by date, folders first: the folders by date too" "cdir adir bdir bfile cfile afile"
press "By name"
expect "dirsbyname: folders A to Z, files by date" "adir bdir cdir bfile cfile afile"
press Reverse
expect "and reversed: only the files change direction" "adir bdir cdir afile cfile bfile"

# another program adds a file: the lister reads the drawer again
touch -d '2020-02-04 12:00' "$S/efile"
expect "a reread after another program adds a file keeps the folders A to Z" \
    "adir bdir cdir efile afile cfile bfile"

# MakeDir and MakeFile add the new entries to the list (dates of now); the
# lister reads the drawer again at once (a new folder going in by name in
# add_file_entry() shows in gui-dual.sh, in a panel that is not watched)
press Folder File
pause 1
expect "a new folder goes in by name, a new file by date" "adir bbdir bdir cdir dfile efile afile cfile bfile"

press "Files first"
expect "Files First: the files, then the folders A to Z" "dfile efile afile cfile bfile adir bbdir bdir cdir"
press Mix
expect "Mix: one order by date for all" "dfile bbdir efile afile cfile bfile bdir adir cdir"
press "Dirs first"
expect "back to Directories First: the folders A to Z again" "adir bbdir bdir cdir dfile efile afile cfile bfile"
press "By key"
expect "dirsbyname off: the folders by date again" "bbdir bdir adir cdir dfile efile afile cfile bfile"

# Always sort directories by name in the List Format editor (on the Sorting
# page, which the search shows), and Save for the drawer
format_editor() { gtk_window_named 'List Format'; }
no_format_editor() { [[ -z $(format_editor) ]]; }
focus_format_editor() { focus_gtk_window "$(format_editor)"; }
r=1
if dopus_cmd "+Configure" && wait_until "$(scaled 15)" focus_format_editor; then
    xd key ctrl+f; xd type --delay 25 "directories"; pause 0.5
    xd key alt+n; pause 0.3
    xd key alt+s
    wait_until "$(scaled 10)" no_format_editor && r=0
fi
pause 1
got=$(order)
[[ $got == "adir bbdir bdir cdir dfile efile afile cfile bfile" ]] || r=1
step "Always sort directories by name and Save in the List Format editor" $r "(order: $got)"

# The first lister with the flag off again; a new lister reads the drawer
# with the saved format
press "By key"
expect "Set flags -dirsbyname leaves the saved format alone" "bbdir bdir adir cdir dfile efile afile cfile bfile"
before=$(lister_ids)
dopus_cmd "+ScanDir $(aros_path "$S")/ NEW"
new_lister() { [[ -n $(comm -13 <(echo "$before") <(lister_ids)) ]]; }
r=1; wait_until "$(scaled 20)" new_lister && r=0
wait_screen "$(scaled 20)" 2
make_source "$(comm -13 <(echo "$before") <(lister_ids) | head -n 1)"
got=$(order)
[[ $got == "adir bbdir bdir cdir dfile efile afile cfile bfile" ]] || r=1
step "a new lister on the drawer opens with the saved format" $r "(order: $got)"
close_new_listers "$before"
wait_screen "$(scaled 10)" 1

# Hidden entries: place <key...> chooses in Place of hidden entries (Alt+L)
# of the GTK Environment editor (Home the first choice, End the last), Use
H=$W/hidden
mkdir -p "$H/adir" "$H/.bdir" "$H/cdir"
for f in afile .bfile cfile; do echo x > "$H/$f"; done
place() { gtk_env_keys alt+l "$@" alt+u && wait_screen "$(scaled 20)" 2; }
goto_dir left "$H"
make_source "$left"
press Name "By key" Forward "Dirs first" "Show hidden"
expect "hidden entries above the others of their kind" ".bdir adir cdir .bfile afile cfile"
place End
expect "Place of hidden entries, Below the others: after the folders and after the files" \
    "adir cdir .bdir afile cfile .bfile"
press Reverse
expect "a reversed list keeps them below the others" "cdir adir .bdir cfile afile .bfile"
press "Hidden file"
pause 1
expect "a new hidden file goes below the others too" "cdir adir .bdir cfile afile .bfile .bbfile"
press Forward Mix
expect "Mix: below the folders and files together" "adir afile cdir cfile .bbfile .bdir .bfile"
press "Dirs first"
place Home
expect "Mixed with the others: by name without their dots" "adir .bdir cdir afile .bbfile .bfile cfile"
place Home Down
expect "Above the others again" ".bdir adir cdir .bbfile .bfile afile cfile"
press Reverse
expect "and above them in a reversed list too" ".bdir cdir adir .bfile .bbfile cfile afile"
press Forward
press "No hidden"
expect "Set hidden off leaves them out" "adir cdir afile cfile"

goto_dir left "$S"
make_source "$left"
press Name "By key" Forward "Dirs first"
r=1; close_bank "$BANK" "Sorting" && r=0
step "the bank closes, the lister sorts by name again" $r
finish gui-sort
