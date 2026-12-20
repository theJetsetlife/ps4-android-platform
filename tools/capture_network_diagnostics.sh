#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 || ( $# -eq 2 && $2 != --enable-wifi ) ]]; then
    echo "usage: $0 ADB_SERIAL_OR_IP:PORT [--enable-wifi]" >&2
    exit 2
fi

serial=$1
enable_wifi=${2:-}
log_dir=${PS4_NETWORK_LOG_DIR:-"$HOME/.local/state/ps4-android/network"}
mkdir -p "$log_dir"
chmod 700 "$log_dir"
timestamp=$(date -u +%Y%m%dT%H%M%SZ)
output="$log_dir/ps4-network-$timestamp.log"
umask 077

adb connect "$serial" || true
adb -s "$serial" wait-for-device

capture() {
    local label=$1
    shift
    {
        printf '\n===== %s =====\n' "$label"
        "$@" || printf '[command failed: %s]\n' "$*"
    } >>"$output" 2>&1
}

printf 'PS4 Ethernet and Internet diagnostics\nUTC: %s\nDevice: %s\n' \
    "$timestamp" "$serial" >"$output"
capture "Android build and network properties" adb -s "$serial" shell getprop
capture "network interfaces and driver-visible link state" \
    adb -s "$serial" shell ip -details link show
capture "eth0 link" adb -s "$serial" shell ip -details link show dev eth0
capture "eth0 IPv4 addresses" adb -s "$serial" shell ip -4 addr show dev eth0
capture "all IPv4 routes" adb -s "$serial" shell ip -4 route show table all
capture "policy routing rules" adb -s "$serial" shell ip rule show
capture "neighbor table" adb -s "$serial" shell ip neigh show dev eth0
capture "kernel route table" adb -s "$serial" shell cat /proc/net/route
capture "Ethernet service state" adb -s "$serial" shell dumpsys ethernet
capture "Wi-Fi interface property" adb -s "$serial" shell getprop wifi.interface
capture "Wi-Fi service and scan state" adb -s "$serial" shell dumpsys wifi
capture "wificond init state" adb -s "$serial" shell getprop init.svc.wificond
capture "wpa_supplicant init state" adb -s "$serial" shell getprop init.svc.wpa_supplicant
capture "wireless processes" adb -s "$serial" shell ps -A
capture "Bluetooth adapter and pairing state" adb -s "$serial" shell dumpsys bluetooth_manager
capture "battery and power state" adb -s "$serial" shell dumpsys battery
capture "input devices" adb -s "$serial" shell dumpsys input
if [[ $enable_wifi == --enable-wifi ]]; then
    capture "SDIO driver bindings" adb -s "$serial" shell 'ls -l /sys/bus/sdio/devices/*/driver'
    capture "MT7668 calibration file metadata" adb -s "$serial" shell \
        stat /data/nvram/APCFG/APRDEB/WIFI
    capture "cached results before enabling Wi-Fi" adb -s "$serial" shell cmd wifi list-scan-results
    capture "request Wi-Fi enable" adb -s "$serial" shell svc wifi enable
    sleep 8
    capture "Wi-Fi adapter status" adb -s "$serial" shell cmd wifi status
    capture "request Wi-Fi scan" adb -s "$serial" shell cmd wifi start-scan
    sleep 10
    capture "scan results including age" adb -s "$serial" shell cmd wifi list-scan-results
    capture "kernel radio messages" adb -s "$serial" shell \
        'dmesg | grep -iE "mt7668|wlan|cfg80211|nvram|sdio|bluetooth|hci0"'
    capture "Wi-Fi state after enable request" adb -s "$serial" shell dumpsys wifi
    capture "wlan0 link after enable request" \
        adb -s "$serial" shell ip -details link show dev wlan0
    capture "wlan0 addresses after enable request" \
        adb -s "$serial" shell ip addr show dev wlan0
fi
capture "ConnectivityService state" adb -s "$serial" shell dumpsys connectivity
capture "NetworkStack state" adb -s "$serial" shell dumpsys network_stack
capture "recent Android logs" adb -s "$serial" logcat -b all -d -v threadtime -t 10000

chmod 600 "$output"
printf 'Saved diagnostic capture to %s\n' "$output"
