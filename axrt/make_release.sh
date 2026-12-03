#!/bin/bash
# make_release.sh [major.revision | vmajor.revision]
# A release of the Linux Opus package: the new version and the date go into
# axrt/version in a commit "build(axrt): release Linux Opus <version>", which
# gets the annotated tag linux-opus-v<version>; the branch and the tag go to
# origin in one atomic push. The tag starts the workflow
# .github/workflows/linux-opus-deb.yml, which builds the package
# (axrt/make-deb.sh) and publishes it as a GitHub release. With no argument
# the revision goes up by one.
#
# The script stops before changing anything when the tree has changes of
# tracked files, another Git operation is under way, the tag exists, origin
# has commits the branch lacks, or origin of the submodule third_party/AxRuntime
# does not have the submodule commit (the workflow could not fetch it).
set -euo pipefail
export LC_ALL=C

die() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

usage() {
    printf 'Usage: %s [major.revision | vmajor.revision]\n' "$0"
    printf 'With no argument, increment the revision. Push the current branch and release tag to origin.\n'
}

if [[ ${1-} == --help || ${1-} == -h ]]; then
    usage
    exit 0
fi
if [[ $# -gt 1 ]]; then
    usage >&2
    exit 2
fi

version_pattern='^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'
version=${1-}
version=${version#v}
if [[ $# -eq 1 && ! $version =~ $version_pattern ]]; then
    die "Expected a version such as 0.6 or v0.6."
fi

cd "$(dirname "$0")/.."
# The common Git directory also serializes releases from linked worktrees.
lock=$(git rev-parse --git-common-dir)/make-release.lock
exec 9>"$lock"
flock -n 9 || die "Could not acquire the release lock."

branch_ref=$(git symbolic-ref -q HEAD) || die "Check out a branch before making a release."
base=$(git rev-parse --verify HEAD)
version_file=axrt/version
submodule=third_party/AxRuntime

check_worktree() {
    local state operation
    for operation in MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD rebase-merge rebase-apply sequencer; do
        [[ ! -e $(git rev-parse --git-path "$operation") ]] || die "Finish the in-progress Git operation first."
    done
    state=$(git status --porcelain --untracked-files=no --ignore-submodules=dirty)
    [[ -z $state ]] || die "Commit or stash tracked changes before making a release."
}
check_worktree

current=$(sed -n 's/^LINUX_OPUS_VERSION=\(.*\)$/\1/p' "$version_file")
current_date=$(sed -n 's/^LINUX_OPUS_DATE=\(.*\)$/\1/p' "$version_file")
[[ $current =~ $version_pattern && $current_date =~ ^[0-9]{2}\.[0-9]{2}\.[0-9]{4}$ ]] ||
    die "Expected one LINUX_OPUS_VERSION and one LINUX_OPUS_DATE in $version_file."

if [[ $# -eq 0 ]]; then
    revision=${current#*.}
    next_revision=$((revision + 1))
    [[ $((revision)) == "$revision" && $next_revision -gt 0 ]] || die "Revision is too large to increment."
    version=${current%.*}.$next_revision
fi
latest=$(printf '%s\n' "$current" "$version" | sort -V | tail -n 1)
[[ $version != "$current" && $version == "$latest" ]] || die "Version $version must be newer than $current."

tag=linux-opus-v$version
tag_ref=refs/tags/$tag
if git show-ref --verify --quiet "$tag_ref"; then
    die "Tag $tag already exists locally."
fi

# The workflow fetches the submodule commit from origin of the submodule
submodule_commit=$(git rev-parse "HEAD:$submodule") || die "No submodule $submodule in HEAD."
[[ -e $submodule/.git ]] || die "Initialize the submodule first: git submodule update --init --depth 1 $submodule"
# a shallow clone stays shallow; a full clone must not get a shallow boundary
depth=()
[[ $(git -C "$submodule" rev-parse --is-shallow-repository) == true ]] && depth=(--depth 1)
git -C "$submodule" fetch -q "${depth[@]}" origin "$submodule_commit" 2>/dev/null ||
    die "origin of $submodule does not have commit $submodule_commit. Push it first."

push_url=$(git remote get-url --push --all origin)
[[ $push_url != *$'\n'* ]] || die "origin must have a single push URL for an atomic release."
remote_refs=$(git ls-remote --refs -- "$push_url" "$branch_ref" "$tag_ref")
while read -r oid ref; do
    if [[ $ref == "$tag_ref" ]]; then
        die "Tag $tag already exists on origin."
    fi
    if [[ $ref == "$branch_ref" ]] && ! git merge-base --is-ancestor "$oid" "$base" 2>/dev/null; then
        die "Fetch and integrate origin/${branch_ref#refs/heads/} before making a release."
    fi
done <<< "$remote_refs"

check_worktree
[[ $(git symbolic-ref -q HEAD) == "$branch_ref" && $(git rev-parse HEAD) == "$base" ]] ||
    die "HEAD changed while checking origin. Run the script again."

release_date=$(date +%d.%m.%Y)
sed -i -e "s/^LINUX_OPUS_VERSION=.*$/LINUX_OPUS_VERSION=$version/" \
    -e "s/^LINUX_OPUS_DATE=.*$/LINUX_OPUS_DATE=$release_date/" "$version_file"
release_blob=$(git hash-object --no-filters "$version_file")
if ! git commit --only -m "build(axrt): release Linux Opus $version" -- "$version_file"; then
    if [[ $(git rev-parse HEAD) == "$base" && $(git hash-object --no-filters "$version_file") == "$release_blob" ]]; then
        git restore --source="$base" --worktree -- "$version_file"
    fi
    die "Could not commit release $version."
fi

commit=$(git rev-parse "$branch_ref")
[[ $(git rev-parse "$commit^") == "$base" && $(git rev-parse "$commit:$version_file") == "$release_blob" ]] ||
    die "Unexpected release commit. Check $commit before tagging it."
git tag -a "$tag" -m "Linux Opus $version" "$commit" || die "Could not tag release commit $commit."

push=(git push --atomic --no-follow-tags origin "$commit:$branch_ref" "$tag_ref:$tag_ref")
if ! "${push[@]}"; then
    printf 'Release commit and tag %s are local. To retry the push, run:\n' "$tag" >&2
    printf ' %q' "${push[@]}" >&2
    printf '\n' >&2
    exit 1
fi
