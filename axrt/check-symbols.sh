#!/usr/bin/env bash
# Reports undefined dynamic symbols of the AxRT DOpus5 build.
#
# axrt.specs links with --unresolved-symbols=ignore-in-shared-libs, so a
# successful link does not prove that every symbol exists. This script
# collects the strong undefined symbols (nm -D --undefined-only, type U) of
# every ELF file in the bin directory and removes the ones exported by
# libaxrt-4.0.so, its dependencies, and the libraries each ELF links to
# directly or transitively. Whatever remains has no provider at run time. Linux
# programs of the build (the GTK dialog, thumbnail and preview helpers)
# are checked against the libraries ldd finds for them instead.
#
#   check-symbols.sh <bin.x86_64-axrt> <AxRT Development dir> [report]
#
# Exit status: 0 when no unresolved symbol remains, 1 otherwise, 2 on errors.
set -euo pipefail

bin=${1:?usage: check-symbols.sh <bin dir> <AxRT Development dir> [report]}
sdk=${2:?usage: check-symbols.sh <bin dir> <AxRT Development dir> [report]}
report=${3:-/dev/stdout}
libaxrt=$sdk/lib/libaxrt-4.0.so

[[ -d $bin ]] || { echo "check-symbols: no directory $bin" >&2; exit 2; }
[[ -f $libaxrt ]] || { echo "check-symbols: no $libaxrt" >&2; exit 2; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Providers: libaxrt and every library it depends on (resolved by ldd).
providers=("$libaxrt")
while read -r lib; do
    providers+=("$lib")
done < <(ldd "$libaxrt" | awk '$2 == "=>" && $3 ~ /^\// { print $3 } $1 ~ /^\// { print $1 }')

for p in "${providers[@]}"; do
    nm -D --defined-only "$p" | awk 'NF >= 3 { sub(/@.*/, "", $3); print $3 }'
done | sort -u > "$tmp/exports"

# exports_of <file>: the symbols the libraries of a Linux program export
exports_of() {
    ldd "$1" | awk '$2 == "=>" && $3 ~ /^\// { print $3 } $1 ~ /^\// { print $1 }' |
        while read -r lib; do nm -D --defined-only "$lib" | awk 'NF >= 3 { sub(/@.*/, "", $3); print $3 }'; done |
        sort -u
}
linux_programs=" dopus-dialog dopus-thumbnail dopus-preview "

total=0
{
    echo "# Unresolved symbols of the AxRT DOpus5 build"
    echo "# bin: $bin"
    echo "# providers:"
    printf '#   %s\n' "${providers[@]}"
    for f in "$bin"/*; do
        [[ -f $f ]] || continue
        [[ $(head -c 4 "$f" | od -An -tx1 | tr -d ' \n') == 7f454c46 ]] || continue
        nm -D --undefined-only "$f" | awk '$1 == "U" { sub(/@.*/, "", $2); print $2 }' \
            | sort -u > "$tmp/undef"
        exports_of "$f" > "$tmp/own"
        if [[ $linux_programs == *" $(basename "$f") "* ]]; then
            comm -23 "$tmp/undef" "$tmp/own" > "$tmp/missing"
        else
            sort -mu "$tmp/exports" "$tmp/own" > "$tmp/combined"
            comm -23 "$tmp/undef" "$tmp/combined" > "$tmp/missing"
        fi
        n=$(wc -l < "$tmp/missing")
        total=$((total + n))
        echo
        echo "## $(basename "$f"): $(wc -l < "$tmp/undef") undefined, $n without provider"
        sed 's/^/  /' "$tmp/missing"
    done
    echo
    echo "# total without provider: $total"
} > "$report"

[[ $report == /dev/stdout ]] || tail -n 1 "$report"
[[ $total -eq 0 ]]
