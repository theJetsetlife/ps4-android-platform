#!/usr/bin/env bash
# Apply only after the Product 36 patches are staged in a fresh repo client.
set -euo pipefail
repo=$(realpath "$(dirname "$0")/../..")
base=$(realpath "${1:?pass AOSP root}/frameworks/base")
patch=$repo/patches/android17/ruby-37-launch.patch
cd "$base"
test "$(git rev-parse HEAD)" = 94b4c163b7dfe5ce3607f7bb8456f9573f7de57d
test "$(git write-tree)" = 0d577d1144e250347421b261dcbbf29ec694943d
git diff --quiet
git apply --index --check "$patch"
git apply --index "$patch"
test "$(git write-tree)" = e84cf6721948e840c5a832006cbf0cfb87cbdf76
echo 'Verified Product 37 candidate frameworks/base tree'
