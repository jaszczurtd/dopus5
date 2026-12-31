#!/usr/bin/env bash
# Clean build of AxRuntime and DOpus5 (x86_64-axrt).
#
#   build-all.sh [--install-deps | --install-missing] [--reuse-runtime]
#                [--ports-sources <dir>] [--test]
#   build-all.sh --print-deps
#
# Steps: build dependencies (optional apt install), AxRuntime from the
# submodule third_party/AxRuntime, xadmaster library from AROS-Contrib at
# CONTRIB_SHA, DOpus5 from the repository that contains this script, report
# of unresolved symbols; with --test also the tests of run-tests.sh (in
# Xvfb), whose packages then join the dependencies.
#
# The submodule is AxRuntime from deadwood2/AROS, branch alt-runtime-dopus,
# which holds the changes of the port. A git checkout without it gets it first
# (git submodule update --init). The build copies its files, without .git,
# to WORK/AROS, so local changes in the submodule build too and the build
# leaves the submodule as it is.
#
# --install-deps installs all dependencies with apt, --install-missing only
# those not installed (no apt call when none is missing). apt removes nothing
# (--no-remove): a package that conflicts with one of them, such as a cross
# gcc with gcc-multilib, stops the build instead. --reuse-runtime
# keeps the AxRuntime build in WORK when it comes from the same submodule
# files and CONTRIB_SHA (its logs record them); DOpus5 is built clean anyway.
# --print-deps prints the build packages, one per line, and does nothing
# else (bootstrap.sh installs them).
#
# Environment:
#   WORK      work directory for AxRT sources and build (default ~/axrt-work);
#             the AxRT build tree in it is deleted and rebuilt
#   JOBS      parallel make jobs (default: nproc)
#   DOPUS_GUI_TESTS  --test runs this list of GUI tests for a spot check
#
# The %fetch rules of the AxRT build download the sources of its ports into
# $WORK/portssources once. Seed zlib from the AROS source cache so the AROS
# patch applies even if Chromium changes its moving lkgr branch, and xz from
# its release on GitHub: its only origin in the AxRT build, tukaani.org, only
# redirects there and at times does not answer GitHub runners.
# --ports-sources fills $WORK/portssources from a directory with the files of
# a build that worked (its logs/portssources.sha256 lists them) before the
# build; files already there stay.
set -euo pipefail
export LC_ALL=C.UTF-8

CONTRIB_REPO=https://github.com/aros-development-team/contrib.git
CONTRIB_SHA=a164e1ce270da2e4fda9480d61f7e73f7a11efb6
ZLIB_CACHE=https://raw.githubusercontent.com/aros-development-team/external-sources/d4b2569b8374ce07aec4498dcf279b79e395225c/zlib.tar.gz
ZLIB_SHA256=9298ad1c8498a60cd10f97b5724955fcac4f0343ecdc1ec80ceecfe43cd92cc5
XZ_URL=https://github.com/tukaani-project/xz/releases/download/v5.8.1/xz-5.8.1.tar.gz
XZ_SHA256=507825b599356c10dca1cd720c9d0d0c9d5400b9de300af00e4d1ea150795543

# Ubuntu 24.04 / Linux Mint 22 package names: the AxRT INSTALL.md list,
# what the AxRT fetch script unpacks and patches with (a plain Ubuntu lacks
# unzip), rsync and patchelf for working with the results, dpkg-dev for
# make-deb.sh; libsoup and json-glib for the check for a new version in the
# dialog helper (source/Library/linux_dialog_update.c).
DEPS=(git gcc g++ make gawk bison flex bzip2 netpbm autoconf automake
      libx11-dev libxext-dev libc6-dev liblzo2-dev libxxf86vm-dev libpng-dev
      gcc-multilib libsdl1.2-dev byacc python3-mako libxcursor-dev cmake
      genisoimage dh-make yasm curl nasm xorriso mtools libjpeg-dev
      libxinerama-dev unzip patch xz-utils rsync patchelf libarchive-dev libarchive-tools
      valgrind ca-certificates libgtk-3-dev libcinnamon-desktop-dev libpango1.0-dev
      libsoup-3.0-dev libjson-glib-dev ffmpeg ffmpegthumbnailer pkg-config dpkg-dev
      libavformat-dev libavcodec-dev libavutil-dev libswscale-dev)
# run-tests.sh: X server, input, keyboard layouts and screenshots, pgrep,
# the MIME database, SVG icons drawn by the dialog helper
# (gui-themeicons.sh), a session bus of the run (the tray of gui-tray.sh)
TEST_DEPS=(xvfb xdotool x11-apps x11-utils x11-xkb-utils procps shared-mime-info librsvg2-common elfutils dbus-daemon gvfs
           libxdamage-dev libxtst-dev)

DOPUS_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
AXRT_DIR=$DOPUS_DIR/third_party/AxRuntime
WORK=${WORK:-$HOME/axrt-work}
JOBS=${JOBS:-$(nproc)}
install_deps=no
install_missing=no
reuse_runtime=no
ports_sources=
run_tests=no

while [[ $# -gt 0 ]]; do
    case $1 in
    --install-deps) install_deps=yes; shift ;;
    --install-missing) install_missing=yes; shift ;;
    --reuse-runtime) reuse_runtime=yes; shift ;;
    --ports-sources) ports_sources=$(realpath "$2"); shift 2 ;;
    --test) run_tests=yes; shift ;;
    --print-deps) printf '%s\n' "${DEPS[@]}"; exit 0 ;;
    *) echo "build-all: unknown argument $1" >&2; exit 2 ;;
    esac
done

if [[ -n $ports_sources && ! -d $ports_sources ]]; then
    echo "build-all: no directory $ports_sources" >&2
    exit 2
fi

BUILD=$WORK/alt-runtimelinux-x86_64-d
SDK=$BUILD/bin/runtimelinux-x86_64/AROS/Development
LOGS=$WORK/logs
start=$SECONDS

step() { printf '\n==== [%s, +%ds] %s\n' "$(date +%H:%M:%S)" $((SECONDS - start)) "$*"; }

# seed_port <file> <url> <sha256>: a port source in $WORK/portssources, unless
# it is there already
seed_port() {
    [[ ! -f $WORK/portssources/$1 ]] || return 0
    (
        cd "$WORK/portssources"
        archive=$(mktemp "$1.XXXXXX")
        trap 'rm -f -- "$archive"' EXIT
        curl -fLsS --retry 2 -o "$archive" "$2"
        printf '%s  %s\n' "$3" "$archive" | sha256sum -c -
        mv -- "$archive" "$1"
    )
}

# fetch_commit <dir> <repo> <sha> [sparse path]
fetch_commit() {
    local dir=$1 src=$2 sha=$3 sparse=${4:-}
    rm -rf "$dir"
    git init -q "$dir"
    if [[ -n $sparse ]]; then
        git -C "$dir" sparse-checkout set "$sparse"
        git -C "$dir" fetch -q --depth 1 --filter=blob:none "$src" "$sha"
    else
        git -C "$dir" fetch -q --depth 1 "$src" "$sha"
    fi
    git -C "$dir" -c advice.detachedHead=false checkout -q "$sha"
    [[ $(git -C "$dir" rev-parse HEAD) == "$sha" ]]
}

[[ $run_tests == yes ]] && DEPS+=("${TEST_DEPS[@]}")
# root (a container) needs no sudo
SUDO=sudo
[[ $(id -u) == 0 ]] && SUDO=

# --no-remove: apt -y would remove a conflicting package without asking
apt_install() {
    $SUDO apt-get update
    $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-remove "$@" || {
        echo "build-all: apt-get install failed; it removes nothing, so a package that conflicts with these (a cross gcc with gcc-multilib) has to go first" >&2
        exit 1
    }
}

step "dependencies"
if [[ $install_deps == yes ]]; then
    apt_install "${DEPS[@]}"
fi
missing_packages() {
    missing=()
    for p in "${DEPS[@]}"; do
        dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
    done
}
missing_packages
if [[ ${#missing[@]} -gt 0 && $install_missing == yes ]]; then
    apt_install "${missing[@]}"
    missing_packages
fi
if [[ ${#missing[@]} -gt 0 ]]; then
    echo "build-all: missing packages: ${missing[*]} (use --install-deps or --install-missing)" >&2
    exit 1
fi

step "AxRuntime sources (third_party/AxRuntime)"
if [[ ! -f $AXRT_DIR/configure ]]; then
    if git -C "$DOPUS_DIR" rev-parse --git-dir > /dev/null 2>&1; then
        git -C "$DOPUS_DIR" submodule update --init --depth 1 third_party/AxRuntime
    fi
    [[ -f $AXRT_DIR/configure ]] || { echo "build-all: no AxRuntime sources in $AXRT_DIR" >&2; exit 1; }
fi
# The files of the submodule (names, executable bits, links and contents)
# name the runtime they build; a commit, where git knows it, goes into the
# logs too
axrt_source=$(cd "$AXRT_DIR" && {
    find . -path ./.git -prune -o -type f -perm -u+x -printf 'x %p\n' -o -type l -printf 'l %p %l\n' | LC_ALL=C sort
    find . -path ./.git -prune -o -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum
} | sha256sum | cut -d' ' -f1)
axrt_commit=unknown
if [[ -e $AXRT_DIR/.git ]]; then
    axrt_commit=$(git -C "$AXRT_DIR" rev-parse HEAD)
    [[ -z $(git -C "$AXRT_DIR" status --porcelain) ]] || axrt_commit="$axrt_commit with local changes"
fi
echo "AxRuntime $axrt_commit, files $axrt_source"

mkdir -p "$WORK" "$LOGS"
cd "$WORK"

# copy_sources: the files of the submodule in WORK/AROS, where the build adds
# AROS-Contrib and resets the time stamps
copy_sources() {
    rsync -a --delete --exclude .git "$AXRT_DIR/" AROS/
}

# runtime_kept: the AxRuntime build in WORK comes from the same submodule
# files and AROS-Contrib commit
runtime_kept() {
    [[ $reuse_runtime == yes && -f $LOGS/versions.txt ]] &&
        grep -qx "AXRT_SOURCE=$axrt_source" "$LOGS/versions.txt" &&
        grep -qx "CONTRIB_SHA=$CONTRIB_SHA" "$LOGS/versions.txt" || return 1
    for f in lib/libaxrt-4.0.so lib/axrt.specs lib/axrt.ld include/proto/xadmaster.h; do
        [[ -f $SDK/$f ]] || return 1
    done
    [[ -f $BUILD/bin/runtimelinux-x86_64/AROS/Libs/xadmaster.library ]]
}

build_runtime() {
    step "copy of the AxRuntime sources ($WORK/AROS)"
    copy_sources

    step "AROS-Contrib xad sources $CONTRIB_SHA"
    fetch_commit AROS/contrib "$CONTRIB_REPO" "$CONTRIB_SHA" workbench/libs/xad

    # A checkout writes the files in no fixed order within the same second, so a
    # generated configure can come out a few nanoseconds older than its
    # configure.in. make then runs autoconf and config.status --recheck in AHI,
    # which drops the tool settings AROS passed to configure (ar without its
    # flags), and the build fails now and then. One time stamp for every source
    # file keeps the generated ones up to date.
    stamp=$(date +%s)
    find AROS \( -path AROS/.git -o -path AROS/contrib/.git \) -prune -o -print0 |
        xargs -0 touch -c -h -d "@$stamp"

    step "AxRuntime configure and build (log: $LOGS/axrt-build.log)"
    rm -rf "$BUILD"
    mkdir -p "$BUILD" "$WORK/portssources"
    if [[ -n $ports_sources ]]; then
        cp -a --update=none "$ports_sources/." "$WORK/portssources/"
    fi
    seed_port zlib.tar.gz "$ZLIB_CACHE" "$ZLIB_SHA256"
    seed_port xz-5.8.1.tar.gz "$XZ_URL" "$XZ_SHA256"
    # errexit does not apply inside a subshell that is the left side of ||, so the
    # steps are chained with &&.
    # Workaround: the AxRT rule that copies axrt.ld into Development/lib does not
    # create that directory (the axrt.specs rule next to it does, see
    # arch/all-runtime/axrt/mmakefile.src); with parallel make the copy can run
    # first and fail. Creating the directory up front removes the race. The
    # runtime of the submodule fixes the rule itself; the directory stays for
    # runtimes without that fix.
    (
        cd "$BUILD" &&
        ../AROS/configure --target=runtimelinux-x86_64 \
            --with-aros-toolchain-install="$WORK/toolchain-alt-runtimelinux-x86_64" \
            --with-portssources="$WORK/portssources" --enable-debug &&
        mkdir -p "$SDK/lib" &&
        make -j "$JOBS" &&
        make xadmaster-library -j "$JOBS"
    ) > "$LOGS/axrt-build.log" 2>&1 || { tail -n 40 "$LOGS/axrt-build.log"; exit 1; }
    for f in lib/libaxrt-4.0.so lib/axrt.specs lib/axrt.ld include/proto/xadmaster.h; do
        [[ -f $SDK/$f ]] || { echo "build-all: missing $SDK/$f" >&2; exit 1; }
    done
    [[ -f $BUILD/bin/runtimelinux-x86_64/AROS/Libs/xadmaster.library ]]
    # Record of the sources fetched by the AxRT %fetch rules and of the toolchain.
    (cd "$WORK/portssources" && find . -type f ! -name '.*' -exec sha256sum {} + | sort -k2) \
        > "$LOGS/portssources.sha256"
    {
        echo "AXRT_SOURCE=$axrt_source"
        echo "AXRT_COMMIT=$axrt_commit"
        echo "CONTRIB_SHA=$CONTRIB_SHA"
        gcc --version | head -n 1
        ld --version | head -n 1
        grep -E '^(PRETTY_NAME)=' /etc/os-release
    } > "$LOGS/versions.txt"
}

if runtime_kept; then
    step "AxRuntime: the build in $WORK comes from these sources, kept"
    # prepare-run.sh and make-deb.sh read files of the sources (a restored
    # build, e.g. from a CI cache, may come without them)
    [[ -f AROS/arch/all-runtimelinux/boot/deb/libaxrt/buildusersys.sh ]] || copy_sources
else
    build_runtime
fi

step "DOpus5 x86_64-axrt (log: $LOGS/dopus-build.log)"
(
    cd "$DOPUS_DIR/source" &&
    make x86_64-axrt cleanall AXRT_SDK="$SDK" &&
    make x86_64-axrt all AXRT_SDK="$SDK" -j "$JOBS"
) > "$LOGS/dopus-build.log" 2>&1 || { tail -n 40 "$LOGS/dopus-build.log"; exit 1; }

step "unresolved symbols (report: $LOGS/unresolved-symbols.txt)"
symbols_status=0
"$DOPUS_DIR/axrt/check-symbols.sh" "$DOPUS_DIR/source/bin.x86_64-axrt" "$SDK" \
    "$LOGS/unresolved-symbols.txt" || symbols_status=$?

tests_status=0
if [[ $run_tests == yes ]]; then
    step "tests (log: $LOGS/tests.log)"
    test_args=()
    if [[ -n ${DOPUS_GUI_TESTS:-} ]]; then
        test_args=(--only gui --gui-tests "$DOPUS_GUI_TESTS")
    fi
    "$DOPUS_DIR/axrt/run-tests.sh" --axrt-work "$WORK" "${test_args[@]}" > "$LOGS/tests.log" 2>&1 || tests_status=$?
    sed -n '/^== summary/,$p' "$LOGS/tests.log"
fi

step "done"
echo "AxRT SDK:   $SDK"
echo "DOpus bin:  $DOPUS_DIR/source/bin.x86_64-axrt"
ls -l "$DOPUS_DIR/source/bin.x86_64-axrt" | grep -v '\.map$'
if [[ $symbols_status -eq 0 ]]; then
    echo "unresolved symbols: none"
else
    echo "unresolved symbols: see $LOGS/unresolved-symbols.txt"
fi
if [[ $run_tests == yes ]]; then
    echo "tests: $([[ $tests_status -eq 0 ]] && echo PASS || echo "FAIL, see $LOGS/tests.log")"
fi
[[ $symbols_status -eq 0 ]] || exit "$symbols_status"
exit "$tests_status"
