#!/usr/bin/env bash
# Selected names span several shell commands. Each command must still fit
# the variable, lister query and both (shell-quoted) directories at its end.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
W=$TEST_WORK/shell-batches
S="$W/source's files"
D="$W/destination's files"
mkdir -p "$S" "$D"
for i in {001..120}; do
    touch "$S/s$i" "$D/d$i"
done
v=$(printf '%060d' 0)
envfile=$RUN_DIR/USERSYS/Prefs/Env-Archive/DOpusBatchArgument
printf '%s' "$v" > "$envfile"

cat > "$W/record" <<'RECORD'
#!/usr/bin/env bash
key=$1
shift
root=$(dirname "$0")
names=()
while (( $# > 0 )) && [[ $1 != END ]]; do
    names+=("$1")
    shift
done
shift
printf '%s\n' "$@" >> "$root/$key.values"
printf '%s\n' "${names[@]}" >> "$root/$key.names"
RECORD
chmod +x "$W/record"
BANK=$W/batches.bank
right_lister && goto_dir right "$D" && goto_dir left "$S"
buttons=()
for code in O F dO dF; do
    buttons+=("$code|32|1|../record $code {$code} END {vDOpusBatchArgument} {Ql} {s} {d}")
done
buttons+=("req|32|1|../record request {O} END {RsValue} {Ql} {s} {d}"
          "mix|32|1|../record mixed {O} END {do} {RsValue} {Ql}"
          "group|32|1|../record paired {O} END {do} {RsValue} {Ql}"
          "other|32|1|../record reverse {dO} END {o} {RsValue} {Ql}"
          "limit|33|1|../record refused {O} END {do} {RsValue} {Ql} $(printf '%0440d' 0)")
# The final button contains two separate AmigaDOS instructions. In a FUNC
# chunk each instruction ends with NUL and its big-endian 16-bit type.
r=1
if python3 - "$(dirname "${BASH_SOURCE[0]}")" "$RUN_DIR/DOpus5/Buttons/Vertical" \
        "$BANK" "${buttons[@]}" <<'PYBANK'
import struct
import sys
sys.path.insert(0, sys.argv[1])
from bank import main

separator = (b"\0" + struct.pack(">h", 1)).decode("latin-1")
paired = separator.join(("../record adjacent {O} END {o} {RsValue} {Ql}", "printf done > ../later.txt"))
main([sys.argv[2], sys.argv[3], "Grouped names", "1000", "60", "140", *sys.argv[4:], "same|32|1|" + paired])
PYBANK
then
    dopus_cmd "+LoadButtons $(aros_path "$BANK")"
    wait_until "$(scaled 20)" test_bank_window 'Grouped names' && r=0
fi
step "the grouped-selection bank opens" $r
eval "$(test_bank_window 'Grouped names')"
bx=$((X + WIDTH / 2)); by=$((Y + (WIDTH > HEIGHT ? 6 : 13)))

# The name field explicitly makes a lister the source, also when the native
# title bar only changes keyboard focus.
source_lister() {
    local id x y width height
    read -r id x y width height <<< "$(lister_window "$1")"
    xd mousemove $((x + 150)) $((y + 39)) click 1
    pause 0.6
}
i=0
for code in O F dO dF request; do
    dir=$S; stem=s
    if [[ $code == d* ]]; then
        dir=$D; stem=d
        source_lister right
        click "$BUTTON_ALL"; pause 0.5
    fi
    source_lister left
    click "$BUTTON_ALL"; pause 0.5
    xd mousemove "$bx" $((by + 12 * i)) click 1
    i=$((i + 1))
    if [[ $code == request ]]; then answer_dialog_text "$v"; fi

    prefix=$stem
    [[ $code != *F ]] || prefix=$dir/$stem
    for n in {001..120}; do printf '%s%s\n' "$prefix" "$n"; done > "$W/expected"
    complete() { [[ -s $W/$code.names ]] && cmp -s "$W/expected" "$W/$code.names"; }
    r=1
    if wait_until "$(scaled 12)" complete && wait_until "$(scaled 3)" test -s "$W/$code.values"; then
        awk -v variable="$v" -v src="$S/" -v dest="$D/" '
            NR % 4 == 1 && $0 != variable { bad=1 }
            NR % 4 == 2 && $0 !~ /^[1-9][0-9]*$/ { bad=1 }
            NR % 4 == 3 && $0 != src { bad=1 }
            NR % 4 == 0 && $0 != dest { bad=1 }
            END { exit bad || NR < 8 || NR % 4 != 0 }
        ' "$W/$code.values" && r=0
    fi
    step "{$code} passes all 120 entries once across multiple complete commands" $r
done
# A single destination name consumes its entry after the group. Check the
# visible arguments with a short line, then that no terminal or helper runs
# when the combined selections and the requester answer exceed the limit.
source_lister right
click "$BUTTON_ALL"; pause 0.6
source_lister left
click "$BUTTON_NONE"; pause 0.6
read -r _ x y _ _ <<< "$(lister_window left)"
xd mousemove $((x + 80)) $((y + 99)) click 1; pause 0.5
xd mousemove "$bx" $((by + 12 * i)) click 1
r=1
if answer_dialog_text complete && wait_until "$(scaled 10)" test -s "$W/mixed.names"; then
    mapfile -t values < "$W/mixed.values"
    [[ $(cat "$W/mixed.names") == s001 && ${values[0]} == d001 && ${values[1]} == complete &&
        ${values[2]} =~ ^[1-9][0-9]*$ && ${#values[@]} == 3 ]] && r=0
fi
step "one command receives the source group, destination entry and requester answer" $r

pair_button=$((i + 1))
for group in paired reverse; do
    source_lister right
    click "$BUTTON_ALL"; pause 0.6
    source_lister left
    click "$BUTTON_ALL"; pause 0.6
    xd mousemove "$bx" $((by + 12 * pair_button)) click 1
    pair_button=$((pair_button + 1))
    prefix=s; opposite=d
    if [[ $group == reverse ]]; then prefix=d; opposite=s; fi
    for n in {001..120}; do printf '%s%s\n' "$prefix" "$n"; done > "$W/expected"
    r=1
    if answer_dialog_text "$v" && wait_until "$(scaled 12)" cmp -s "$W/expected" "$W/$group.names"; then
        awk -v variable="$v" -v opposite="$opposite" '
            NR % 3 == 1 && $0 != sprintf("%s%03d", opposite, ++groups) { bad=1 }
            NR % 3 == 2 && $0 != variable { bad=1 }
            NR % 3 == 0 && $0 !~ /^[1-9][0-9]*$/ { bad=1 }
            END { exit bad || groups < 2 || NR != groups * 3 }
        ' "$W/$group.values" && r=0
    fi
    step "$group groups split around each opposite-lister name and the full requester answer" $r
done

source_lister left
click "$BUTTON_NONE"; pause 0.6
xd mousemove $((x + 80)) $((y + 99)) click 1; pause 0.5
term_log=$TEST_WORK/x-terminal-emulator.log
touch "$term_log"
before=$(wc -c < "$term_log")
xd mousemove "$bx" $((by + 12 * pair_button)) click 1
r=1
if answer_dialog_text "$v"; then
    pause 2
    [[ ! -e $W/refused.names && ! -e $W/refused.values && $(wc -c < "$term_log") == "$before" ]] && r=0
fi
step "an over-limit single pair executes no command and opens no terminal" $r
source_lister left
click "$BUTTON_ALL"; pause 0.6
xd mousemove "$bx" $((by + 12 * (pair_button + 1))) click 1
for n in $(seq 1 2 120); do printf 's%03d\n' "$n"; done > "$W/expected"
r=1
if answer_dialog_text "$v" && wait_until "$(scaled 12)" test -s "$W/later.txt" &&
    cmp -s "$W/expected" "$W/adjacent.names" && [[ $(cat "$W/later.txt") == done ]]; then
    awk -v variable="$v" '
        NR % 3 == 1 && $0 != sprintf("s%03d", 2 * ++groups) { bad=1 }
        NR % 3 == 2 && $0 != variable { bad=1 }
        NR % 3 == 0 && $0 !~ /^[1-9][0-9]*$/ { bad=1 }
        END { exit bad || groups != 60 || NR != groups * 3 }
    ' "$W/adjacent.values" && r=0
fi
step "one lister supplies 60 pairs and the following instruction runs" $r
rm -f "$envfile"
r=1; close_bank "$BANK" 'Grouped names' && r=0
step "the grouped-selection bank closes" $r
finish gui-shell-batches
