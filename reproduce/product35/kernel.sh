#!/usr/bin/env bash
# Assemble the exact source tree using a disposable Git index, then run Kbuild.
set -euo pipefail
if [[ $# != 4 ]]; then
    echo "usage: $0 ACK_CHECKOUT FIRMWARE_ROOT AOSP_ROOT NEW_WORK_DIR" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
diag=$here/../../patches/kernel/diagnostic
ack=$(realpath -e "$1")
fw=$(realpath -e "$2")
clang=$(realpath -e "$3/prebuilts/clang/host/linux-x86/clang-r584948b/bin")
mkdir -- "$4"
work=$(realpath "$4")
export PATH="$clang:$PATH"
base=3938c8d97142d5cf31543aa96f864a2cf832dda0
test "$(git -C "$ack" rev-parse "$base^{tree}")" = a272fadca30c808cfaa414462d8b85542a6bf1f1
(cd "$fw" && sha256sum -c "$here/firmware.sha256")
mkdir "$work/source" "$work/out" "$work/objects"
(
    cd "$ack"
    export GIT_INDEX_FILE="$work/index"
    export GIT_ALTERNATE_OBJECT_DIRECTORIES="$(git rev-parse --path-format=absolute --git-path objects)"
    export GIT_OBJECT_DIRECTORY="$work/objects"
    git read-tree "$base"
    git apply --whitespace=nowarn --cached "$here/ack-ps4.patch"
    test "$(git write-tree)" = 83c88e870de662d7077ecf9c09f034b536090c0f
    git apply --whitespace=nowarn --cached "$diag/ack-6.18.21-netconsole-before-amdgpu.patch"
    git apply --whitespace=nowarn --cached "$diag/ack-6.18.21-ps4-flip-latch.patch"
    test "$(git write-tree)" = 49dd109f08197dc6b75d80de6138c10c38f09c6a
    git checkout-index -a --prefix="$work/source/"
)
while read -r digest file; do
    install -Dm644 "$fw/$file" "$work/source/firmware/$file"
done < "$here/firmware.sha256"
cp "$here/ack.config" "$work/out/.config"
export ARCH=x86 LLVM=1 KBUILD_BUILD_USER=android KBUILD_BUILD_HOST=ps4 KBUILD_BUILD_VERSION=1
export KBUILD_BUILD_TIMESTAMP="Sun Dec 20 14:56:57 PST 2026"
export MAKEFILES="$here/replay-time.mk"
cd "$work/source"
make O="$work/out" olddefconfig
cmp "$here/ack.config" "$work/out/.config"
make O="$work/out" -j"${JOBS:-2}" bzImage
cmp "$here/ack.config" "$work/out/.config"
test "$(cat "$work/out/include/config/kernel.release")" = 6.18.21-ps4-boot-test
grep -aq 'PS4 DCE8 deferred pending flip' "$work/out/vmlinux"
grep -aq 'PS4 diagnostic: registering AMDGPU' "$work/out/vmlinux"
python3 -B "$here/verify_kernel.py" "$work/out"
sha256sum "$work/out/arch/x86/boot/bzImage"
