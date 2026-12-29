#!/system/bin/sh
# ps4-bootlog: on-device boot log collector for eng and userdebug images.
#
# init starts it in post-fs, before /data is mounted (ps4-bootlog.rc). Each boot
# gets its own folder on the GBLOG partition, which is mounted on ROOT. The
# kernel log and logcat stream into it continuously, the state snapshots are
# refreshed every 30 s, and everything is synced to disk every 5 s, so a hang
# loses at most the last few seconds. Nothing is sent anywhere: the tester
# pulls the folders over ADB (docs/BOOT-LOG-TESTER-GUIDE.md).
# SELinux domain: sepolicy_private/ps4_bootlog.te.

ROOT=/mnt/ps4-bootlog
SYNC_SECONDS=5
SNAPSHOT_EVERY=6     # loop passes between state snapshots (6 x 5 s = 30 s)

# GBLOG is 256 MiB. One boot uses at most KERNEL_MB, 12 logcat files of LOGCAT_KB
# each and its tombstones: about ROOM_MB, so this boot and the last always fit.
KEEP=10              # boot folders kept; older ones are deleted
ROOM_MB=105
KERNEL_MB=24
LOGCAT_KB=4096

boot_id=$(cat /proc/sys/kernel/random/boot_id)

# If init restarted this service, keep writing to this boot's folder.
last=$(ls -d $ROOT/boot-[0-9][0-9][0-9][0-9] 2>/dev/null | tail -n 1)
if [ -n "$last" ] && [ "$(cat "$last/boot_id" 2>/dev/null)" = "$boot_id" ]; then
    DIR=$last
else
    n=0
    [ -n "$last" ] && n=$((10#${last##*boot-}))
    DIR=$(printf '%s/boot-%04d' $ROOT $((n + 1)))
    mkdir -p "$DIR"
    echo "$boot_id" > "$DIR/boot_id"
fi

free_mb() {
    set -- $(stat -f -c '%a %S' $ROOT)
    echo $(($1 / (1048576 / $2)))
}

# Make room by deleting the oldest boots, but never the one before this: it may be
# the one that hung.
set -- $(ls -d $ROOT/boot-[0-9][0-9][0-9][0-9] 2>/dev/null)
while [ $# -gt 2 ] && { [ $# -gt $KEEP ] || [ "$(free_mb)" -lt $ROOM_MB ]; }; do
    rm -rf "$1"
    shift
done

cd "$DIR" || exit 1

uptime_s() {
    cut -d' ' -f1 /proc/uptime
}

# Write a file completely, then rename it, so a hang never leaves half a file.
save() {
    f=$1
    shift
    "$@" > "$f.tmp" 2>&1
    mv -f "$f.tmp" "$f"
}

build_info() {
    for p in ro.build.fingerprint ro.build.id ro.build.display.id \
            ro.build.type ro.build.version.incremental \
            ro.bootimage.build.fingerprint ro.boot.slot_suffix \
            ro.boot.verifiedbootstate ro.boot.bootloader; do
        echo "$p=$(getprop $p)"
    done
}

network() {
    echo "== ip addr"
    ip addr
    echo "== ip -s link"
    ip -s link
    echo "== ip route (all tables)"
    ip route show table all
    echo "== ip -6 route (all tables)"
    ip -6 route show table all
    echo "== ip rule"
    ip rule
}

# Southbridge detection and, for every Sony (vendor 104d) PCI function, the
# driver bound to it and every kernel line naming it, so a Belize log can be
# laid next to an Aeolia or Baikal one.
southbridge() {
    echo "== Southbridge passed by the payload (/proc/bootconfig)"
    grep 'androidboot.ps4' /proc/bootconfig || echo "(none)"
    echo
    echo "== Kernel southbridge detection and init lines"
    dmesg | grep -iE 'southbridge|aeolia|belize|baikal' || echo "(none)"
    echo
    echo "== Sony PCI functions (vendor 104d) and bound drivers"
    names=
    while read -r bdf id irq b0 b1 b2 b3 b4 b5 b6 s0 s1 s2 s3 s4 s5 s6 drv; do
        case $id in 104d*) ;; *) continue ;; esac
        bus=$((16#${bdf%??}))
        devfn=$((16#${bdf#??}))
        name=$(printf '0000:%02x:%02x.%d' $bus $((devfn >> 3)) $((devfn & 7)))
        names="$names $name"
        printf '%s  %s:%s  irq %-4d  %s\n' "$name" "${id%????}" "${id#????}" \
            $((16#$irq)) "${drv:-NO DRIVER BOUND}"
    done < /proc/bus/pci/devices
    [ -n "$names" ] || echo "(no vendor 104d functions found)"
    for name in $names; do
        echo
        echo "== Kernel lines for $name"
        dmesg | grep -F "$name" || echo "(none)"
    done
}

snapshot() {
    save getprop.txt getprop
    save services.txt sh -c "getprop | grep -F '[init.svc.'"
    save interrupts.txt cat /proc/interrupts
    save pci-devices.txt cat /proc/bus/pci/devices
    save southbridge.txt southbridge
    # If a driver leaves the kernel's network lock held, ip never returns and
    # cannot be killed, so nothing here may wait for it.
    if kill -0 "$network_pid" 2>/dev/null; then
        echo "ip had not answered by uptime $(uptime_s) s" > network-stuck.txt
    else
        save network.txt network &
        network_pid=$!
    fi
    mkdir -p tombstones
    cp -pu /data/tombstones/* tombstones/ 2>/dev/null
    echo "last snapshot at uptime $(uptime_s) s" > snapshot-time.txt
}

# netd drops the kernel's default routing rules when it starts. After that nothing
# on the payload's ip= address can answer, ADB included, until the framework sets
# up Ethernet, and never if the framework hangs. netd leaves priority 0 alone, so
# this rule lasts. It covers only replies from that address to its own subnet.
console_ip=$(tr ' ' '\n' < /proc/cmdline | sed -n 's/^ip=\([0-9.]*\):.*/\1/p')

{
    echo "boot_id: $boot_id"
    echo "collector started at uptime $(uptime_s) s"
    echo "wall clock (may be wrong before network time): $(date)"
    echo "free space on $ROOT: $(free_mb) MiB"
    [ -z "$console_ip" ] || ip rule add pref 0 from "$console_ip" lookup main &
} >> collector.txt 2>&1

# One-time facts for this boot. (pstore is copied by the tester's PC script:
# SELinux keeps it from this domain.)
save cmdline.txt cat /proc/cmdline
save bootconfig.txt cat /proc/bootconfig
save kernel-version.txt cat /proc/version
save build.txt build_info
save interrupts-at-start.txt cat /proc/interrupts

# The two continuous streams; restarted if either one exits. A kernel log that
# reaches KERNEL_MB stops there, which keeps the start of the boot.
start_dmesg() {
    (ulimit -S -f $((KERNEL_MB * 2048)); exec dmesg -w > kernel.log 2>&1) &
    dmesg_pid=$!
}
dmesg_stopped() {
    ! kill -0 $dmesg_pid 2>/dev/null &&
        [ "$(stat -c %s kernel.log)" -lt $((KERNEL_MB * 1048576)) ]
}
start_logcat() {
    logcat -b all -v threadtime -v uid -f "$DIR/logcat.txt" -r $LOGCAT_KB -n 11 &
    logcat_pid=$!
}
start_dmesg
start_logcat

i=0
while :; do
    dmesg_stopped && start_dmesg
    kill -0 $logcat_pid 2>/dev/null || start_logcat
    [ $((i % SNAPSHOT_EVERY)) -eq 0 ] && snapshot
    sync
    sleep $SYNC_SECONDS
    i=$((i + 1))
done
