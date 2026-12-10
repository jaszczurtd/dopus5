#!/usr/bin/env bash
# bootstrap.sh [--yes] [--deps-only] [--work <dir>] [--out <dir>]
#              [--clean-runtime] [--ports-sources <dir>]
#
# Linux Opus from this checkout in one go, on x86_64 Ubuntu 24.04 or Linux
# Mint 22 (other Debian and Ubuntu releases may lack some package names):
#
# 1. the build packages of axrt/build-all.sh (compilers, the X11 and GTK
#    development files, the build tools) that are not installed yet, with
#    apt-get through sudo after a question;
# 2. the AxRuntime sources, the submodule third_party/AxRuntime;
# 3. AxRuntime, DOpus5 and the Debian package: axrt/make-deb.sh;
# 4. the portable .tar.gz from the same build: axrt/prepare-run.sh.
#
#   --yes            install the missing packages without the question
#   --deps-only      stop after step 1
#   --work           build directory (default $WORK or ~/axrt-work)
#   --out            directory of the packages (default <work>/packages)
#   --clean-runtime  build AxRuntime again even when the build in <work>
#                    comes from the same sources
#   --ports-sources  as in axrt/build-all.sh
#
# sudo runs only apt-get update and apt-get install of the missing build
# packages; everything else runs as the user. The script does not call sudo
# when no package is missing, and as root it calls apt-get directly. apt may
# not remove anything (--no-remove): a package that conflicts with one of
# them, such as a cross compiler with gcc-multilib, stops the script.
#
# The packages in <out>, each with a .sha256 file; they replace those of
# earlier runs:
#   linux-opus_<version>-1_amd64.deb  sudo apt install <out>/<that file>
#   linux-opus-<version>.tar.gz       unpack it, start LinuxOpus/run-dopus
# The version is that of make-deb.sh. Logs: <work>/logs.
set -euo pipefail
export LC_ALL=C.UTF-8
umask 022

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
work=${WORK:-$HOME/axrt-work}
out=
yes=no
deps_only=no
clean_runtime=no
ports_sources=()

say() { printf 'bootstrap: %s\n' "$*"; }
die() {
    printf 'bootstrap: %s\n' "$*" >&2
    exit 1
}
usage() { sed -n '2,/^set -euo/{/^set -euo/d;s/^# \{0,1\}//;p}' "$0"; }
usage_error() {
    printf 'bootstrap: %s (see bootstrap.sh --help)\n' "$*" >&2
    exit 2
}

while [[ $# -gt 0 ]]; do
    case $1 in
    --yes) yes=yes; shift ;;
    --deps-only) deps_only=yes; shift ;;
    --clean-runtime) clean_runtime=yes; shift ;;
    --work | --out | --ports-sources)
        [[ $# -ge 2 ]] || usage_error "$1 needs a value"
        case $1 in
        --work) work=$2 ;;
        --out) out=$2 ;;
        --ports-sources) ports_sources=("$1" "$2") ;;
        esac
        shift 2
        ;;
    -h | --help) usage; exit 0 ;;
    *) usage_error "unknown argument $1" ;;
    esac
done
work=$(realpath -m "$work")
out=$(realpath -m "${out:-$work/packages}")
# --clean-runtime of make-deb.sh resets the arguments it passes on, so it
# goes first
deb_args=()
if [[ $clean_runtime == yes ]]; then
    deb_args+=(--clean-runtime)
fi
deb_args+=("${ports_sources[@]}")

# The system: x86_64, and apt for the packages
[[ $(uname -s) == Linux && $(uname -m) == x86_64 ]] ||
    die "Linux Opus builds on x86_64 Linux only, this is $(uname -s) $(uname -m)"
# A subshell, so the variables of os-release (VERSION among them, which
# make-deb.sh reads) stay out of this script
mapfile -t os < <(
    . /etc/os-release 2> /dev/null || true
    printf '%s\n' "${ID:-}" "${ID_LIKE:-}" "${VERSION_ID:-}" "${UBUNTU_CODENAME:-}" \
        "${PRETTY_NAME:-unknown system}"
)
mapfile -t deps < <("$repo/axrt/build-all.sh" --print-deps)
[[ ${#deps[@]} -gt 0 ]] || die "axrt/build-all.sh --print-deps named no package"
if [[ " ${os[0]} ${os[1]} " != *' debian '* && " ${os[0]} ${os[1]} " != *' ubuntu '* ]] ||
    ! command -v apt-get > /dev/null || ! command -v dpkg-query > /dev/null; then
    say "${os[4]} has no apt and dpkg, which the build needs: build-all.sh checks its"
    say "packages with dpkg, and the package is a .deb. The packages, as Ubuntu 24.04 names them:"
    fold -s -w 76 <<< "${deps[*]}" | sed 's/^/  /'
    die "use Ubuntu 24.04, Linux Mint 22 or another Debian-based system"
fi
if [[ ${os[3]} != noble ]]; then
    say "warning: ${os[4]} is not Ubuntu 24.04 (noble) or Linux Mint 22, whose package names the list uses"
fi

# The AxRuntime sources, or a git checkout to fetch them from
axrt_present() { [[ -f $repo/third_party/AxRuntime/configure ]]; }
if [[ $deps_only == no ]] && ! axrt_present && [[ ! -e $repo/.git ]]; then
    die "no AxRuntime sources in third_party/AxRuntime and no git checkout to fetch them: clone the repository with git, or put the sources of the AxRuntime fork there"
fi

# 1. The build packages
installed() { [[ $(dpkg-query -W -f '${Status}\n' "$1" 2> /dev/null) == *' ok installed'* ]]; }
missing_packages() {
    missing=()
    local package
    for package in "${deps[@]}"; do
        installed "$package" || missing+=("$package")
    done
}
missing_packages
if [[ ${#missing[@]} -eq 0 ]]; then
    say "the ${#deps[@]} build packages are installed, sudo is not needed"
else
    say "${#missing[@]} of the ${#deps[@]} build packages are missing:"
    fold -s -w 76 <<< "${missing[*]}" | sed 's/^/  /'
    if [[ $(id -u) == 0 ]]; then
        as_root=()
        say "running as root: apt-get installs them without sudo"
    else
        command -v sudo > /dev/null ||
            die "sudo is missing: install the packages above as root, then run bootstrap.sh again"
        as_root=(sudo -p "[sudo] password for %u (bootstrap.sh installs build packages with apt-get): ")
        say "sudo is needed only to install them: apt-get update, then apt-get install."
        say "The builds of AxRuntime and DOpus5 and the packages run as $(id -un), without sudo."
    fi
    if [[ $yes == no ]]; then
        [[ -t 0 ]] ||
            die "no terminal for the question: run bootstrap.sh --yes to install without it, or install the packages yourself"
        read -r -p "Install them with apt-get now? [y/N] " answer || answer=
        [[ $answer == [yY]* ]] ||
            die "nothing installed; install the packages above and run bootstrap.sh again"
    fi
    "${as_root[@]}" apt-get update || die "apt-get update failed"
    "${as_root[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-remove "${missing[@]}" ||
        die "apt-get install failed (it removes nothing: a package that conflicts with these, such as a cross compiler with gcc-multilib, has to go first)"
    missing_packages
    [[ ${#missing[@]} -eq 0 ]] || die "still missing after apt-get: ${missing[*]}"
    say "build packages installed"
fi
[[ $deps_only == no ]] || exit 0

# 2. The AxRuntime sources
if ! axrt_present; then
    say "AxRuntime sources: git submodule update --init --depth 1 third_party/AxRuntime"
    git -C "$repo" submodule update --init --depth 1 third_party/AxRuntime ||
        die "could not fetch the submodule third_party/AxRuntime: git needs read access to the AxRuntime repository next to the origin of this one"
    axrt_present || die "no AxRuntime sources in third_party/AxRuntime"
fi

# 3. AxRuntime, DOpus5 and the Debian package
mkdir -p "$work/logs" "$out"
log=$work/logs/bootstrap-make-deb.log
say "AxRuntime, DOpus5 and the Debian package (axrt/make-deb.sh, work directory $work)."
say "A first AxRuntime build takes a while; its progress is in $work/logs/axrt-build.log."
"$repo/axrt/make-deb.sh" --work "$work" --out "$out" "${deb_args[@]}" 2>&1 | tee "$log" ||
    die "axrt/make-deb.sh failed (output above, also in $log)"
deb=$(sed -n 's/^make-deb: PASS //p' "$log" | tail -n 1)
[[ -f $deb && -f $deb.sha256 && $deb == "$out"/linux-opus_*_amd64.deb ]] ||
    die "axrt/make-deb.sh named no package in $out (log $log)"

# 4. The portable package: the run directory LinuxOpus of the same build
deb_name=${deb##*/}
version=${deb_name#linux-opus_}
version=${version%_amd64.deb}
tarball=linux-opus-${version%-*}.tar.gz
# the new package replaces those of earlier runs, as make-deb.sh does; they
# go first, so a failure leaves none from another build next to the .deb
rm -f -- "$out"/linux-opus-*.tar.gz "$out"/linux-opus-*.tar.gz.sha256
stage=$(mktemp -d "$out/.tarball.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
say "portable package $tarball (axrt/prepare-run.sh)"
"$repo/axrt/prepare-run.sh" "$work" "$stage/LinuxOpus" > "$work/logs/bootstrap-prepare-run.log" 2>&1 ||
    { tail -n 20 "$work/logs/bootstrap-prepare-run.log" >&2; die "axrt/prepare-run.sh failed (log $work/logs/bootstrap-prepare-run.log)"; }
# the autostart entry names the directory of the build; run-dopus writes it
# for the unpacked directory on its first start
rm -f -- "$stage/LinuxOpus/dopus5-axrt.desktop"
tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "$stage/$tarball" LinuxOpus
mv -f -- "$stage/$tarball" "$out/$tarball"
(cd "$out" && sha256sum -- "$tarball" > "$tarball.sha256")

say "done"
echo "  Debian package: $deb"
echo "                  install: sudo apt install $deb"
echo "  portable:       $out/$tarball"
echo "                  unpack it and start LinuxOpus/run-dopus"
