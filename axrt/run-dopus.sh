#!/usr/bin/env bash
# Run the matching runtime and application from a prepared directory.
set -euo pipefail
bundle=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")

# Folders, files and commands for DOpus (dopus-dialog --send,
# Library/linux_dialog_remote.c): a path or a file: URI (the desktop entry
# passes them, %U) opens a folder or shows a file selected in its folder,
# --open, --show and --command name what to do. A DOpus that runs already
# takes them; else they wait for the DOpus that starts. The other arguments
# are those of DirectoryOpus.
remote=()
args=()
while (($#)); do
    case $1 in
        --open | --show | --command)
            if (($# < 2)); then
                echo "run-dopus: $1 needs an argument" >&2
                exit 2
            fi
            remote+=("$1" "$2")
            shift 2
            continue
            ;;
        /* | ./* | ../* | file:*) remote+=("$1") ;;
        *=*) args+=("$1") ;;
        *) if [[ -e $1 ]]; then remote+=("$1"); else args+=("$1"); fi ;;
    esac
    shift
done
set -- ${args[@]+"${args[@]}"}
sender=$bundle/DOpus5/dopus-dialog

# Hold the same lock as DirectoryOpus before touching the run directory.
# Pass its open file description through exec; DirectoryOpus takes ownership
# and marks it close-on-exec for the programs it launches.
if [[ ${DOPUS_WRITE_AUTOSTART_ENTRY:-} != 1 ]]; then
    lock_dir=/tmp/.linux-opus-$EUID
    mkdir -m 700 -- "$lock_dir" 2>/dev/null || true
    if [[ ! -d $lock_dir || -L $lock_dir || ! -O $lock_dir ||
        $(stat -c '%a' -- "$lock_dir") != 700 || -L $lock_dir/instance.lock ||
        ( -e $lock_dir/instance.lock && ( ! -f $lock_dir/instance.lock || ! -O $lock_dir/instance.lock ) ) ]]; then
        echo "Linux Opus cannot lock its instance." >&2
        exit 1
    fi
    (umask 077; : >> "$lock_dir/instance.lock")
    exec {DOPUS_INSTANCE_LOCK_FD}<>"$lock_dir/instance.lock"
    if flock -n -E 75 "$DOPUS_INSTANCE_LOCK_FD"; then
        export DOPUS_INSTANCE_LOCK_FD
    elif [[ $? == 75 ]]; then
        if ((${#remote[@]})); then
            exec {DOPUS_INSTANCE_LOCK_FD}>&-
            exec "$sender" --send "${remote[@]}"
        fi
        echo "Linux Opus is already running." >&2
        # A caller preparing an installed profile needs to know it was skipped.
        [[ ${DOPUS_INSTANCE_ONLY:-0} != 1 ]] || exit 75
        exit 0
    else
        echo "Linux Opus cannot lock its instance." >&2
        exit 1
    fi
    # The DOpus that starts takes them once it listens: from the directory
    # of the caller for relative paths, without the lock, and in a process
    # of its own that DOpus need not wait for
    if ((${#remote[@]})); then
        ( (
            exec {DOPUS_INSTANCE_LOCK_FD}>&-
            for _ in {1..300}; do
                sleep 0.2
                [[ -S $lock_dir/remote ]] || continue
                status=0
                "$sender" --send "${remote[@]}" 2> /dev/null || status=$?
                [[ $status == 1 ]] || exit "$status"
            done
            echo "run-dopus: Linux Opus did not take ${remote[*]}" >&2
        ) & )
    fi
fi

# The desktop entry that start at login copies into the user's autostart
# directory (Environment, Startup page; Library/linux_autostart_host.c): the
# menu entry of a system installation, else that of the run directory
if [[ -f $bundle/installed ]]; then
    autostart_entry=${bundle%/*/*}/share/applications/${bundle##*/}.desktop
else
    autostart_entry=$bundle/dopus5-axrt.desktop
    # The entry of the run directory names run-dopus by its absolute path, so
    # it is written again when the directory has moved (a package unpacked
    # elsewhere). The path is quoted for Exec, then escaped as a string of a
    # desktop entry; a percent sign is doubled for the arguments, and
    # /usr/bin/env keeps the executable field free of field codes, which
    # GLib checks before it expands %%. Without a right entry start at login
    # stays off. With DOPUS_WRITE_AUTOSTART_ENTRY=1 run-dopus only writes
    # the entry (prepare-run.sh).
    exec_path=$bundle/run-dopus
    exec_path=${exec_path//\\/\\\\}
    exec_path=${exec_path//\"/\\\"}
    exec_path=${exec_path//\$/\\\$}
    exec_path=${exec_path//\`/\\\`}
    exec_path=${exec_path//%/%%}
    exec_path=${exec_path//\\/\\\\}
    entry=$(printf '[Desktop Entry]\nType=Application\nName=Linux Opus\nExec=/usr/bin/env "%s" %%U\nTerminal=false\nMimeType=inode/directory;' "$exec_path")
    if [[ ! -f $autostart_entry || $(< "$autostart_entry") != "$entry" ]]; then
        if ! { printf '%s\n' "$entry" > "$autostart_entry.$$" && mv -f -- "$autostart_entry.$$" "$autostart_entry"; } 2> /dev/null; then
            rm -f -- "$autostart_entry.$$"
            echo "run-dopus: cannot write $autostart_entry, start at login stays off" >&2
            autostart_entry=
        fi
    fi
fi
if [[ ${DOPUS_WRITE_AUTOSTART_ENTRY:-} == 1 ]]; then
    [[ ! -f $bundle/installed && -n $autostart_entry ]] || exit 1
    exit 0
fi

# A system installation (axrt/make-deb.sh, marked by the file "installed") is
# read-only, while DOpus and AxRT write into the directory they run from:
# DOpus5: is PROGDIR:, the directory of the resolved DirectoryOpus, and the
# runtime takes USERSYS from the current directory. So each user runs DOpus
# from a directory of the same layout. Links there only lead to what the
# runtime or Linux opens by path (AXRTSYS, lib, the scripts); everything
# AmigaDOS reaches through PROGDIR: is a copy, since AxRT cannot load a
# module through a link inside its path (NameFromFH() gives no name). The
# program, libraries, modules and help are copied again for each new version
# of the package; USERSYS and the settings once, and then they are the user's
if [[ -f $bundle/installed ]]; then
    data=${XDG_DATA_HOME:-}
    [[ $data == /* ]] || data=${HOME:?HOME is required}/.local/share
    instance=$data/dopus5
    mkdir -m 700 -p -- "$instance"
    exec 9> "$instance/.lock"
    flock 9
    # link <entry>: the entry of the user's directory leads to the installed one
    link() {
        local target=$bundle/$1 entry=${instance:?}/$1
        [[ -L $entry && $(readlink -- "$entry") == "$target" ]] && return
        rm -rf -- "$entry"
        ln -s -- "$target" "$entry"
    }
    # copy <entry>: a copy of the installed entry, writable by the user
    copy() {
        rm -rf -- "${instance:?}/$1"
        cp -R --preserve=mode,timestamps -- "$bundle/$1" "$instance/$1"
        chmod -R u+w -- "$instance/$1"
    }
    # seed <entry>: a copy made once
    seed() {
        [[ -e $instance/$1 || -L $instance/$1 ]] || copy "$1"
    }
    # the program's files: copied again when the package changes ("installed"
    # names its version)
    program() {
        if [[ $renew == 1 ]]; then copy "$1"; else seed "$1"; fi
    }
    renew=0
    cmp -s -- "$bundle/installed" "$instance/.installed" || renew=1
    mkdir -p -- "$instance/DOpus5"
    for path in "$bundle"/* "$bundle"/DOpus5/*; do
        name=${path#"$bundle"/}
        case $name in
            installed | sanitizer | DOpus5) ;;
            AXRTSYS | lib | run-dopus | linuxfonts.py | session-client.py | window-icon.argb) link "$name" ;;
            DOpus5/Libs | DOpus5/Modules | DOpus5/Help) program "$name" ;;
            DOpus5/*) if [[ -f $path && -x $path ]]; then program "$name"; else seed "$name"; fi ;;
            *) seed "$name" ;;
        esac
    done
    rm -f -- "$instance/.installed"
    cp -- "$bundle/installed" "$instance/.installed"
    exec 9>&-
    [[ ${DOPUS_INSTANCE_ONLY:-0} != 1 ]] || exit 0
    bundle=$instance
fi
cd "$bundle"

# DOpus runs above the rest of the session, so that work in the background
# does not slow it down: in a scope of the user's systemd with the highest
# CPU weight. A scope that holds only run-dopus (a start from the menu) gets
# the weight; else DirectoryOpus starts in a scope of its own (systemd-run
# keeps the process, its files and environment). Its threads and helpers
# stay there, while the programs it starts for the user get a scope of their
# own with the usual weight (DOPUS_LAUNCH_SCOPE; Library/linux_host_env.h).
# Without the user's systemd, DOpus runs where it was started
unset DOPUS_LAUNCH_SCOPE
scope=()
cgroup=$(sed -n 's/^0:://p' /proc/self/cgroup 2> /dev/null) || cgroup=
if [[ -n $cgroup ]] && command -v systemd-run > /dev/null; then
    unit=${cgroup##*/}
    procs=()
    if [[ $cgroup == */user@"$EUID".service/* && $unit == *.scope && -r /sys/fs/cgroup$cgroup/cgroup.procs ]]; then
        mapfile -t procs < "/sys/fs/cgroup$cgroup/cgroup.procs" || procs=()
    fi
    if ((${#procs[@]} == 1)) && [[ ${procs[0]} == "$$" ]] &&
        systemctl --user set-property --runtime -- "$unit" CPUWeight=10000 &> /dev/null; then
        export DOPUS_LAUNCH_SCOPE=1
    elif systemd-run --user --scope --quiet --collect -- true &> /dev/null; then
        scope=(systemd-run --user --scope --quiet --collect --description="Linux Opus" -p CPUWeight=10000 --)
        export DOPUS_LAUNCH_SCOPE=1
    fi
fi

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
if [[ -f $autostart_entry ]]; then
    export DOPUS_AUTOSTART_ENTRY=$autostart_entry
else
    unset DOPUS_AUTOSTART_ENTRY
fi
# Linux programs started from DOpus get the session's values of the variables
# changed here back (Program/linux_launch_host.c): "+value", or "-" if unset
for name in LD_LIBRARY_PATH LC_ALL LD_PRELOAD TSAN_OPTIONS ASAN_OPTIONS AXRT_WINDOW_ICON AXRT_THEME; do
    if [[ -v $name ]]; then
        export "DOPUS_HOST_$name=+${!name}"
    else
        export "DOPUS_HOST_$name=-"
    fi
done
# The windows of the runtime draw their scroll bars and size gadget as the
# GTK theme of the session does (dopus-dialog --scrollbar-theme writes a copy
# of the skin of AxRT, Library/linux_scrollbar_theme.c; the runtime takes it
# from AXRT_THEME). An AXRT_THEME of the caller stays; if the copy fails, the
# skin of AxRT stays
unset DOPUS_SKIN_SOURCE
skin=$bundle/USERSYS/Prefs/Presets/Themes/pixblue
if [[ -z ${AXRT_THEME:-} && -x DOpus5/dopus-dialog && -d $skin ]]; then
    cache=${XDG_CACHE_HOME:-}
    [[ $cache == /* ]] || cache=${HOME:?HOME is required}/.cache
    if made=$(DOpus5/dopus-dialog --scrollbar-theme "$cache/dopus5/skins" "$skin") && [[ $made == /* && $made != *:* ]]; then
        export AXRT_THEME="ROOT:${made#/}"
        # DOpus makes the skins of a new theme itself (Program/linux_skin.c)
        export DOPUS_SKIN_SOURCE=$skin
    else
        echo "run-dopus: no skin with the scroll bars of the GTK theme, the skin of AxRT stays" >&2
    fi
fi
export LD_LIBRARY_PATH="$bundle/lib"
export LC_ALL=C.UTF-8
export AXRT_WINDOW_ICON="$bundle/window-icon.argb"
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
    exec ${scope[@]+"${scope[@]}"} python3 session-client.py "${cmd[@]}" "$@"
fi
exec ${scope[@]+"${scope[@]}"} "${cmd[@]}" "$@"
