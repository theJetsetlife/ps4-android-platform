#!/usr/bin/env bash
# Assemble the exact Linux 7.3.0 PS4 kernel (#58) source tree using a disposable
# Git index, verify firmware and Kconfig fragments, build bzImage + Marvell Wi-Fi
# modules, and stage a verified prebuilt-7.3 directory.
set -euo pipefail
version=58
timestamp="Thu Dec 31 07:06:14 UTC 2026"
if [[ ${1:-} == --candidate-67 ]]; then
    shift
    version=67
    timestamp="Fri Jan  1 04:47:00 UTC 2027"
fi
if [[ $# != 4 ]]; then
    echo "usage: $0 [--candidate-67] MAINLINE_CHECKOUT FIRMWARE_ROOT AOSP_ROOT NEW_WORK_DIR" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../..")
mainline=$(realpath -e "$1")
fw=$(realpath -e "$2")
clang=$(realpath -e "$3/prebuilts/clang/host/linux-x86/clang-r547379/bin")
mkdir -- "$4"
work=$(realpath "$4")
export PATH="$clang:$PATH"

upstream_base=f560422e05b78b2bd66b55ff70e3a4de104e0c65
upstream_tree=49551b234d362bd87c8bf7514ecb9cdce98c3773
ps4_base_tree=cbd219d1d11fc3f77babd73299428acd62959d1e
k58_tree=6396de837674a87a787752dff29ed3d23823a4d0

test "$(git -C "$mainline" rev-parse "$upstream_base^{tree}")" = "$upstream_tree"
(cd "$repo" && sha256sum -c "$here/patches.sha256" >/dev/null)
(cd "$fw" && sha256sum -c "$here/firmware.sha256" >/dev/null)

mkdir "$work/source" "$work/out" "$work/objects" "$work/staged"
xz -dc "$here/mainline-7.3-ps4-base.patch.xz" > "$work/base.patch"
(
    cd "$mainline"
    export GIT_INDEX_FILE="$work/index"
    export GIT_ALTERNATE_OBJECT_DIRECTORIES="$(git rev-parse --path-format=absolute --git-common-dir)/objects"
    export GIT_OBJECT_DIRECTORY="$work/objects"
    export GIT_NO_LAZY_FETCH=1
    git read-tree "$upstream_base"
    git apply --whitespace=nowarn --cached "$work/base.patch"
    test "$(git write-tree)" = "$ps4_base_tree"
    while IFS= read -r patch; do
        [[ -z "$patch" || "$patch" == \#* ]] && continue
        git apply --whitespace=nowarn --cached "$repo/patches/kernel/$patch"
    done < "$here/kernel-series.txt"
    test "$(git write-tree)" = "$k58_tree"
    if [[ $version == 67 ]]; then
        while IFS= read -r patch; do
            git apply --whitespace=nowarn --cached "$repo/patches/kernel/$patch"
        done < "$here/kernel-67.txt"
        test "$(git write-tree)" = "c94387a2543333454b68db932d05a8b656504adb"
    fi
    git checkout-index -a --prefix="$work/source/"
)
rm -f "$work/base.patch"

while read -r digest file; do
    install -Dm644 "$fw/$file" "$work/source/firmware/$file"
done < "$here/firmware.sha256"

sed "s|^CONFIG_EXTRA_FIRMWARE_DIR=.*|CONFIG_EXTRA_FIRMWARE_DIR=\"$work/source/firmware\"|" \
    "$repo/device/sony/ps4/kernel/ps4-mainline-7.3.config" > "$work/out/.config"

export ARCH=x86_64 LLVM=1 LLVM_IAS=1
# Our kernels are built in a Git tree, where Kbuild adds this "+" to the name.
export LOCALVERSION=+
export KBUILD_BUILD_VERSION=$version
export KBUILD_BUILD_USER=ps4-builder
export KBUILD_BUILD_HOST=ps4-build
export KBUILD_BUILD_TIMESTAMP="$timestamp"

cd "$work/source"
make O="$work/out" olddefconfig
python3 -B "$repo/tools/kernel/check_fragments.py" \
    "$work/out/.config" "$repo/device/sony/ps4/kernel/ps4-r5-wifi.config"
make O="$work/out" -j"${JOBS:-2}" bzImage modules

release=$(cat "$work/out/include/config/kernel.release")
[[ "$release" == 7.3.0-mainline-* ]] || {
    echo "Unexpected kernel release: $release" >&2
    exit 1
}

cp "$work/out/arch/x86/boot/bzImage" "$work/staged/bzImage"
cp "$work/out/drivers/net/wireless/marvell/mwifiex/mwifiex.ko" "$work/staged/mwifiex.ko"
cp "$work/out/drivers/net/wireless/marvell/mwifiex/mwifiex_sdio.ko" "$work/staged/mwifiex_sdio.ko"
llvm-strip --strip-debug "$work/staged/mwifiex.ko" "$work/staged/mwifiex_sdio.ko"

python3 -B - "$work/staged" "$release" <<'PY'
import hashlib, json, subprocess, sys
from pathlib import Path

staged = Path(sys.argv[1])
release = sys.argv[2]

def sha256(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()

def module(name: str) -> dict:
    path = staged / name
    vermagic = subprocess.check_output(["modinfo", "-F", "vermagic", path], text=True).strip()
    return {"sha256": sha256(path), "vermagic": vermagic}

meta = {
    "kernel_release": release,
    "kernel_sha256": sha256(staged / "bzImage"),
    "modules": {
        "mwifiex.ko": module("mwifiex.ko"),
        "mwifiex_sdio.ko": module("mwifiex_sdio.ko"),
    },
}
(staged / "wifi-kernel.json").write_text(json.dumps(meta, indent=2) + "\n")
PY

python3 -B "$repo/tools/kernel/check_wifi_modules.py" "$work/staged/bzImage" "$work/staged"
sha256sum "$work/staged/bzImage" "$work/staged/mwifiex.ko" "$work/staged/mwifiex_sdio.ko"
