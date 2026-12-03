#!/usr/bin/env bash
# deb-chroot.sh <package> <new work directory> [<ubuntu-base tarball>]
# The package of make-deb.sh on a clean Ubuntu 24.04 (the base of Linux Mint
# 22), without root: an ubuntu-base chroot in a user namespace (unshare -r),
# where apt installs the package with its dependencies, with the answer
# yes to start at login given ahead: the menu entry goes into the system
# autostart directory. Then Linux Opus starts on Xvfb as that system's root,
# twice (with a new and with an existing run directory of the user), with
# the menu entry named for start at login (DOPUS_AUTOSTART_ENTRY), and quits
# on SIGTERM with status 0; dpkg --verify finds the installed files
# unchanged; lintian reports no errors. dpkg-reconfigure with the answer no
# takes the autostart entry away, a purge the package and its answer; a new
# installation asks the question on the terminal, and yes makes the entry
# again; removal takes the files and the entry away. Without a tarball the script
# downloads the newest ubuntu-base 24.04 and checks it against SHA256SUMS.
# Results: <work>/results (PASS/FAIL lines), logs in <work>/logs.
set -euo pipefail
export LC_ALL=C.UTF-8
if [[ $# != 2 && $# != 3 ]]; then
    echo "usage: $0 <package> <new work directory> [<ubuntu-base tarball>]" >&2
    exit 2
fi
deb=$(realpath -e "$1")
work=$(realpath -m "$2")
[[ ! -e $work ]] || { echo "work directory exists: $work" >&2; exit 1; }
for tool in unshare chroot gcc curl sha256sum; do
    command -v "$tool" > /dev/null || { echo "deb-chroot.sh needs $tool" >&2; exit 1; }
done
mkdir -p "$work/logs"
root=$work/root
logs=$work/logs

base=https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release
if [[ $# == 3 ]]; then
    tarball=$(realpath -e "$3")
else
    curl -fsSL "$base/SHA256SUMS" -o "$work/SHA256SUMS"
    file=$(sed -n 's/^[0-9a-f]\{64\} \*\{0,1\}\(ubuntu-base-24\.04[.0-9]*-base-amd64\.tar\.gz\)$/\1/p' "$work/SHA256SUMS" |
        sort -V | tail -n 1)
    [[ -n $file ]] || { echo "no ubuntu-base 24.04 amd64 in SHA256SUMS" >&2; exit 1; }
    curl -fsSL "$base/$file" -o "$work/$file"
    (cd "$work" && awk -v f="$file" '$2 == f || $2 == "*" f' SHA256SUMS | sha256sum -c - > /dev/null) ||
        { echo "$file does not match SHA256SUMS" >&2; exit 1; }
    tarball=$work/$file
fi
mkdir "$root"
unshare -r tar --no-same-owner -xzf "$tarball" -C "$root"

# In a namespace that maps only root, chown to other users fails (EINVAL);
# dpkg and apt stop on that, so a preloaded shim takes those failures for
# success. Built with the host's compiler: its glibc must not be newer than
# the chroot's (Ubuntu 24.04 and Mint 22 share 2.39)
cat > "$work/chown-shim.c" << 'EOF'
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

static int forgive(int result)
{
	if (result == -1 && (errno == EINVAL || errno == EPERM))
		return 0;
	return result;
}

int chown(const char *path, uid_t uid, gid_t gid)
{
	int (*real)(const char *, uid_t, gid_t) = (int (*)(const char *, uid_t, gid_t))dlsym(RTLD_NEXT, "chown");
	return forgive(real(path, uid, gid));
}

int lchown(const char *path, uid_t uid, gid_t gid)
{
	int (*real)(const char *, uid_t, gid_t) = (int (*)(const char *, uid_t, gid_t))dlsym(RTLD_NEXT, "lchown");
	return forgive(real(path, uid, gid));
}

int fchown(int fd, uid_t uid, gid_t gid)
{
	int (*real)(int, uid_t, gid_t) = (int (*)(int, uid_t, gid_t))dlsym(RTLD_NEXT, "fchown");
	return forgive(real(fd, uid, gid));
}

int fchownat(int dirfd, const char *path, uid_t uid, gid_t gid, int flags)
{
	int (*real)(int, const char *, uid_t, gid_t, int) =
		(int (*)(int, const char *, uid_t, gid_t, int))dlsym(RTLD_NEXT, "fchownat");
	return forgive(real(dirfd, path, uid, gid, flags));
}
EOF
gcc -O2 -shared -fPIC -o "$root/usr/local/lib/chown-shim.so" "$work/chown-shim.c" -ldl
echo /usr/local/lib/chown-shim.so > "$root/etc/ld.so.preload"
# apt drops to the user _apt for downloads, which the namespace does not have
echo 'APT::Sandbox::User "root";' > "$root/etc/apt/apt.conf.d/99sandbox"
cp -L /etc/resolv.conf "$root/etc/resolv.conf"
# the minimal image leaves documentation out of every package; a full system
# installs it, and dpkg --verify checks it
rm -f "$root/etc/dpkg/dpkg.cfg.d/excludes"
cp "$deb" "$root/tmp/"
package=/tmp/${deb##*/}

cat > "$root/tmp/inside.sh" << 'EOF'
#!/bin/bash
# runs in the chroot: <package>
set -uo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 HOME=/root
package=$1
logs=/tmp/logs
results=/tmp/results
mkdir -p "$logs"
: > "$results"
step() { # step <status> <name> [<detail>]
    printf '%s %s%s\n' "$([[ $1 == 0 ]] && echo PASS || echo FAIL)" "$2" "${3:+ $3}" >> "$results"
}
apt-get update > "$logs/apt-update.log" 2>&1
# start at login for every user, answered ahead
echo "linux-opus linux-opus/autostart boolean true" | debconf-set-selections
apt-get install -y "$package" > "$logs/apt-install.log" 2>&1
r=$?
installed=$(dpkg-query -W -f '${Status}' linux-opus 2> /dev/null)
[[ $installed == "install ok installed" ]] || r=1
step $r "apt installs the package with its dependencies" \
    "($(grep -c '^Setting up' "$logs/apt-install.log") packages set up)"
menu=/usr/share/applications/linux-opus.desktop
autostart=/etc/xdg/autostart/linux-opus.desktop
r=1; [[ -s $menu ]] && cmp -s "$menu" "$autostart" && r=0
step $r "the answer yes (given ahead): the menu entry in the system autostart directory"
apt-get install -y xvfb xdotool lintian > "$logs/apt-tools.log" 2>&1 || step 1 "test tools installed"
# the chown shim only for the package tools: Linux Opus runs without it
mv /etc/ld.so.preload /etc/ld.so.preload.off

start() { # start <log>: Linux Opus on the display until its button bank shows
    linux-opus > "$1" 2>&1 < /dev/null &
    pid=$!
    for _ in $(seq 300); do
        xdotool search --onlyvisible --name '^Vertical$' > /dev/null 2>&1 && return 0
        kill -0 "$pid" 2> /dev/null || return 1
        sleep 0.2
    done
    return 1
}
stop() { # stop: SIGTERM, then the exit status of DOpus
    kill -TERM "$pid"
    for _ in $(seq 150); do kill -0 "$pid" 2> /dev/null || break; sleep 0.2; done
    if kill -0 "$pid" 2> /dev/null; then kill -KILL "$pid"; wait "$pid"; return 124; fi
    wait "$pid"
}
Xvfb :7 -screen 0 1280x800x24 -nolisten tcp > "$logs/xvfb.log" 2>&1 &
xvfb=$!
export DISPLAY=:7
for _ in $(seq 50); do xdotool getdisplaygeometry > /dev/null 2>&1 && break; sleep 0.1; done
instance=$HOME/.local/share/dopus5
for round in first second; do
    r=1
    if start "$logs/dopus-$round.log"; then
        sleep 3
        named=$(tr '\0' '\n' < "/proc/$pid/environ" | sed -n 's/^DOPUS_AUTOSTART_ENTRY=//p')
        stop && r=0
    else
        kill -KILL "$pid" 2> /dev/null
    fi
    step $r "Linux Opus starts ($round run) and quits on SIGTERM with status 0"
done
r=1; [[ ${named:-} == "$menu" ]] && r=0
step $r "run-dopus names the menu entry for start at login" "(DOPUS_AUTOSTART_ENTRY=${named:-})"
r=1
[[ -f $instance/DOpus5/DirectoryOpus && ! -L $instance/DOpus5/DirectoryOpus &&
    -L $instance/AXRTSYS && -d $instance/USERSYS && ! -L $instance/USERSYS &&
    -d $instance/DOpus5/Modules && ! -L $instance/DOpus5/Modules && -d $instance/DOpus5/Filetypes ]] &&
    grep -q "PROGRAM DIR : ROOT:${instance#/}/DOpus5" "$logs/dopus-first.log" && r=0
step $r "the run directory of the user: copies of DOpus5 and USERSYS, a link to the runtime"
changed=$(dpkg --verify linux-opus 2>&1)
r=1; [[ -z $changed ]] && r=0
step $r "dpkg --verify: the installed files are unchanged" "${changed:+($(echo "$changed" | head -n 3 | tr '\n' ';'))}"
kill "$xvfb" 2> /dev/null

# Another version of the package (its marker names another version): the
# user's directory gets the program again and keeps the user's settings
marker=/usr/lib/linux-opus/installed
cp "$marker" /tmp/installed.saved
echo "linux-opus 0-upgrade-test" > "$marker"
echo changed >> "$instance/DOpus5/DirectoryOpus"
echo mine > "$instance/DOpus5/Filetypes/user-type"
DOPUS_INSTANCE_ONLY=1 linux-opus > "$logs/upgrade.log" 2>&1
r=1
cmp -s /usr/lib/linux-opus/DOpus5/DirectoryOpus "$instance/DOpus5/DirectoryOpus" &&
    [[ $(cat "$instance/DOpus5/Filetypes/user-type" 2> /dev/null) == mine ]] && r=0
step $r "another version of the package: the program copied again, the user's settings kept"
cp /tmp/installed.saved "$marker"

lintian --no-tag-display-limit --info --show-overrides "$package" > "$logs/lintian.txt" 2>&1
errors=$(grep -c '^E: ' "$logs/lintian.txt")
warnings=$(grep -c '^W: ' "$logs/lintian.txt")
overridden=$(grep -c '^O: ' "$logs/lintian.txt")
r=1; [[ $errors == 0 ]] && r=0
step $r "lintian: no errors" "($errors errors, $warnings warnings, $overridden overridden by the package)"

mv /etc/ld.so.preload.off /etc/ld.so.preload
echo "linux-opus linux-opus/autostart boolean false" | debconf-set-selections
dpkg-reconfigure -fnoninteractive linux-opus > "$logs/reconfigure.log" 2>&1
r=$?; [[ -e $autostart ]] && r=1
step $r "dpkg-reconfigure with the answer no takes the system autostart entry away"
dpkg --purge linux-opus > "$logs/purge.log" 2>&1
r=$?; [[ -e /usr/lib/linux-opus || -n $(debconf-show linux-opus 2> /dev/null) ]] && r=1
step $r "purge takes the package and its answer away"
# a new installation asks (priority high, what debconf shows by default),
# here on the terminal
printf 'yes\n' | DEBIAN_FRONTEND=readline dpkg -i "$package" > "$logs/dpkg-asked.log" 2>&1
r=$?
grep -qF "Start Linux Opus when a user logs in?" "$logs/dpkg-asked.log" && cmp -s "$menu" "$autostart" || r=1
step $r "a new installation asks about start at login; yes puts the entry into the system autostart directory"
apt-get remove -y linux-opus > "$logs/apt-remove.log" 2>&1
r=1; [[ ! -e /usr/lib/linux-opus && ! -e /usr/bin/linux-opus && ! -e $autostart ]] && r=0
step $r "removal takes the installed files and the system autostart entry away"
EOF
chmod +x "$root/tmp/inside.sh"

unshare -r -m -p -f --kill-child bash -c '
    root=$1
    mount --rbind /dev "$root/dev"
    mount --rbind /sys "$root/sys"
    mount -t proc proc "$root/proc"
    chroot "$root" /tmp/inside.sh "$2"
' bash "$root" "$package" > "$logs/inside.log" 2>&1 || true
cp -a "$root/tmp/logs/." "$logs/" 2> /dev/null || true
cp "$root/tmp/results" "$work/results" 2> /dev/null || echo "FAIL the chroot did not run (see $logs/inside.log)" > "$work/results"
cat "$work/results"
! grep -q '^FAIL' "$work/results"
