#!/usr/bin/env bash
# Run a real Binder transaction in an isolated initramfs without Android userdata.
set -euo pipefail
umask 077
src=$(dirname "$(realpath "$0")")
product=$(realpath "${1:?pass the built target/product/ps4 directory}")
ruby=$(realpath "${2:?pass the readable Ruby 17068098 system directory}")
cc=${ANDROID_NDK_HOME:?set NDK r30}/toolchains/llvm/prebuilt/linux-x86_64/bin
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
root=$tmp/root
mkdir -p "$root"/{dev,proc,sys,data,linkerconfig,system/bin/arm64,apex/com.android.runtime/lib64/bionic}
while read -r hash name; do
    install -Dm600 "$ruby/${name/lib64\/arm64\//lib64/berberis/arm64/}" "$root/system/$name"
done < "$src/ruby-17068098.sha256"
(cd "$root/system" && sha256sum --quiet -c "$src/ruby-17068098.sha256")
chmod 700 "$root/system/bin/ndk_translation_program_runner_binfmt_misc_arm64"
install -m700 "$root/system/bin/berberis/arm64/linker64" "$root/system/bin/arm64/"
cp "$root/system/etc/ld.config.arm64.txt" "$root/linkerconfig/"
cp "$product/apex/com.android.runtime/bin/linker64" "$root/system/bin/"
cp "$product"/system/lib64/lib{log,c++}.so "$root/system/lib64/"
for file in libc.so libdl.so libdl_android.so libm.so; do
    path=/apex/com.android.runtime/lib64/bionic/$file
    cp "$product$path" "$root$path"
    ln -s "$path" "$root/system/lib64/$file"
done
python3 -I "$src/stage_proxies.py" "$product" "$root"
cat >"$root/linkerconfig/ld.config.txt" <<'CONFIG'
dir.system=/system
[system]
namespace.default.isolated = false
namespace.default.search.paths = /system/lib64:/apex/com.android.runtime/lib64/bionic
CONFIG
"$cc/x86_64-linux-android37-clang" -static -O2 -Wall -Werror "$src/init.c" -o "$root/init"
"$cc/aarch64-linux-android37-clang" -O2 -Wall -Werror "$src/probe.c" -lbinder_ndk -o "$root/system/bin/smoke"
(cd "$root" && find . | cpio --quiet -o -H newc) >"$tmp/initramfs"
cpu=max,vendor=AuthenticAMD,family=22,model=0,-avx2,-bmi2,-gfni,-fma,-avx512f,-avx512vl,-avx512bw,-avx512dq,-avx512cd
cpu+=,-fma4,-xop,-tbm,-vaes,-vpclmulqdq,-sha-ni,-adx,-rdrand,-rdseed,-clflushopt,-clwb,-pku,-mpx
cpu+=,-rdpid,-movdiri,-movdir64b,-serialize,-xsavec,-xsaves,-xsaveopt
sha256sum "$product/kernel"
timeout 300 qemu-system-x86_64 -machine pc,accel=tcg -cpu "$cpu" -m 1400 -smp 2 \
    -no-reboot -nodefaults -display none -serial stdio -nic none -kernel "$product/kernel" \
    -initrd "$tmp/initramfs" -append 'console=ttyS0,115200 rdinit=/init panic=-1 jaguar_isa=1' \
    2>&1 | tee "$tmp/console"
for msg in 'PASS ARM64 local NDK ping' 'PASS x86_64 received ARM64 request' 'PASS ARM64 Binder v8 request and reply' 'probe status 0' 'reboot: Power down'; do
    grep -Fq "$msg" "$tmp/console"
done
if grep -Eq 'jaguar_isa: unhandled|Fatal signal|Kernel panic|BUG:|Oops:' "$tmp/console"; then exit 1; fi
