#!/usr/bin/env bash
# Drive build/fb_server with the stock fastboot client over TCP.
# usage: fastboot_client_test.sh LAYOUT.sfdisk PRODUCT_OUT
set -euo pipefail
LAYOUT=$1 OUT=$2
B=build/fbt; rm -rf $B; mkdir -p $B
DISK=$B/disk.img PORT=$((20000 + RANDOM % 20000))
FB="fastboot -s tcp:127.0.0.1:$PORT"
truncate -s 128G $DISK
sed 's/USERDATA_SECTORS/134217728/' "$LAYOUT" | sfdisk -q $DISK >/dev/null
fail() { echo "FAIL: $*"; kill $SRV 2>/dev/null || true; exit 1; }
start() { rm -f $B/srv.out; ./build/fb_server $DISK $PORT "$@" >$B/srv.out 2>>$B/srv.log & SRV=$!
          for _ in $(seq 50); do grep -q listening $B/srv.out 2>/dev/null && return; sleep 0.1; done; fail "server did not start"; }
part_off() { sfdisk -J $DISK | python3 -c "import json,sys;p=[x for x in json.load(sys.stdin)['partitiontable']['partitions'] if x.get('name')=='$1'][0];print(p['start']*512)"; }

# Locked: reads work, writes are refused, and flashing unlock is refused until
# Android Developer Options sets the SHA-256-verified FRP OEM unlock bit.
start
$FB getvar is-userspace 2>&1 | grep -q "is-userspace: no" || fail "is-userspace"
$FB getvar unlocked >$B/gv.txt 2>&1; grep -q "unlocked: no" $B/gv.txt || { cat $B/gv.txt; fail "locked getvar"; }
$FB getvar current-slot 2>&1 | grep -q "current-slot: a" || fail "current-slot"
$FB getvar all >$B/all.txt 2>&1 || fail "getvar all"
grep -q "partition-size:super:" $B/all.txt || fail "getvar all partitions"
$FB flashing get_unlock_ability >$B/ua0.txt 2>&1 || fail "get_unlock_ability 0"
grep -q "get_unlock_ability: 0" $B/ua0.txt || { cat $B/ua0.txt; fail "unlock ability should be 0 on blank FRP"; }
$FB flashing unlock >$B/ul0.txt 2>&1 && fail "unlock allowed without FRP OEM unlock bit"
grep -q "OEM unlocking is not allowed" $B/ul0.txt || { cat $B/ul0.txt; fail "missing FRP refusal message"; }
$FB flash boot_a $OUT/boot.img >$B/l.txt 2>&1 && fail "flash allowed while locked"
grep -q "not allowed when the bootloader is locked" $B/l.txt || fail "locked message"
$FB oem device-info >$B/di.txt 2>&1 || fail "oem device-info"
grep -q "Device unlocked: false" $B/di.txt || fail "oem device-info locked"
$FB reboot >/dev/null 2>&1; wait $SRV; grep -q "exit continue" $B/srv.out || fail "reboot exit"
echo "  locked: getvar ok, FRP unlock_ability=0 enforced, flash refused, reboot -> continue"

# Provision a valid AOSP PersistentDataBlock (frp_persist) with OEM unlock bit = 1
python3 - $DISK $(part_off frp_persist) <<'PY'
import hashlib, struct, sys
disk, off = sys.argv[1], int(sys.argv[2])
size = 4096 * 512 # 2 MiB frp_persist
body = bytearray(size - 32)
struct.pack_into(">I", body, 0, 0x19901873) # PARTITION_TYPE_MARKER
body[-1] = 1 # OEM unlock bit = allowed
digest = hashlib.sha256(body).digest()
with open(disk, "r+b") as f:
    f.seek(off)
    f.write(digest + body)
PY

# Unlock (FRP verified + console confirms), then raw + sparse flashing + relock policy checks.
start
$FB flashing get_unlock_ability >$B/ua1.txt 2>&1 || fail "get_unlock_ability 1"
grep -q "get_unlock_ability: 1" $B/ua1.txt || { cat $B/ua1.txt; fail "unlock ability should be 1"; }
$FB flashing unlock >/dev/null 2>&1 || fail "unlock"
$FB getvar unlocked 2>&1 | grep -q "unlocked: yes" || fail "unlocked state"
# The user data is not erased yet: a downloaded image must not start.
$FB boot $OUT/boot.img >$B/bm.txt 2>&1 && fail "fastboot boot allowed before the data wipe"
grep -q "erase the user data first" $B/bm.txt || { cat $B/bm.txt; fail "missing data wipe refusal"; }
# Relocking with empty/unverified slot _a must be rejected!
$FB flashing lock >$B/rl0.txt 2>&1 && fail "relock allowed with unverified boot chain"
grep -q "fails locked AVB verification" $B/rl0.txt || { cat $B/rl0.txt; fail "missing AVB relock refusal"; }
$FB flash boot_a $OUT/boot.img >/dev/null 2>&1 || fail "raw flash"
$FB flash init_boot_a $OUT/init_boot.img >/dev/null 2>&1 || fail "flash init_boot_a"
$FB flash recovery_a $OUT/recovery.img >/dev/null 2>&1 || fail "flash recovery_a"
$FB flash vbmeta_a $OUT/vbmeta.img >/dev/null 2>&1 || fail "flash vbmeta_a"
cmp -n $(stat -c%s $OUT/boot.img) $OUT/boot.img <(tail -c +$(( $(part_off boot_a) + 1 )) $DISK) || fail "raw content"
# A sparse image with raw, fill and don't-care chunks, flashed in 3 pieces.
python3 - $B/data.img <<'PY'
import os,sys
with open(sys.argv[1],'wb') as f:
    for i in range(40):
        f.write(os.urandom(4096*7) if i%3==0 else (b'\x5a\x5a\x5a\x5a'*(1024*7) if i%3==1 else b'\0'*4096*7))
PY
img2simg $B/data.img $B/data.simg
$FB -S 128K flash init_boot_b $B/data.simg >$B/sp.txt 2>&1 || { cat $B/sp.txt; fail "sparse flash"; }
grep -q "Sending sparse 'init_boot_b' 1/" $B/sp.txt || fail "sparse split not exercised"
cmp -n $(stat -c%s $B/data.img) $B/data.img <(tail -c +$(( $(part_off init_boot_b) + 1 )) $DISK) || fail "sparse content"
# Now with valid AVB chain in slot _a, relock succeeds!
$FB flashing lock >/dev/null 2>&1 || fail "relock with valid AVB chain"
$FB getvar unlocked 2>&1 | grep -q "unlocked: no" || fail "relocked state"
# Re-unlock for remaining unlocked command checks
$FB flashing unlock >/dev/null 2>&1 || fail "re-unlock"
$FB set_active b >/dev/null 2>&1 || fail "set_active"
$FB getvar current-slot 2>&1 | grep -q "current-slot: b" || fail "slot b"
$FB oem vram 2048 >/dev/null 2>&1 || fail "oem vram"
$FB getvar ps4-vram-mb 2>&1 | grep -q "ps4-vram-mb: 2048" || fail "vram readback"
$FB oem boot-diagnostics >/dev/null 2>&1 || fail "oem boot-diagnostics"
$FB erase misc >/dev/null 2>&1 || fail "erase"
$FB reboot recovery >/dev/null 2>&1; wait $SRV; grep -q "exit recovery" $B/srv.out || fail "reboot recovery"
echo "  unlocked: FRP+AVB lock/unlock policy, raw+sparse flash, set_active, oem, erase, reboot recovery"

start unlocked
timeout 5 $FB reboot fastboot >/dev/null 2>&1 || true; wait $SRV; grep -q "exit fastbootd" $B/srv.out || fail "reboot fastboot"
echo "  reboot fastboot -> fastbootd"
rm -rf $B
echo "fastboot_client_test: all checks pass"
