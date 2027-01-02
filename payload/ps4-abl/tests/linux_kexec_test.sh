#!/usr/bin/env bash
# ps4-abl-kexec (the Linux reboot path) against a disk image built from the
# PS4 layout and the product's real boot, init_boot, recovery and vbmeta.
# usage: linux_kexec_test.sh LAYOUT.sfdisk PRODUCT_OUT
set -euo pipefail
LAYOUT=$1 OUT=$2
B=build/lkt; rm -rf $B; mkdir -p $B
DISK=$B/disk.img
truncate -s 128G $DISK
sed 's/USERDATA_SECTORS/134217728/' "$LAYOUT" | sfdisk -q $DISK >/dev/null
fail() { echo "FAIL: $*"; cat $B/out.txt 2>/dev/null; exit 1; }
part_off() { sfdisk -J $DISK | python3 -c "import json,sys;p=[x for x in json.load(sys.stdin)['partitiontable']['partitions'] if x.get('name')=='$1'][0];print(p['start']*512)"; }
put() { dd if="$2" of=$DISK bs=1M seek=$(( $(part_off $1) )) oflag=seek_bytes conv=notrunc status=none; }
put boot_a $OUT/boot.img; put init_boot_a $OUT/init_boot.img
put recovery_a $OUT/recovery.img; put vbmeta_a $OUT/vbmeta.img
# /dev/block/by-name as Android has it: one node per partition, sized as in
# the layout (only the partitions ps4-abl opens).
N=$B/by-name; mkdir -p $N
size_of() { sfdisk -J $DISK | python3 -c "import json,sys;p=[x for x in json.load(sys.stdin)['partitiontable']['partitions'] if x.get('name')=='$1'][0];print(p['size']*512)"; }
for p in misc boot_a boot_b init_boot_a init_boot_b vendor_boot_a vendor_boot_b vbmeta_a vbmeta_b recovery_a recovery_b; do
  dd if=$DISK of=$N/$p bs=1M skip=$(part_off $p) count=$(size_of $p) iflag=skip_bytes,count_bytes status=none
done
rm -f $DISK
bcb() { printf '%s' "$1" | dd of=$N/misc bs=1 count=32 conv=notrunc status=none; }
bcb_cmd() { dd if=$N/misc bs=1 count=32 status=none | tr -d '\0'; }
run() { ./build/ps4-abl-kexec --by-name $N --no-load "$1" >$B/out.txt 2>&1; }

run "0userrequested" || fail "power off"
grep -q "power off, nothing to load" $B/out.txt || fail "power off loads nothing"
run "bogus" && fail "unknown request accepted"
echo "  power off: nothing loaded; unknown request: stop"

run "" || fail "plain reboot (adb reboot leaves the request unset)"
run "1" || fail "plain reboot as the rc passes it (unset request defaults to 1)"
# green with a release channel's key, yellow with the public test key
S=$(sed -n 's/^target .* vbstate \([a-z]*\) .*/\1/p' $B/out.txt)
[ "$S" = green ] || [ "$S" = yellow ] || fail "verified boot state '$S'"
grep -q "^target android slot _a vbstate $S" $B/out.txt || fail "plain reboot -> android"
echo "  unset (adb reboot): Android, slot _a, $S"

bcb "boot-recovery"
run "1recovery" || fail "recovery"
grep -q "^target recovery slot _a vbstate $S" $B/out.txt || fail "boot-recovery -> recovery"
[ "$(bcb_cmd)" = "boot-recovery" ] || fail "boot-recovery must stay for recovery to read"
echo "  1recovery (boot-recovery in misc): recovery, $S; request kept"

bcb "bootonce-bootloader"
run "1bootloader" || fail "bootloader"
grep -q "^target bootloader slot _a vbstate $S" $B/out.txt || fail "bootloader -> ps4-abl-bootloader"
grep -q "loading Linux-hosted OEM bootloader mode" $B/out.txt || fail "bootloader log"
[ -z "$(bcb_cmd)" ] || fail "bootonce-bootloader must be cleared ($(bcb_cmd))"
echo "  1bootloader: bootonce cleared, Linux-hosted ps4-abl-bootloader loaded"

bcb "boot-rescue"
run "1rescue" || fail "rescue"
grep -q "^target recovery slot _a vbstate $S" $B/out.txt || fail "boot-rescue -> recovery"
[ "$(bcb_cmd)" = "boot-rescue" ] || fail "boot-rescue must stay for recovery to read"
echo "  1rescue (boot-rescue in misc): recovery rescue mode loaded; request kept"

# --dry-run decides the same way and leaves misc untouched.
bcb "bootonce-bootloader"
cp $N/misc $B/misc.before
./build/ps4-abl-kexec --by-name $N --dry-run "1" >$B/out.txt 2>&1 || fail "dry run"
grep -q "^target bootloader slot _a" $B/out.txt || fail "dry run decision"
cmp -s $N/misc $B/misc.before || fail "--dry-run wrote misc"
echo "  --dry-run: same decision, misc unchanged"

# Damage found while Android runs: a proven slot keeps the RED menu loaded.
cp $N/misc $B/misc.saved
dd if=/dev/zero of=$N/misc bs=1 count=32 conv=notrunc status=none
./build/ps4-abl-kexec --by-name $N --mark-successful --slot _a >$B/out.txt 2>&1 || fail "mark before fallback"
cp $N/misc $B/misc.before
./build/ps4-abl-kexec --by-name $N --no-load --fallback --slot _a >$B/out.txt 2>&1 || fail "fallback, proven slot"
grep -q "the bootloader menu stays loaded" $B/out.txt || fail "proven slot must load the menu"
grep -q "slot _a recovery, $S" $B/out.txt || fail "the menu comes from the verified recovery"
cmp -s $N/misc $B/misc.before || fail "--fallback wrote misc"
dd if=/dev/zero of=$N/misc bs=4096 count=1 conv=notrunc status=none
./build/ps4-abl-kexec --by-name $N --no-load --fallback --slot _a >$B/out.txt 2>&1 || fail "fallback, no proven slot"
grep -q "the bootloader menu stays loaded" $B/out.txt || fail "no proven slot must load the menu"
echo "  --fallback, proven slot: bootloader menu kept ready, misc unchanged"
cp $B/misc.saved $N/misc

# The updater's channel request. Slot _a is not signed by that channel's key, so
# the next start drops the request: no switch, no wipe.
word() { od -An -tu4 -j$((8192 + $1)) -N4 $N/misc | tr -d ' '; }
dd if=/dev/zero of=$N/misc bs=1 count=32 conv=notrunc status=none
./build/ps4-abl-kexec --by-name $N --request-channel nightly >$B/out.txt 2>&1 && fail "unknown channel accepted"
./build/ps4-abl-kexec --by-name $N --request-channel beta >$B/out.txt 2>&1 || fail "request-channel"
[ "$(word 500)" = 2 ] || fail "channel request not in misc"
run "1" || fail "restart with a refused channel request"
grep -q "^target android slot _a vbstate $S" $B/out.txt || fail "refused channel request -> android"
[ "$(word 500)" = 0 ] && [ "$(word 496)" != 2 ] && [ -z "$(bcb_cmd)" ] || fail "refused channel request changed something"
echo "  --request-channel: recorded, and dropped when the slot has another key"

# Test Linux-hosted ps4-abl-bootloader server (is-userspace=no) and kexec transitions
dd if=/dev/zero of=$N/misc bs=1 count=2048 conv=notrunc status=none
BL_PORT=$((22000 + RANDOM % 15000))
./build/ps4-abl-bootloader --by-name $N --port $BL_PORT --headless --dry-run >$B/bl.out 2>$B/bl.err & BL_PID=$!
for _ in $(seq 50); do grep -q "listening $BL_PORT" $B/bl.out 2>/dev/null && break; sleep 0.1; done
fastboot -s tcp:127.0.0.1:$BL_PORT getvar is-userspace >$B/bl_gv.txt 2>&1 || { kill $BL_PID 2>/dev/null; cat $B/bl_gv.txt; fail "bl is-userspace cmd"; }
grep -q "is-userspace: no" $B/bl_gv.txt || { kill $BL_PID 2>/dev/null; cat $B/bl_gv.txt; fail "bl is-userspace"; }
fastboot -s tcp:127.0.0.1:$BL_PORT reboot-bootloader >/dev/null 2>&1 || { kill $BL_PID 2>/dev/null; fail "bl self-reboot"; }
wait $BL_PID
grep -q "kexec-handoff target=1 slot=_a vbstate=$S" $B/bl.out || { cat $B/bl.out; fail "bl self-reboot kexec"; }
echo "  ps4-abl-bootloader: is-userspace=no verified, bootloader -> bootloader kexec handoff ok"

# Android booted: the slot is marked successful in misc and keeps a try.
dd if=/dev/zero of=$N/misc bs=1 count=2048 conv=notrunc status=none
run "" || fail "fresh misc reboot"
./build/ps4-abl-kexec --by-name $N --slot _a --mark-successful >$B/out.txt 2>&1 || fail "mark successful"
grep -q "slot _a marked successful" $B/out.txt || fail "mark successful message"
./build/ps4-abl-kexec --by-name $N --slot _a --mark-successful >$B/out.txt 2>&1 || fail "mark successful again"
grep -q "slot _a already marked successful" $B/out.txt || fail "mark successful twice"
./build/ps4-abl-kexec --by-name $N --slot _x --mark-successful >$B/out.txt 2>&1 && fail "bad slot accepted"
echo "  boot successful: slot _a marked once, then kept; unknown slot: stop"

# A corrupt boot_a: neither Android nor recovery (whose vbmeta also covers
# boot_a) verifies: stop, nothing loaded, so the restart goes to the PS4 system.
dd if=/dev/zero of=$N/misc bs=1 count=2048 conv=notrunc status=none
./build/ps4-abl-bootloader --by-name $N --port $BL_PORT --headless --dry-run --adb-secure 1 >$B/bl.out 2>$B/bl.err & BL_PID=$!
for _ in $(seq 50); do grep -q "listening $BL_PORT" $B/bl.out 2>/dev/null && break; sleep 0.1; done
ss -Hltn "sport = :$BL_PORT" | awk '{print $4}' >$B/listen.txt
[ "$(cat $B/listen.txt)" = "127.0.0.1:$BL_PORT" ] || { kill $BL_PID; cat $B/listen.txt; fail "secure ADB must keep fastboot off the network"; }
fastboot -s tcp:127.0.0.1:$BL_PORT reboot-bootloader >/dev/null 2>&1 || { kill $BL_PID 2>/dev/null; fail "fastboot through adb forward"; }
wait $BL_PID
echo "  ps4-abl-bootloader --adb-secure 1: fastboot on loopback only"
printf 'XXXX' | dd of=$N/boot_a bs=1 seek=4096 conv=notrunc status=none
run "" && fail "corrupt boot loaded"
grep -q "boot_a: Hash of data does not match" $B/out.txt || fail "corrupt boot not reported"
grep -q "STOP: bootloader not loaded: verification failed; nothing loaded" $B/out.txt || fail "corrupt boot stop"
grep -q "^target" $B/out.txt && fail "corrupt boot produced a target"
echo "  corrupt boot_a: verification error reported, STOP, nothing loaded"

# No Android partitions: stop, nothing loaded.
mkdir -p $B/none
./build/ps4-abl-kexec --by-name $B/none --no-load "" >$B/out.txt 2>&1 && fail "no partitions accepted"
grep -q "STOP: the Android partitions (misc, boot_a, vbmeta_a) are not readable" $B/out.txt || fail "no partitions message"
grep -q "none/misc: No such file" $B/out.txt || fail "missing misc not named"
echo "  no Android partitions: STOP, missing node named"
rm -rf $B
echo "linux_kexec_test: all checks pass"
