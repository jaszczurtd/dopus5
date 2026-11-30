#!/usr/bin/env bash
# Run the matching runtime and application from a prepared directory.
set -euo pipefail
bundle=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")
cd "$bundle"

# Seed the shared Environment once, from the bundle the user launches first.
unset DOPUS_ENVIRONMENT_DIR
env_file=
portable=${DOPUS_PORTABLE:-0}
for arg in "$@"; do
    [[ ${arg^^} != ENVIRONMENT=* ]] || portable=1
done
if [[ $portable != 1 ]]; then
    config=${XDG_CONFIG_HOME:-}
    [[ $config == /* ]] || config=${HOME:?HOME is required}/.config
    profile=$config/dopus5/Environment
    mkdir -m 700 -p -- "$profile"
    env_file=$profile/default
    if [[ ! -f $env_file ]]; then
        seed=$(mktemp -- "$profile/.default.XXXXXX")
        trap 'rm -f -- "$seed"' EXIT
        cp -- "$bundle/DOpus5/Environment/default" "$seed"
        if ! ln -T -- "$seed" "$env_file" 2>/dev/null && [[ ! -f $env_file ]]; then
            printf 'run-dopus: cannot initialise Environment at %s\n' "$env_file" >&2
            exit 1
        fi
        rm -f -- "$seed"
        trap - EXIT
    fi
    export DOPUS_ENVIRONMENT_DIR=$profile
fi

# The fonts of the Linux desktop go into USERSYS before the runtime reads its
# font preferences (linuxfonts.py, with the session's environment); if that
# fails, the fonts of AxRT stay
if [[ -f linuxfonts.py ]]; then
    python3 linuxfonts.py "$bundle" "$env_file" || echo "run-dopus: linuxfonts.py failed, the fonts of AxRT stay" >&2
fi
# Linux programs started from DOpus get the session's values of the variables
# changed here back (Program/linux_launch_host.c): "+value", or "-" if unset
for name in LD_LIBRARY_PATH LC_ALL LD_PRELOAD TSAN_OPTIONS ASAN_OPTIONS; do
    if [[ -v $name ]]; then
        export "DOPUS_HOST_$name=+${!name}"
    else
        export "DOPUS_HOST_$name=-"
    fi
done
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
    cmd=(setarch "$(uname -m)" -R env LD_PRELOAD="$lib" ./DOpus5/DirectoryOpus)
else
    cmd=(./DOpus5/DirectoryOpus)
fi
# Started by the session manager (autostart): run DOpus as a session client,
# so that logging out ends it with SIGTERM before the X server goes away
if [[ -n ${DESKTOP_AUTOSTART_ID:-} && -f session-client.py ]] &&
    python3 -c 'import gi; gi.require_version("Gio", "2.0")' 2> /dev/null; then
    exec python3 session-client.py "${cmd[@]}" "$@"
fi
exec "${cmd[@]}" "$@"
