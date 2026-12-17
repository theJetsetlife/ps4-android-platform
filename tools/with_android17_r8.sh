#!/usr/bin/env bash
# Use the API 37 D8/R8 compiler for one command in the AOSP tree. The
# platform wrappers, module definitions and device libraries stay on cp2a.
set -euo pipefail
if (( $# < 2 )); then
    echo "Usage from the AOSP root: $0 /path/to/android17-qpr2-r8 command [args...]" >&2
    exit 2
fi
base=$PWD/prebuilts/r8
update=$(realpath -e -- "$1")
shift
[[ -f build/envsetup.sh && -d $base ]] || { echo "Run from the AOSP root" >&2; exit 1; }
check_source() {
    local src=$1 pin=$2
    if [[ $(git -C "$src" rev-parse HEAD) != "$pin" ]]; then
        echo "Unexpected R8 revision in $src, expected $pin" >&2
        return 1
    fi
    git -C "$src" diff --quiet HEAD -- Android.bp src r8.jar r8.jar.map r8.spdx.json || {
        echo "Modified R8 inputs in $src" >&2
        return 1
    }
    if [[ -n $(git -C "$src" ls-files --others --exclude-standard -- src) ]]; then
        echo "Untracked R8 wrappers in $src" >&2
        return 1
    fi
}
check_source "$base" 65fe8f9f5c6769d35f91fe67b786b767a2db5249
check_source "$update" 7966fc3f199dd167c1a7acc9ea5fa62241e58b7a
(
    cd "$update"
    sha256sum --check <<'SUMS'
de0485f1d89852a13e72fa62a6bdd2d2ef69146dae34fb05894f1a541a46155b  r8.jar
79236a3ffb89ee6853309fe102515a03506f23b8bceede08842062531bd56cd4  r8.jar.map
76a223757a62d64ba8d7b2f1f13290823ab9f9fe94dc2b707c0b1bc37d1c307c  r8.spdx.json
SUMS
)
mounts=()
for file in r8.jar r8.jar.map r8.spdx.json; do
    [[ -f "$update/$file" && ! -L "$update/$file" && ! -L "$base/$file" ]]
    mounts+=(--ro-bind "$update/$file" "$base/$file")
done
exec bwrap --bind / / --dev /dev "${mounts[@]}" --chdir "$PWD" -- "$@"
