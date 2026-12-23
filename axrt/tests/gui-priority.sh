#!/usr/bin/env bash
# The priority of DOpus as run-dopus starts it (Library/linux_host_env.h):
# started from a cgroup it shares, here that of the test, DOpus runs in a
# scope of the user's systemd of its own with the highest CPU weight;
# started in a scope that holds only run-dopus, as the menu of a desktop
# starts it, that scope gets the weight. The threads and helpers of DOpus
# (dopus-dialog) stay in its scope, while a program it starts for the user
# (the Linux command) runs in a scope of its own with the usual weight and
# without DOPUS_LAUNCH_SCOPE. Standalone: it starts DOpus itself, twice;
# skipped without the user's systemd.
# gui-priority.sh <run directory>
set -uo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
bundle=$1
export LC_ALL=C.UTF-8
DOPUS_PID=0
. "$tests/lib.sh"
work=$TEST_WORK/priority
rm -rf "$work"
mkdir -p "$work"
DOPUS_LOG=$work/dopus.log

stop() {
    [[ $DOPUS_PID != 0 ]] || return 0
    kill -TERM "$DOPUS_PID" 2> /dev/null
    wait_until "$(scaled 30)" eval '! running "$DOPUS_PID"' || kill -KILL "$DOPUS_PID" 2> /dev/null
    wait "$DOPUS_PID" 2> /dev/null
    DOPUS_PID=0
}
trap stop EXIT

if ! systemd-run --user --scope --quiet --collect -- true 2> /dev/null; then
    echo "SKIP no systemd of the user"
    exit 0
fi

# cgroup <pid>: the cgroup of the process; weight <cgroup>: its CPU weight
cgroup() { sed -n 's/^0:://p' "/proc/$1/cgroup" 2> /dev/null; }
weight() { cat "/sys/fs/cgroup$1/cpu.weight" 2> /dev/null; }
# report.sh <n>: what the Linux command sees, in report-<n>: the cgroup of
# its shell and the CPU weight of that cgroup (gone with the program; "-"
# without the file), then DOPUS_LAUNCH_SCOPE
cat > "$work/report.sh" << 'EOF'
out=${0%/*}/report-$1
cgroup=$(sed -n 's/^0:://p' /proc/self/cgroup)
weight=$(cat "/sys/fs/cgroup$cgroup/cpu.weight" 2> /dev/null) || weight=-
printf '%s\n' "$cgroup" "$weight" "${DOPUS_LAUNCH_SCOPE-none}" > "$out.tmp" && mv "$out.tmp" "$out"
EOF
helpers() { pgrep -P "$DOPUS_PID" -x dopus-dialog; }
# in_scope <scope> <pid>...: each process runs in that scope, each thread too
in_scope() {
    local scope=$1 pid task
    shift
    (($#)) || return 1
    for pid in "$@"; do
        for task in /proc/"$pid"/task/*; do
            [[ $(sed -n 's/^0:://p' "$task/cgroup" 2> /dev/null) == "$scope" ]] || return 1
        done
    done
}

starts=0
# check_dopus <how> <expected scope>: the scope of the DOpus started <how>
# (a glob of its path), its weight, its threads, its helpers and the scope of
# a program for the user
check_dopus() {
    local how=$1 expected=$2 scope r report
    r=1
    wait_until "$(scaled 60)" lister_window left && pause 2 && r=0
    step "run-dopus started $how starts DOpus" $r
    if [[ $r != 0 ]]; then
        cat "$DOPUS_LOG"
        return 1
    fi
    scope=$(cgroup "$DOPUS_PID")
    # shellcheck disable=SC2053 # a glob
    [[ $scope == $expected && $scope != "$(cgroup $$)" ]]
    step "DOpus started $how runs in its scope" $? "($scope)"
    [[ $(weight "$scope") == 10000 ]]
    step "the scope of DOpus started $how has the highest CPU weight" $? "($(weight "$scope"))"
    in_scope "$scope" "$DOPUS_PID"
    step "the threads of DOpus started $how run in its scope" $?
    r=1
    wait_until "$(scaled 20)" helpers && in_scope "$scope" $(helpers) && r=0
    step "the helpers of DOpus started $how (dopus-dialog) run in its scope" $r "($(helpers | tr '\n' ' '))"

    starts=$((starts + 1))
    report=$work/report-$starts
    remote_cmd "Linux sh $work/report.sh $starts"
    wait_until "$(scaled 10)" test -s "$report"
    { read -r user_scope && read -r user_weight && read -r launch; } 2> /dev/null < "$report" ||
        user_scope= user_weight= launch=
    [[ $user_scope == */run-*.scope && $user_scope != "$scope" && $user_weight == 100 ]]
    step "a program of the user from DOpus started $how runs in a scope of its own with the usual weight" $? \
        "($user_scope $user_weight)"
    [[ $launch == none ]]
    step "a program of the user from DOpus started $how gets no DOPUS_LAUNCH_SCOPE" $? "($launch)"
}

"$bundle/run-dopus" > "$DOPUS_LOG" 2>&1 < /dev/null &
DOPUS_PID=$!
check_dopus "from a shared cgroup" "*/app.slice/run-*.scope"
stop

unit=dopus-test-priority-$$
DOPUS_LOG=$work/dopus-alone.log
systemd-run --user --scope --quiet --collect --unit="$unit" -- "$bundle/run-dopus" > "$DOPUS_LOG" 2>&1 < /dev/null &
DOPUS_PID=$!
check_dopus "in a scope of its own" "*/$unit.scope"
finish gui-priority
