#!/usr/bin/env bash
# gui-open.sh: a double-click on a file that no DOpus filetype claims opens
# it the way a Linux file manager does. A Linux program and a #! script with
# the execute bit run as Linux processes in the file's drawer, without the
# variables that only DOpus needs (DOPUS_HOST_*, a preloaded sanitizer); a
# text file, a PNG picture and a script without the execute bit go to
# xdg-open. run-tests.sh puts a recording xdg-open first in PATH; it writes
# "<working directory>|<arguments>" to $TEST_WORK/xdg-open.log. The programs
# leave their marks in the parent drawer, so the lister rows stay in place.
# shellcheck source=lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
M=$TEST_WORK/open
OPENED=$TEST_WORK/xdg-open.log

rm -rf "$M" "$OPENED" "$TEST_WORK"/*.ran
mkdir -p "$M"
echo "a text file" > "$M/a-doc.txt"
python3 "$(dirname "${BASH_SOURCE[0]}")/theme.py" png "$M/b-pic.png"
cat > "$M/c-prog.c" << 'EOF'
#include <stdio.h>
#include <unistd.h>
int main(void)
{
    char dir[4096];
    FILE *f = fopen("../c-prog.ran", "w");
    if (!f || !getcwd(dir, sizeof(dir)))
        return 1;
    fprintf(f, "%s\n", dir);
    return fclose(f) != 0;
}
EOF
gcc -O2 -o "$M/c-prog" "$M/c-prog.c" && rm "$M/c-prog.c"
cat > "$M/d-script.sh" << 'EOF'
#!/bin/sh
{ pwd; echo "preload=${LD_PRELOAD:-}"; env | grep -c '^DOPUS_HOST_'; } > ../d-script.ran
EOF
chmod +x "$M/d-script.sh"
printf '#!/bin/sh\ntouch ../e-noexec.ran\n' > "$M/e-noexec.sh"
chmod -x "$M/e-noexec.sh"

setpath left "$(aros_path "$M")/"
# the lister's title names the drawer once it has read it ("ROOT:..open")
showing() { local g; read -r -a g <<< "$(lister_window left)" && [[ $(xd getwindowname "${g[0]}") == *..open ]]; }
wait_until "$(scaled 30)" showing
wait_screen "$(scaled 20)" 1
# rows: a-doc.txt, b-pic.png, c-prog, d-script.sh, e-noexec.sh
for y in "$ROW1" "$ROW2" "$ROW3" "$ROW4" $((ROW4 + 8)); do
    xd mousemove "$LIST_X" "$y" click --repeat 2 --delay 120 1
    pause 1.5
done

opened() { grep -qxF "$M|$M/$1" "$OPENED"; }
for f in a-doc.txt b-pic.png e-noexec.sh; do
    r=1; wait_until "$(scaled 10)" opened "$f" && r=0
    step "xdg-open gets $f in its drawer" $r "$(tr '\n' ' ' 2>/dev/null < "$OPENED")"
done

ran() { [[ -s $TEST_WORK/$1.ran ]]; }
r=1; wait_until "$(scaled 10)" ran c-prog && [[ $(cat "$TEST_WORK/c-prog.ran") == "$M" ]] && r=0
step "Linux program runs in its drawer" $r
r=1
if wait_until "$(scaled 10)" ran d-script; then
    mapfile -t out < "$TEST_WORK/d-script.ran"
    [[ ${out[0]} == "$M" && ${out[1]} == "preload=" && ${out[2]} == 0 ]] && r=0
fi
step "script runs in its drawer without DOpus variables" $r "$(tr '\n' ' ' 2>/dev/null < "$TEST_WORK/d-script.ran")"
[[ ! -e $TEST_WORK/e-noexec.ran ]]; step "script without execute bit does not run" $?
n=$(grep -c . "$OPENED" 2>/dev/null)
[[ $n == 3 ]]; step "only the documents go to xdg-open" $? "($n)"

finish gui-open
