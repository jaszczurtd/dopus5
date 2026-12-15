#!/usr/bin/env bash
# hang-dump.sh <pid> <file>: what the threads of a running process do, added
# to <file>. run-tests.sh and the GUI tests that start DOpus themselves call
# it when DOpus has not started in time, before they stop it.
#
# Per thread: name, state, the kernel function it sleeps in and its system
# call (/proc/<pid>/task/*/syscall needs the right to trace the process).
# Then the stacks of eu-stack (elfutils), the memory map for addr2line, and
# the start watchdog report of AxRT ($XDG_STATE_HOME/axrt/start-*.txt), when
# the runtime wrote one, copied next to <file>. kernel.yama.ptrace_scope=1
# (the Ubuntu default) lets only an ancestor trace a process, so eu-stack and
# the system calls go through sudo when it asks for no password.
set -u
# /proc gives bytes: thread names of AmigaOS tasks need not be UTF-8
export LC_ALL=C
pid=$1 out=$2

if [[ ! -d /proc/$pid ]]; then
    echo "hang-dump: process $pid has ended" >> "$out"
    exit 0
fi
sudo=()
sudo -n true 2> /dev/null && sudo=(sudo -n)
{
    echo "== $(date '+%F %T') process $pid: $(tr '\0' ' ' < "/proc/$pid/cmdline")"
    echo "== threads: id, name, state, kernel function, system call (number, arguments, stack pointer, address)"
    for t in "/proc/$pid"/task/*; do
        printf '%s "%s" %s %s %s\n' "${t##*/}" "$(tr -d '\n' < "$t/comm" 2> /dev/null | tr -c '[:print:]' '?')" \
            "$(sed 's/.*) \(.\).*/\1/' "$t/stat" 2> /dev/null)" "$(cat "$t/wchan" 2> /dev/null)" \
            "$("${sudo[@]}" cat "$t/syscall" 2> /dev/null || echo -)"
    done
    echo "== eu-stack"
    if command -v eu-stack > /dev/null; then
        # it also fails when one frame does not unwind, after the other stacks
        timeout 120 "${sudo[@]}" eu-stack -m -i -p "$pid" 2>&1 || echo "(eu-stack exit status $?)"
    else
        echo "(no eu-stack: install elfutils)"
    fi
    echo "== maps"
    cat "/proc/$pid/maps" 2>&1
} >> "$out" 2>&1
for report in "${XDG_STATE_HOME:-$HOME/.local/state}"/axrt/start-*.txt; do
    [[ -f $report ]] && cp -- "$report" "$(dirname "$out")/"
done
exit 0
