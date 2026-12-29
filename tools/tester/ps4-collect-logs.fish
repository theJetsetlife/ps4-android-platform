#!/usr/bin/env fish
# Collect PS4 Android boot logs on the tester's Linux PC.
#
#   ps4-collect-logs.fish target <pc-interface>
#       Print the netconsole target (port@ip/mac) to send to the image
#       maintainer, who builds it into the payload.
#   ps4-collect-logs.fish capture <console-ip>
#       Record netconsole, wait for ADB, pull every boot folder the console
#       kept plus live state, and pack one .tar.gz to send back.
#   ps4-collect-logs.fish ssd
#       For a console that never answers ADB: read the boot folders from the
#       test SSD, connected to this PC, and pack them with the last capture.
#
# Needs adb, python3 and tar; ssd also needs sudo. Nothing is uploaded: you
# send the archive yourself. See docs/BOOT-LOG-TESTER-GUIDE.md.

set -g NETCONSOLE_PORT 6666
set -g ADB_PORT 5555
set -g ADB_SERVER 5038   # a private adb server, so other adb use is untouched

function fail
    echo "error: $argv" >&2
    exit 1
end

function usage
    echo "usage: ps4-collect-logs.fish target <pc-interface>"
    echo "       ps4-collect-logs.fish capture <console-ip>"
    echo "       ps4-collect-logs.fish ssd"
    exit 2
end

# Pack a run folder into the one file the tester sends.
function pack --argument-names run
    set -l name (basename $run)
    set -l archive ~/ps4-logs/(string replace run- ps4-logs- $name).tar.gz
    tar -czf $archive -C ~/ps4-logs $name; or fail "could not create $archive"
    echo
    echo "Done. Send this file to the maintainer:"
    echo "    $archive ("(du -h $archive | cut -f1)")"
end

function cmd_target --argument-names iface
    test -n "$iface"; or usage
    test -e /sys/class/net/$iface; or fail "no network interface named '$iface' (see: ip -brief link)"
    set -l ip (ip -4 -o addr show dev $iface | string replace -rf '.* inet ([0-9.]+)/.*' '$1')[1]
    test -n "$ip"; or fail "$iface has no IPv4 address"
    set -l mac (cat /sys/class/net/$iface/address)
    echo "Send this line to the image maintainer:"
    echo
    echo "    $NETCONSOLE_PORT@$ip/$mac"
    echo
    echo "Keep this PC on $ip (a DHCP reservation in your router) for every test."
end

function adb_
    adb -P $ADB_SERVER $argv
end

function adb_state --argument-names serial
    adb_ devices | string match -r "^"(string escape --style=regex $serial)"\t(\S+)" | tail -n 1
end

# Wait until adbd on the console answers. Netconsole keeps recording meanwhile.
function wait_for_adb --argument-names serial
    echo "Waiting for the console's ADB at $serial (Ctrl+C to stop)..."
    set -l n 0
    while true
        adb_ connect $serial >/dev/null 2>&1
        set -l state (adb_state $serial)
        if test "$state" = device
            echo "ADB connected."
            return 0
        else if test "$state" = unauthorized
            fail "the console asks for an ADB key: this is not the debug image. Tell the maintainer."
        end
        set n (math $n + 1)
        if test (math $n % 15) -eq 0
            echo "  still waiting ("(math $n \* 2)" s). Netconsole so far: "(wc -c < $netlog)" bytes"
        end
        sleep 2
    end
end

function pull_logs --argument-names serial dest
    set -l live $dest/live
    mkdir -p $live
    # eng images already run adbd as root; userdebug images need adb root.
    adb_ -s $serial root >/dev/null 2>&1
    sleep 2
    adb_ connect $serial >/dev/null 2>&1
    adb_ -s $serial wait-for-device
    echo "Pulling the boot folders the console kept..."
    adb_ -s $serial pull /mnt/ps4-bootlog $dest/device-bootlog >$live/pull.txt 2>&1
    or echo "  warning: the boot folders could not be pulled; see live/pull.txt"
    adb_ -s $serial pull /data/tombstones $dest/tombstones >>$live/pull.txt 2>&1
    adb_ -s $serial pull /sys/fs/pstore $dest/pstore >>$live/pull.txt 2>&1
    echo "Saving the console's current state..."
    adb_ -s $serial shell getprop >$live/getprop.txt 2>&1
    adb_ -s $serial shell dmesg >$live/dmesg.txt 2>&1
    adb_ -s $serial logcat -d -b all -v threadtime -v uid >$live/logcat.txt 2>&1
    adb_ -s $serial shell cat /proc/cmdline /proc/bootconfig >$live/cmdline-bootconfig.txt 2>&1
    adb_ -s $serial shell cat /proc/interrupts >$live/interrupts.txt 2>&1
    adb_ -s $serial shell lspci -k >$live/lspci.txt 2>&1
    adb_ -s $serial shell 'ls -l /sys/bus/pci/devices/*/driver' >$live/pci-drivers.txt 2>&1
    adb_ -s $serial shell 'getprop | grep -F "[init.svc."' >$live/services.txt 2>&1
    adb_ -s $serial shell 'ip addr; ip -s link; ip route show table all; ip rule' >$live/network.txt 2>&1
    adb_ -s $serial shell ps -A -o PID,PPID,USER,STAT,NAME >$live/processes.txt 2>&1
    adb_ -s $serial shell uptime >$live/uptime.txt 2>&1
end

function cmd_capture --argument-names console_ip
    test -n "$console_ip"; or usage
    for tool in adb python3 tar
        command -q $tool; or fail "$tool is not installed"
    end
    set -l stamp (date +%Y%m%d-%H%M%S)
    set -g run ~/ps4-logs/run-$stamp
    mkdir -p $run; or fail "cannot create $run"
    set -g netlog $run/netconsole.log
    set -l serial $console_ip:$ADB_PORT

    # Netconsole: the kernel sends UDP to this PC from the moment it starts.
    python3 -c '
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("", int(sys.argv[2])))
with open(sys.argv[1], "ab", buffering=0) as f:
    while True:
        f.write(s.recv(65535))
' $netlog $NETCONSOLE_PORT &
    set -g listener $last_pid
    # Background jobs ignore Ctrl+C, so stop the receiver explicitly.
    function stop_listener --on-event fish_exit
        kill $listener 2>/dev/null
    end
    function stop_on_signal --on-signal INT --on-signal TERM --on-signal HUP
        kill $listener 2>/dev/null
        echo
        echo "Stopped. What was recorded so far is in $run"
        exit 130
    end
    sleep 1
    kill -0 $listener 2>/dev/null; or fail "cannot listen on UDP port $NETCONSOLE_PORT (is another capture running?)"

    begin
        echo "capture started: "(date)
        echo "console: $console_ip"
        echo "adb: "(adb version | head -n 1)
    end >$run/capture-info.txt
    adb_ start-server >/dev/null 2>&1

    echo "Recording netconsole to $netlog"
    echo
    echo "Now start the PS4 and send the payload."
    echo
    wait_for_adb $serial
    echo
    echo "Reproduce the fault now. Leave this window open."
    echo "If the console freezes: wait a minute, power it off, start it again with"
    echo "the payload, then come back here. The console keeps the frozen boot's logs."
    read -P "Press Enter when you are ready to collect the logs: " reply
    while not adb_ -s $serial shell true >/dev/null 2>&1
        echo "The console is not answering ADB."
        wait_for_adb $serial
    end
    pull_logs $serial $run
    adb_ disconnect $serial >/dev/null 2>&1
    adb_ kill-server >/dev/null 2>&1
    kill $listener 2>/dev/null
    echo "capture ended: "(date) >>$run/capture-info.txt
    pack $run
end

function cmd_ssd
    set -l part /dev/disk/by-partlabel/GBLOG
    test -b $part; or fail "no test SSD found. Connect it to this PC, wait a few seconds and try again."
    # Use the newest capture, so its netconsole.log goes into the same archive.
    set -l runs ~/ps4-logs/run-*
    set -l run $runs[-1]
    test -n "$run"; or set run ~/ps4-logs/run-(date +%Y%m%d-%H%M%S)
    mkdir -p $run/ssd-bootlog; or fail "cannot create $run"
    echo "Reading the logs from the SSD. Your PC may ask for your password."
    # Some desktops mount a connected drive by themselves.
    set -l mnt (findmnt -nlo TARGET (realpath $part))[1]
    set -l ours
    if test -z "$mnt"
        set ours yes
        set mnt (mktemp -d)
        sudo mount -o ro $part $mnt; or fail "could not read the SSD's log partition. Was it written with the test image?"
    end
    sudo tar -cf - -C $mnt . | tar -xf - -C $run/ssd-bootlog
    set -l codes $pipestatus
    test -n "$ours"; and sudo umount $mnt; and rmdir $mnt
    test "$codes" = "0 0"; or fail "the logs could not be copied from the SSD"
    count $run/ssd-bootlog/boot-* >/dev/null; or fail "the SSD has no saved boot logs: Android never got far enough to write any. Send netconsole.log from your newest folder in ~/ps4-logs instead."
    pack $run
end

switch "$argv[1]"
    case target
        cmd_target $argv[2]
    case capture
        cmd_capture $argv[2]
    case ssd
        cmd_ssd
    case '*'
        usage
end
