#!/usr/bin/env bash
# Recreate the standalone Git commit expected by the Mesa provenance check.
set -euo pipefail
here=$(dirname "$(realpath "$0")")
mkdir -- "${1:?pass a new directory for the local manifest repository}"
cd "$1"
git init -q -b boot28-pinned
cp "$here/default.xml" .
git -c core.autocrlf=false add default.xml
tree=$(git write-tree)
test "$tree" = 5a966becd95ffd198e02086f22010e89be266255
commit=$(git hash-object -t commit -w "$here/manifest.commit")
test "$commit" = 0f75e1b6c1a74142563cebbc254004c984893892
git update-ref HEAD "$commit"
git fsck --no-progress
