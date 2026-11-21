#!/usr/bin/env bash
# Run the matching runtime and application from a prepared directory.
set -euo pipefail
bundle=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")
cd "$bundle"
export LD_LIBRARY_PATH="$bundle/lib"
export LC_ALL=C.UTF-8
exec ./DOpus5/DirectoryOpus "$@"
