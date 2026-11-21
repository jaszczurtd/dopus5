#!/usr/bin/env bash
# Run the matching runtime and application from a prepared directory.
set -euo pipefail
bundle=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")
cd "$bundle"
export LD_LIBRARY_PATH="$bundle/lib"
export LC_ALL=C.UTF-8
if [[ -f sanitizer ]]; then
    # diagnostic build (prepare-run.sh with SANITIZE): kind and runtime
    { read -r _; read -r lib; } < sanitizer
    # The deadlock detector reports two lock order inversions in the
    # runtime's start-up in every program, and runtime leaks would bury
    # LeakSanitizer reports; both stay off unless the caller turns them on
    # (its options come later and win).
    export TSAN_OPTIONS="detect_deadlocks=0 ${TSAN_OPTIONS:-}"
    export ASAN_OPTIONS="detect_leaks=0 ${ASAN_OPTIONS:-}"
    # GCC 13's ThreadSanitizer cannot map its shadow with 32 bits of mmap
    # randomisation
    exec setarch "$(uname -m)" -R env LD_PRELOAD="$lib" ./DOpus5/DirectoryOpus "$@"
fi
exec ./DOpus5/DirectoryOpus "$@"
