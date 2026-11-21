#!/usr/bin/env bash
# Clean build of AxRuntime and DOpus5 (x86_64-axrt) from pinned sources.
#
#   build-all.sh [--install-deps] [--axrt-archive <file>] [--axrt-patch <file>]
#
# Steps: build dependencies (optional apt install), AxRuntime at AXRT_SHA,
# xadmaster library from AROS-Contrib at CONTRIB_SHA, DOpus5 from the
# repository that contains this script, report of unresolved symbols.
#
# Environment:
#   WORK      work directory for AxRT sources and build (default ~/axrt-work);
#             the AxRT build tree in it is deleted and rebuilt
#   JOBS      parallel make jobs (default: nproc)
#
# The alt-runtime branch of deadwood2/AROS is rebased from time to time, so
# AXRT_SHA can disappear from GitHub. --axrt-archive takes a tar(.gz) made by
# `git archive AXRT_SHA` instead; the commit id stored in it must match.
set -euo pipefail
export LC_ALL=C.UTF-8

AXRT_REPO=https://github.com/deadwood2/AROS.git
AXRT_SHA=02753ed87d22c5431a4c4e3bd12a9c7e62195449
CONTRIB_REPO=https://github.com/aros-development-team/contrib.git
CONTRIB_SHA=a164e1ce270da2e4fda9480d61f7e73f7a11efb6

# Ubuntu 24.04 / Linux Mint 22 package names: the AxRT INSTALL.md list plus
# rsync and patchelf for working with the results.
DEPS=(git gcc g++ make gawk bison flex bzip2 netpbm autoconf automake
      libx11-dev libxext-dev libc6-dev liblzo2-dev libxxf86vm-dev libpng-dev
      gcc-multilib libsdl1.2-dev byacc python3-mako libxcursor-dev cmake
      genisoimage dh-make yasm curl nasm xorriso mtools libjpeg-dev
      libxinerama-dev rsync patchelf libarchive-tools valgrind)

DOPUS_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$HOME/axrt-work}
JOBS=${JOBS:-$(nproc)}
install_deps=no
axrt_archive=
axrt_patch=

while [[ $# -gt 0 ]]; do
    case $1 in
    --install-deps) install_deps=yes; shift ;;
    --axrt-archive) axrt_archive=$(realpath "$2"); shift 2 ;;
    --axrt-patch) axrt_patch=$(realpath "$2"); shift 2 ;;
    *) echo "build-all: unknown argument $1" >&2; exit 2 ;;
    esac
done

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

step "dependencies"
if [[ $install_deps == yes ]]; then
    sudo apt-get update
    sudo DEBIAN_FRONTEND=noninteractive apt-get install -y "${DEPS[@]}"
fi
missing=()
for p in "${DEPS[@]}"; do
    dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
done
if [[ ${#missing[@]} -gt 0 ]]; then
    echo "build-all: missing packages: ${missing[*]} (use --install-deps)" >&2
    exit 1
fi

mkdir -p "$WORK" "$LOGS"
cd "$WORK"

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

if [[ -n $axrt_patch ]]; then
    step "apply local AxRuntime changes"
    git -C AROS apply --check "$axrt_patch"
    git -C AROS apply "$axrt_patch"
    cp "$axrt_patch" "$LOGS/axrt.patch"
    sha256sum "$LOGS/axrt.patch" > "$LOGS/axrt-patch.sha256"
else
    rm -f "$LOGS/axrt.patch" "$LOGS/axrt-patch.sha256"
fi

step "AROS-Contrib xad sources $CONTRIB_SHA"
fetch_commit AROS/contrib "$CONTRIB_REPO" "$CONTRIB_SHA" workbench/libs/xad

step "AxRuntime configure and build (log: $LOGS/axrt-build.log)"
rm -rf "$BUILD"
mkdir -p "$BUILD" "$WORK/portssources"
# errexit does not apply inside a subshell that is the left side of ||, so the
# steps are chained with &&.
# Workaround: the AxRT rule that copies axrt.ld into Development/lib does not
# create that directory (the axrt.specs rule next to it does, see
# arch/all-runtime/axrt/mmakefile.src); with parallel make the copy can run
# first and fail. Creating the directory up front removes the race. The local
# AxRuntime changes (--axrt-patch) fix the rule itself; the step stays for
# builds of the pinned commit without a patch.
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

step "done"
echo "AxRT SDK:   $SDK"
echo "DOpus bin:  $DOPUS_DIR/source/bin.x86_64-axrt"
ls -l "$DOPUS_DIR/source/bin.x86_64-axrt" | grep -v '\.map$'
if [[ $symbols_status -eq 0 ]]; then
    echo "unresolved symbols: none"
else
    echo "unresolved symbols: see $LOGS/unresolved-symbols.txt"
fi
exit "$symbols_status"
