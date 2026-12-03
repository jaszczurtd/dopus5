#!/usr/bin/env bash
# Clean build of AxRuntime and DOpus5 (x86_64-axrt) from pinned sources.
#
#   build-all.sh [--install-deps | --install-missing] [--reuse-runtime]
#                [--axrt-archive <file>] [--axrt-patch <file>]
#                [--ports-sources <dir>] [--test]
#
# Steps: build dependencies (optional apt install), AxRuntime at AXRT_SHA,
# xadmaster library from AROS-Contrib at CONTRIB_SHA, DOpus5 from the
# repository that contains this script, report of unresolved symbols; with
# --test also the tests of run-tests.sh (in Xvfb), whose packages then join
# the dependencies.
#
# --install-deps installs all dependencies with apt, --install-missing only
# those not installed (no apt call when none is missing). --reuse-runtime
# keeps the AxRuntime build in WORK when it comes from AXRT_SHA, CONTRIB_SHA
# and the same patches (its logs record them); DOpus5 is built clean anyway.
#
# Environment:
#   WORK      work directory for AxRT sources and build (default ~/axrt-work);
#             the AxRT build tree in it is deleted and rebuilt
#   JOBS      parallel make jobs (default: nproc)
#
# The alt-runtime branch of deadwood2/AROS is rebased from time to time, so
# AXRT_SHA can disappear from GitHub. --axrt-archive takes a tar(.gz) made by
# `git archive AXRT_SHA` instead; the commit id stored in it must match.
#
# The %fetch rules of the AxRT build download the sources of its ports into
# $WORK/portssources once. Seed zlib from the AROS source cache so the AROS
# patch applies even if Chromium changes its moving lkgr branch.
# --ports-sources fills $WORK/portssources from a directory with the files of
# a build that worked (its logs/portssources.sha256 lists them) before the
# build; files already there stay.
set -euo pipefail
export LC_ALL=C.UTF-8

AXRT_REPO=https://github.com/deadwood2/AROS.git
AXRT_SHA=02753ed87d22c5431a4c4e3bd12a9c7e62195449
CONTRIB_REPO=https://github.com/aros-development-team/contrib.git
CONTRIB_SHA=a164e1ce270da2e4fda9480d61f7e73f7a11efb6
ZLIB_CACHE=https://raw.githubusercontent.com/aros-development-team/external-sources/d4b2569b8374ce07aec4498dcf279b79e395225c/zlib.tar.gz
ZLIB_SHA256=9298ad1c8498a60cd10f97b5724955fcac4f0343ecdc1ec80ceecfe43cd92cc5

# Ubuntu 24.04 / Linux Mint 22 package names: the AxRT INSTALL.md list,
# what the AxRT fetch script unpacks and patches with (a plain Ubuntu lacks
# unzip), rsync and patchelf for working with the results, dpkg-dev for
# make-deb.sh.
DEPS=(git gcc g++ make gawk bison flex bzip2 netpbm autoconf automake
      libx11-dev libxext-dev libc6-dev liblzo2-dev libxxf86vm-dev libpng-dev
      gcc-multilib libsdl1.2-dev byacc python3-mako libxcursor-dev cmake
      genisoimage dh-make yasm curl nasm xorriso mtools libjpeg-dev
      libxinerama-dev unzip patch xz-utils rsync patchelf libarchive-dev libarchive-tools
      valgrind ca-certificates libgtk-3-dev pkg-config dpkg-dev)
# run-tests.sh: X server, input and screenshots, pgrep, the MIME database,
# SVG icons drawn by the dialog helper (gui-themeicons.sh)
TEST_DEPS=(xvfb xdotool x11-apps x11-utils procps shared-mime-info librsvg2-common)

DOPUS_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$HOME/axrt-work}
JOBS=${JOBS:-$(nproc)}
install_deps=no
install_missing=no
reuse_runtime=no
axrt_archive=
axrt_patch=$DOPUS_DIR/axrt/patches/axruntime.diff
chooser_patch=$DOPUS_DIR/axrt/patches/file-chooser.diff
ports_sources=
run_tests=no

while [[ $# -gt 0 ]]; do
    case $1 in
    --install-deps) install_deps=yes; shift ;;
    --install-missing) install_missing=yes; shift ;;
    --reuse-runtime) reuse_runtime=yes; shift ;;
    --axrt-archive) axrt_archive=$(realpath "$2"); shift 2 ;;
    --axrt-patch) axrt_patch=$(realpath "$2"); shift 2 ;;
    --ports-sources) ports_sources=$(realpath "$2"); shift 2 ;;
    --test) run_tests=yes; shift ;;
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

step "dependencies"
if [[ $install_deps == yes ]]; then
    $SUDO apt-get update
    $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y "${DEPS[@]}"
fi
missing_packages() {
    missing=()
    for p in "${DEPS[@]}"; do
        dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
    done
}
missing_packages
if [[ ${#missing[@]} -gt 0 && $install_missing == yes ]]; then
    $SUDO apt-get update
    $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y "${missing[@]}"
    missing_packages
fi
if [[ ${#missing[@]} -gt 0 ]]; then
    echo "build-all: missing packages: ${missing[*]} (use --install-deps or --install-missing)" >&2
    exit 1
fi

mkdir -p "$WORK" "$LOGS"
cd "$WORK"

# runtime_kept: the AxRuntime build in WORK comes from the pinned sources and
# the current patches
recorded() { awk -v name="$1" '$2 == name { print $1 }' "$LOGS/axrt-patch.sha256" 2>/dev/null; }
runtime_kept() {
    [[ $reuse_runtime == yes && -f $LOGS/versions.txt ]] &&
        grep -qx "AXRT_SHA=$AXRT_SHA" "$LOGS/versions.txt" &&
        grep -qx "CONTRIB_SHA=$CONTRIB_SHA" "$LOGS/versions.txt" &&
        [[ $(sha256sum < "$axrt_patch" | cut -d' ' -f1) == "$(recorded axrt.patch)" ]] &&
        [[ $(sha256sum < "$chooser_patch" | cut -d' ' -f1) == "$(recorded file-chooser.patch)" ]] || return 1
    for f in lib/libaxrt-4.0.so lib/axrt.specs lib/axrt.ld include/proto/xadmaster.h; do
        [[ -f $SDK/$f ]] || return 1
    done
    [[ -f $BUILD/bin/runtimelinux-x86_64/AROS/Libs/xadmaster.library ]]
}

build_runtime() {
    step "AxRuntime sources $AXRT_SHA"
    if [[ -n $axrt_archive ]]; then
        id=$( (gzip -dc "$axrt_archive" 2>/dev/null || cat "$axrt_archive") | git get-tar-commit-id || true)
        if [[ $id != "$AXRT_SHA" ]]; then
            echo "build-all: $axrt_archive holds commit '${id:-none}', expected $AXRT_SHA" >&2
            exit 1
        fi
        rm -rf AROS
        mkdir AROS
        tar -xf "$axrt_archive" -C AROS
    else
        fetch_commit AROS "$AXRT_REPO" "$AXRT_SHA"
    fi

    step "apply AxRuntime changes"
    git -C AROS apply --check "$axrt_patch"
    git -C AROS apply "$axrt_patch"
    if ! git -C AROS apply --reverse --check "$chooser_patch" 2>/dev/null; then
        git -C AROS apply --check "$chooser_patch"
        git -C AROS apply "$chooser_patch"
    fi
    cp "$axrt_patch" "$LOGS/axrt.patch"
    cp "$chooser_patch" "$LOGS/file-chooser.patch"
    (cd "$LOGS" && sha256sum axrt.patch file-chooser.patch > axrt-patch.sha256)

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
    if [[ ! -f $WORK/portssources/zlib.tar.gz ]]; then
        (
            cd "$WORK/portssources"
            archive=$(mktemp zlib.XXXXXX)
            trap 'rm -f -- "$archive"' EXIT
            curl -fLsS --retry 2 -o "$archive" "$ZLIB_CACHE"
            printf '%s  %s\n' "$ZLIB_SHA256" "$archive" | sha256sum -c -
            mv -- "$archive" zlib.tar.gz
        )
    fi
    # errexit does not apply inside a subshell that is the left side of ||, so the
    # steps are chained with &&.
    # Workaround: the AxRT rule that copies axrt.ld into Development/lib does not
    # create that directory (the axrt.specs rule next to it does, see
    # arch/all-runtime/axrt/mmakefile.src); with parallel make the copy can run
    # first and fail. Creating the directory up front removes the race. The local
    # bundled runtime patch fixes the rule itself. Keep this for custom patches.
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
        echo "AXRT_SHA=$AXRT_SHA"
        echo "CONTRIB_SHA=$CONTRIB_SHA"
        echo "axrt sources: ${axrt_archive:-$AXRT_REPO}"
        gcc --version | head -n 1
        ld --version | head -n 1
        grep -E '^(PRETTY_NAME)=' /etc/os-release
    } > "$LOGS/versions.txt"
}

if runtime_kept; then
    step "AxRuntime: the build in $WORK comes from the pinned sources and these patches, kept"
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
    "$DOPUS_DIR/axrt/run-tests.sh" --axrt-work "$WORK" > "$LOGS/tests.log" 2>&1 || tests_status=$?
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
