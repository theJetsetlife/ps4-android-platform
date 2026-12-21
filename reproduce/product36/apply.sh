#!/usr/bin/env bash
# Apply only after the Product 35 patches are staged in a fresh repo client.
set -euo pipefail
repo=$(realpath "$(dirname "$0")/../..")
base=$(realpath "${1:?pass AOSP root}/frameworks/base")
patch=$repo/patches/android17/ruby-36-desktop.patch
cd "$base"
test "$(git rev-parse HEAD)" = 94b4c163b7dfe5ce3607f7bb8456f9573f7de57d
test "$(git write-tree)" = d4c3d7b97ecc2e1ce802a9939553ce2af3845fc8
git diff --quiet
git apply --index --check "$patch"
git apply --index "$patch"
test "$(git write-tree)" = 0d577d1144e250347421b261dcbbf29ec694943d
echo 'Verified Product 36 frameworks/base tree'
