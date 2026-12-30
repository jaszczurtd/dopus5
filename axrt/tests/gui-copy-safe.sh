#!/usr/bin/env bash
# gui-copy-safe.sh: Copy, Move and the scripts of functions where files could
# be lost. Copy deletes the file it replaces: when the source is a link to that
# file, nothing is replaced, and DOpus says so (Program/function_support.c). Two
# drawers whose names differ only in case are two drawers. A file of /sys,
# shorter than its size, copies whole. A large file needs little memory. On a
# full disk no part of a file stays behind, and a function whose script did not
# fit in T: runs none of it (Program/function_script.c). The disk is a tmpfs
# of 1 MB in the mount namespace of DOpus (tests/mountns.py).
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
MOUNTNS=$(dirname "${BASH_SOURCE[0]}")/mountns.py
W=$TEST_WORK/safe
S=$W/safe-src
D=$W/safe-dst

# settled: no dialog, and none for 3 s more
settled() { no_dialog && pause 3 && no_dialog; }
# not_replaced: the dialog that is open takes "e" (Replace All, were it the
# replace requester) and "k" (Skip All) or Return (its only button)
not_replaced() {
    answer_dialog e || return 1
    pause 1
    if has_dialog; then xd key k; pause 1; fi
    if has_dialog; then xd key Return; fi
    wait_until "$(scaled 20)" settled
}
# copy_all <source> <destination> <Copy|Move>: all of the source. Without an
# active lister All selects the icons of the desktop.
copy_all() {
    goto_dir right "$2" && goto_dir left "$1" && activate_lister left || return 1
    click "$BUTTON_ALL"; pause 0.5
    if [[ $3 == Move ]]; then remote_cmd Move; else click "$BUTTON_COPY"; fi
}

rm -rf "$W"; mkdir -p "$S" "$D"
for f in a b; do echo "text $f" > "$S/$f.txt"; done
echo "only copy" > "$D/link.txt"; ln -s "$D/link.txt" "$S/link.txt"
# link_kept <a.txt that must be there>: the file is there, so is the link to it
link_kept() { [[ ! -L $D/link.txt && $(cat "$S/link.txt") == "only copy" && -f $1 ]]; }
r=1; right_lister && r=0
step "two listers are open" $r

r=1; copy_all "$S" "$D" Copy && not_replaced && link_kept "$D/a.txt" && r=0
alive || r=1
step "Copy of a link leaves the file it leads to" $r "($(ls -l "$D" | tr '\n' ' '))"

rm -f "$D/a.txt" "$D/b.txt"
r=1; copy_all "$S" "$D" Move && not_replaced && link_kept "$D/a.txt" && [[ ! -e $S/a.txt ]] && r=0
alive || r=1
step "Move leaves it too, and the link" $r "($(ls -l "$S" "$D" | tr '\n' ' '))"

mkdir -p "$W/Twin" "$W/twin"; echo twin > "$W/Twin/one.txt"
r=1
copy_all "$W/Twin" "$W/twin" Copy && wait_until "$(scaled 20)" cmp -s "$W/Twin/one.txt" "$W/twin/one.txt" &&
    wait_until "$(scaled 20)" settled && r=0
alive || r=1
step "drawers whose names differ in case are two drawers" $r
if has_dialog; then answer_dialog Return; fi

SYS=/sys/kernel/mm/transparent_hugepage/enabled
if [[ -r $SYS ]]; then
    remote_cmd "Copy NAME $(aros_path "$SYS") TO $(aros_path "$W/twin")/"
    same_text() { [[ $(cat "$W/twin/enabled") == "$(cat "$SYS")" ]]; }
    r=1; wait_until "$(scaled 20)" same_text && settled && r=0
    alive || r=1
    step "a file shorter than its size copies whole" $r "($(cat "$W/twin/enabled" 2>/dev/null))"
fi

# The most memory DOpus had since clear_refs, in MB
peak() { awk '/^VmHWM/ {print int($2 / 1024)}' "/proc/$DOPUS_PID/status"; }
mkdir -p "$W/large"; truncate -s 256M "$W/large/large.bin"
echo 5 > "/proc/$DOPUS_PID/clear_refs"; first=$(peak)
r=1
remote_cmd "Copy NAME $(aros_path "$W/large/large.bin") TO $(aros_path "$W/twin")/"
wait_until "$(scaled 60)" cmp -s "$W/large/large.bin" "$W/twin/large.bin" && settled && (($(peak) - first < 64)) && r=0
alive || r=1
step "a large file copies with little memory" $r "($first MB before, at most $(peak) MB)"
rm -rf "$W/large" "$W/twin"

if ! python3 "$MOUNTNS" "$DOPUS_PID" mount "$W/full"; then
    echo "SKIP the steps on a full disk: no mount namespace"
    finish gui-copy-safe
    exit
fi
full="/proc/$DOPUS_PID/root$W/full"

mkdir -p "$W/large"; head -c 2M /dev/urandom > "$W/large/large.bin"
r=1
remote_cmd "Copy NAME $(aros_path "$W/large/large.bin") TO $(aros_path "$W/full")/"
if answer_dialog s && wait_until "$(scaled 20)" settled && [[ -d $full && ! -e $full/large.bin ]]; then r=0; fi
alive || r=1
step "a copy that does not fit is reported and leaves no part behind" $r

# assign_t <directory>: T: of DOpus there, through the Assign command
assign_t() {
    goto_dir left "$1" && activate_lister left || return 1
    remote_cmd Assign
    answer_dialog_text T && wait_until "$(scaled 20)" no_dialog
}
temp_scripts() { find "$full" -name 'dopus-*'; }
mkdir -p "$W/many"
for n in $(seq 101 200); do : > "$W/many/file-with-a-longer-name-$n"; done
r=1
assign_t "$W/full" && goto_dir left "$W/many" &&
    load_bank "$W/safe.bank" "Safe test" "names|32|1|echo {F} >> '$W/names.txt'" && r=0
step "T: is on the small disk, the test bank opens" $r
eval "$(test_bank_window "Safe test")"
names() { [[ ! -e $W/names.txt ]] || tr ' ' '\n' < "$W/names.txt" | sort -u; }
run_names() {
    activate_lister left
    click "$BUTTON_ALL"; pause 1
    xd mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)) click 1
}
# 4 KB are left: the start of the script fits
cat /dev/zero > "$full/filler" 2>/dev/null; truncate -s -4096 "$full/filler"
run_names
r=1; pause 5; [[ ! -e $W/names.txt && -z $(temp_scripts) ]] && r=0
alive || r=1
step "a function whose script does not fit runs none of it" $r \
    "($(names | wc -l) of 100 names, scripts left: $(temp_scripts | wc -l))"
rm -f "$full/filler" "$W/names.txt"
run_names
all_names() { [[ $(names | wc -l) == 100 && -z $(temp_scripts) ]]; }
r=1; wait_until "$(scaled 20)" all_names && r=0
alive || r=1
step "with room for the script it runs for all files" $r "($(names | wc -l) of 100 names)"

close_bank "$W/safe.bank" "Safe test"
r=1; assign_t /tmp && goto_dir left "$S" && goto_dir right "$D" &&
    wait_until "$(scaled 20)" python3 "$MOUNTNS" "$DOPUS_PID" umount "$W/full" && r=0
step "T: is back in /tmp, the small disk unmounts" $r
finish gui-copy-safe
