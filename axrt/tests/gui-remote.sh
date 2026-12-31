#!/usr/bin/env bash
# gui-remote.sh: folders, files and commands from other programs
# (Program/linux_remote.c, Library/linux_dialog_remote.c,
# Library/linux_remote_host.c), after gui-trash.sh. run-dopus with a folder
# while DOpus runs opens it in a new lister of that DOpus and ends at once,
# without a second DOpus; with a file it shows the file selected in a new
# lister of its folder (Print hands it to lp), with --command it runs a
# command of DOpus. gio launch of the desktop entry of the run directory
# with a folder does the same. Open directories of other programs
# (Environment, Startup page) makes that entry the default for folders in
# the user's mimeapps.list and DOpus takes org.freedesktop.FileManager1 on
# the bus of the run: ShowItems shows a file selected, ShowFolders opens a
# folder; off puts the program before back and gives the name up. The
# other GUI tests send their commands the same way (dopus_cmd).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
R=$TEST_WORK/remote
RUN=$TEST_WORK/../run
odd='zażółć "q" * {x}'
odd_end='"q" * {x}'
rm -rf "$R"; mkdir -p "$R/a dir" "$R/$odd" && echo text > "$R/a dir/shown file.txt"
LIST=$XDG_CONFIG_HOME/mimeapps.list
ENTRY=${DOPUS_AUTOSTART_ENTRY##*/}
COPY=$XDG_DATA_HOME/applications/$ENTRY

# the processes of DOpus on the display of this run
dopus_count() {
    local p n=0
    for p in $(pgrep -u "$(id -u)" -x DirectoryOpus); do
        grep -qzxF "DISPLAY=$DISPLAY" "/proc/$p/environ" 2>/dev/null && n=$((n + 1))
    done
    echo "$n"
}
count_before=$(dopus_count)
# opened <suffix>: a lister opened since $before names that drawer; its
# window in $opened_window
opened() {
    local w
    for w in $(comm -13 <(echo "$before") <(lister_ids)); do
        if [[ $(xd getwindowname "$w" 2>/dev/null) == *"$1" ]]; then
            opened_window=$w
            return 0
        fi
    done
    return 1
}
# printed <name>: Print of the active lister handed that file to lp
printed() { grep -qF -- "-- $R/a dir/$1" "$TEST_WORK/lp.log" 2>/dev/null; }
# shown_selected: the new lister of "a dir" shows "shown file.txt" selected
shown_selected() {
    wait_until "$(scaled 20)" opened "a dir" || return 1
    pause 2
    : > "$TEST_WORK/lp.log"
    dopus_cmd "+Print"
    wait_until "$(scaled 10)" printed "shown file.txt"
}

before=$(lister_ids)
r=1; status=-
"$RUN/run-dopus" "$R/a dir" > "$R/run.log" 2>&1 && status=0 || status=$?
[[ $status == 0 ]] && wait_until "$(scaled 20)" opened "a dir" && [[ $(dopus_count) == "$count_before" ]] && r=0
step "run-dopus with a folder while DOpus runs opens it in a new lister, no second DOpus" $r \
    "(status $status, $(tr '\n' ' ' < "$R/run.log"))"
close_new_listers "$before"

before=$(lister_ids)
r=1
(cd "$R" && "$RUN/run-dopus" "./$odd") > "$R/run.log" 2>&1 && wait_until "$(scaled 20)" opened "$odd_end" && r=0
step "a relative path with quotes, an asterisk and braces" $r "($(tr '\n' ' ' < "$R/run.log"))"
close_new_listers "$before"

before=$(lister_ids)
r=1
"$RUN/run-dopus" "$R/a dir/shown file.txt" > "$R/run.log" 2>&1 && shown_selected && r=0
step "run-dopus with a file shows it selected in a new lister of its folder" $r \
    "($(tr '\n' ' ' < "$R/run.log"); $(tail -n 2 "$TEST_WORK/lp.log" 2>/dev/null | tr '\n' ' '))"
close_new_listers "$before"

r=1
rm -rf "$R/made by command"
"$RUN/run-dopus" --command "MakeDir \"$(aros_path "$R/made by command")\"" > "$R/run.log" 2>&1 &&
    wait_until "$(scaled 10)" test -d "$R/made by command" && r=0
step "run-dopus --command runs a command of DOpus" $r "($(tr '\n' ' ' < "$R/run.log"))"

# gio launch: the desktop entry of the run directory passes the folder as a
# URI (%U); /usr/bin/gio, as run-tests.sh puts a recorder of gio first
before=$(lister_ids)
r=1
if [[ -x /usr/bin/gio ]] && grep -q '%U' "$DOPUS_AUTOSTART_ENTRY" && grep -qx 'MimeType=inode/directory;' "$DOPUS_AUTOSTART_ENTRY"; then
    /usr/bin/gio launch "$DOPUS_AUTOSTART_ENTRY" "$R/a dir" > "$R/run.log" 2>&1 &&
        wait_until "$(scaled 20)" opened "a dir" && [[ $(dopus_count) == "$count_before" ]] && r=0
fi
step "gio launch of the desktop entry with a folder opens it in the running DOpus" $r \
    "($(tr '\n' ' ' < "$R/run.log" 2>/dev/null))"
close_new_listers "$before"

# Open directories of other programs (Library/linux_autostart_host.c) on the
# Startup page: the first of Session, the third group from the end (End, Up
# and Up), Alt+D, then the key that closes the editor
folders_option() { gtk_env_keys End Up Up alt+d "$1"; }
manager_owned() {
    [[ $(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.NameHasOwner org.freedesktop.FileManager1 2>/dev/null) == "(true,)" ]]
}
manager_free() { ! manager_owned; }
folders_default() { grep -qx "inode/directory=$1;" "$LIST" 2>/dev/null; }
uri() { python3 -c 'import pathlib, sys; print(pathlib.Path(sys.argv[1]).as_uri())' "$1"; }

cp -f "$LIST" "$R/mimeapps.before" 2>/dev/null || rm -f "$R/mimeapps.before"
printf '[Default Applications]\ninode/directory=dopus-test-folders.desktop;\n' > "$LIST"
r=1
manager_free && folders_option alt+u && wait_until "$(scaled 10)" folders_default "$ENTRY" &&
    wait_until "$(scaled 10)" manager_owned && r=0
step "Open directories of other programs and Use: the default for folders, and DOpus takes FileManager1" $r \
    "($(tr '\n' '|' < "$LIST"))"
r=1
[[ -f $COPY ]] && grep -qx 'NoDisplay=true' "$COPY" && grep -q '%U' "$COPY" && r=0
step "the entry of the run directory: a copy in the user's applications that the menus do not show" $r

before=$(lister_ids)
r=1
gdbus call --session --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method org.freedesktop.FileManager1.ShowItems "['$(uri "$R/a dir/shown file.txt")']" "" > "$R/bus.log" 2>&1 &&
    shown_selected && r=0
step "FileManager1 ShowItems shows the file selected in a new lister of its folder" $r \
    "($(tr '\n' ' ' < "$R/bus.log"))"
close_new_listers "$before"

before=$(lister_ids)
r=1
gdbus call --session --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method org.freedesktop.FileManager1.ShowFolders "['$(uri "$R/$odd")']" "" > "$R/bus.log" 2>&1 &&
    wait_until "$(scaled 20)" opened "$odd_end" && r=0
step "ShowFolders opens the folder in a new lister" $r "($(tr '\n' ' ' < "$R/bus.log"))"
close_new_listers "$before"

r=1
folders_option alt+u && wait_until "$(scaled 10)" folders_default dopus-test-folders.desktop &&
    wait_until "$(scaled 10)" manager_free && [[ ! -e $COPY ]] && r=0
step "off and Use: the program before back, FileManager1 and the copy gone" $r "($(tr '\n' '|' < "$LIST"))"

if [[ -f $R/mimeapps.before ]]; then cp -f "$R/mimeapps.before" "$LIST"; else rm -f "$LIST"; fi
alive || step "DOpus still runs" 1
rm -rf "$R"
finish gui-remote
