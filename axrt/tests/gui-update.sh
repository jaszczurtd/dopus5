#!/usr/bin/env bash
# The check for a new version (source/Library/linux_dialog_update.c, the
# helper of the tray icon): update-fake (update-fake.c) plays GitHub's list
# of releases on 127.0.0.1 (DOPUS_UPDATE_URL) and the bubbles of the
# desktop on the bus of the run. A minute after the start (DOPUS_UPDATE_DELAY
# here) DOpus asks for the list once, as Linux-Opus/<version of
# axrt/version>; a release of Linux Opus newer than that, not a draft, a
# prerelease or another tag, gets one bubble with the picture of DOpus,
# which closes after 30 s; a click on it opens the page of the release with
# xdg-open. DOpus5:System/update-check keeps the list's ETag (a restart gets
# 304 and no second bubble for the same release) and the time of the check:
# a start less than an hour after it waits for that hour. Check GitHub for
# new versions (Environment, Startup) off stops the check, on again starts
# it. Standalone: it starts DOpus itself.
# gui-update.sh <run directory>
set -uo pipefail
tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
bundle=$1
export LC_ALL=C.UTF-8
DOPUS_PID=0
. "$tests/lib.sh"
: "${UPDATE_FAKE:?UPDATE_FAKE is not set}"

U=$TEST_WORK/update
STATE=$bundle/DOpus5/System/update-check
OPENED=$TEST_WORK/xdg-open.log
VERSION=$(sed -n 's/^LINUX_OPUS_VERSION=//p' "$tests/../version")
PAGE=https://github.com/jaszczurtd/dopus5/releases/tag/linux-opus-v
rm -rf "$U" "$STATE"
mkdir -p "$U"

# releases <version>: the list with that release of Linux Opus as the
# newest, and a draft, a prerelease and a tag of another release newer than
# it, and an older release after it
releases() {
    cat > "$U/releases.json" << EOF
[{"tag_name":"linux-opus-v101.0","name":"Linux Opus 101.0","draft":false,"prerelease":true,"html_url":"${PAGE}101.0"},
 {"tag_name":"linux-opus-v100.0","name":"Linux Opus 100.0","draft":true,"prerelease":false,"html_url":"${PAGE}100.0"},
 {"tag_name":"v300.0","name":"Another","draft":false,"prerelease":false,"html_url":"${PAGE}300.0"},
 {"tag_name":"linux-opus-v$1","name":"Linux Opus $1","draft":false,"prerelease":false,"html_url":"${PAGE}$1",
  "body":"The changes.","assets":[{"name":"linux-opus_$1-1_amd64.deb"}]},
 {"tag_name":"linux-opus-v0.1","name":"Linux Opus 0.1","draft":false,"prerelease":false,"html_url":"${PAGE}0.1"}]
EOF
}

fake=
stop() {
    if [[ $DOPUS_PID != 0 ]]; then
        kill -TERM "$DOPUS_PID" 2> /dev/null
        wait_until "$(scaled 30)" eval '! running "$DOPUS_PID"' || kill -KILL "$DOPUS_PID" 2> /dev/null
        wait "$DOPUS_PID" 2> /dev/null
        DOPUS_PID=0
    fi
}
trap 'stop; [[ -n $fake ]] && kill "$fake" 2> /dev/null; rm -f "$STATE"' EXIT

releases 99.1
"$UPDATE_FAKE" "$U/fake.log" "$U/releases.json" > "$U/fake.out" 2>&1 &
fake=$!
fake_ready() { grep -qx ready "$U/fake.out"; }
if ! wait_until "$(scaled 10)" fake_ready; then
    step "update-fake owns the bubbles of the bus" 1 "($(tr '\n' '|' < "$U/fake.out"))"
    exit 1
fi
URL=http://127.0.0.1:$(sed -n 's/^port //p' "$U/fake.out")/repos/jaszczurtd/dopus5/releases

# start <name> <delay s>: DOpus with the check against update-fake
start() {
    DOPUS_UPDATE_URL=$URL DOPUS_UPDATE_DELAY=$2 "$bundle/run-dopus" > "$U/dopus-$1.log" 2>&1 < /dev/null &
    DOPUS_PID=$!
    started=$(date +%s)
    if ! wait_until "$(scaled 60)" lister_window left; then
        step "DOpus starts ($1)" 1
        bash "$tests/hang-dump.sh" "$DOPUS_PID" "$U/dopus-$1-hang.txt"
        exit 1
    fi
    pause 2
}
# count <word>: lines of the log of update-fake with that word after the time
count() { awk -v w="$1" '$2 == w' "$U/fake.log" | wc -l; }
more() { [[ $(count "$1") -gt $2 ]]; }
last() { awk -v w="$1" '$2 == w' "$U/fake.log" | tail -n 1; }
# The fake logs Notify before replying. Only the reply gives Opus the
# bubble ID for clicks and lets it persist the notified release.
notified() { wait_until "$(scaled 10)" grep -Fxq "notified $1" "$STATE"; }
# old_check: the state as after a check two hours ago
old_check() { sed -i "s/^checked .*/checked $(($(date +%s) - 7200))/" "$STATE"; }

# 1. The first check and its bubble
start first 1
r=1
wait_until "$(scaled 20)" more GET 0 && r=0
get=$(last GET)
[[ $get == *" agent=Linux-Opus/$VERSION accept=application/vnd.github+json if-none-match=-" ]] || r=1
step "a moment after the start DOpus asks for GitHub's list of releases as Linux-Opus/$VERSION" $r "($get)"

r=1
wait_until "$(scaled 10)" more Notify 0 && r=0
bubble=$(last Notify)
[[ $bubble == *" app=Linux Opus replaces=0 "*" summary=Linux Opus 99.1 is available body=You have $VERSION. "* &&
    $bubble == *" actions=default|Open release page|open|Open release page image="[1-9]*x[1-9]*x4" expire=30000 "* ]] || r=1
step "the newest release of Linux Opus gets a bubble with the picture of DOpus (not a draft, prerelease or other tag)" $r \
    "($bubble)"
id=${bubble##* id=}

r=1
notified 99.1 && grep -Fxq "latest 99.1 ${PAGE}99.1" "$STATE" && grep -q '^etag "' "$STATE" &&
    grep -q '^checked [0-9]' "$STATE" && r=0
step "DOpus5:System/update-check keeps the release, its bubble, the ETag of the list and the time" $r \
    "($(tr '\n' '|' < "$STATE" 2> /dev/null))"

closed() { grep -q " Close $id\$" "$U/fake.log"; }
r=1
wait_until "$(scaled 45)" closed && r=0
shown=$(awk -v id="$id" '$2 == "Notify" && $NF == "id=" id { print $1 }' "$U/fake.log")
gone=$(awk -v id="$id" '$2 == "Close" && $3 == id { print $1 }' "$U/fake.log")
awk -v a="$shown" -v b="$gone" 'BEGIN { exit !(b - a >= 29 && b - a <= 36) }' || r=1
step "the bubble closes after 30 seconds" $r "(shown at $shown s, closed at $gone s)"
r=1
[[ $(count GET) == 1 && $(count Notify) == 1 ]] && r=0
step "one request and one bubble while DOpus runs" $r "($(count GET) requests, $(count Notify) bubbles)"
stop

# 2. A restart less than an hour later waits; an hour later the same list
# comes as 304 and the release gets no second bubble
start soon 1
pause 4
r=1
[[ $(count GET) == 1 ]] && r=0
step "a start less than an hour after the last check does not ask GitHub" $r "($(count GET) requests)"
stop
old_check
etag=$(sed -n 's/^etag //p' "$STATE")
start later 1
r=1
wait_until "$(scaled 20)" more GET 1 && wait_until "$(scaled 5)" more answer 1 && r=0
[[ $(last GET) == *" if-none-match=$etag" && $(last answer) == *" answer 304" ]] || r=1
pause 3
[[ $(count Notify) == 1 ]] || r=1
step "a restart an hour later asks with the ETag, gets 304 and shows no second bubble" $r \
    "($(last GET); $(last answer); $(count Notify) bubbles)"
stop

# 3. A newer release: its bubble, and a click on it opens its page
releases 99.2
old_check
rm -f "$OPENED"
start click 1
r=1
wait_until "$(scaled 20)" more Notify 1 && notified 99.2 && r=0
[[ $(last Notify) == *" summary=Linux Opus 99.2 is available "* ]] || r=1
step "a newer release gets its own bubble" $r "($(last Notify))"
opened() { grep -qF "|${PAGE}99.2" "$OPENED" 2> /dev/null; }
kill -USR1 "$fake"
r=1
wait_until "$(scaled 10)" opened && r=0
step "a click on the bubble opens the page of the release (xdg-open)" $r "($(cat "$OPENED" 2> /dev/null))"
stop

# 4. Check GitHub for new versions (Environment, the Startup page) off with
# Use before the check, then on again. The editor: Settings/Environment...
# in GTK, the Startup tab (End, Up, Up in the list of groups), Alt+N, Use
releases 99.3
old_check
delay=$(scaled 25)
start option "$delay"
gets=$(count GET)
r=1
gtk_env_keys End Up Up alt+n alt+u && r=0
switched=$(date +%s)
((switched - started < delay)) || r=1
left=$((started + delay + 5 - $(date +%s)))
((left > 0)) && sleep "$left"
[[ $(count GET) == "$gets" ]] || r=1
step "Check GitHub for new versions off: no request when the delay is over" $r \
    "(off after $((switched - started)) of $delay s, $(($(count GET) - gets)) requests)"
r=1
gtk_env_keys End Up Up alt+n alt+u && wait_until "$((delay + $(scaled 15)))" more Notify 2 && r=0
[[ $(last Notify) == *" summary=Linux Opus 99.3 is available "* ]] || r=1
step "on again: the check runs after the delay and shows the newest release" $r "($(last Notify))"
alive
step "DOpus still running" $?
stop
echo "gui-update: $([[ $fails == 0 ]] && echo PASS || echo FAIL) ($fails failed)"
exit $((fails > 0))
