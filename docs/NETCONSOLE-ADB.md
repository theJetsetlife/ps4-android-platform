# Capture PS4 netconsole and ADB logs together

This guide records early Linux kernel messages and Android userspace logs in
parallel. Netconsole carries kernel `printk` messages over UDP. ADB `logcat`
records Android logs after `adbd` becomes reachable. Neither stream replaces
the other.

This guide covers the receiving host and log capture. It assumes the test
kernel already has netconsole built in and the diagnostic boot configuration
already supplies the netconsole and Ethernet address arguments. It does not
change boot media, ADB authentication, or reboot behavior.

## Replace these values locally

The strings below are placeholders, not usable addresses. Replace each on the
capture host; do not commit or post the replacement values publicly.

| Placeholder | Replace with | Find it on |
| --- | --- | --- |
| `REPLACE_WITH_CONSOLE_IP` | PS4 wired Ethernet IPv4 address | The console's existing Orbis network configuration or the router's DHCP lease list |
| `REPLACE_WITH_RECEIVER_IP` | IPv4 address of the host receiving UDP | The host's wired interface |
| `REPLACE_WITH_RECEIVER_MAC` | MAC address of that same host interface | The host's wired interface |

On a Linux capture host, `ip -brief -4 address` shows interface addresses and
`ip -brief link` shows interface names and MAC addresses. Use the wired
interface on the same LAN as the PS4. If the receiver is across a router, the
netconsole destination MAC may need to be the local gateway's MAC instead.

## Check the test image first

The kernel command-line format is:

```text
netconsole=6665@REPLACE_WITH_CONSOLE_IP/eth0,6666@REPLACE_WITH_RECEIVER_IP/REPLACE_WITH_RECEIVER_MAC
```

The PS4 sends UDP from port `6665` to the host's UDP port `6666`. The test
kernel must include `CONFIG_NETCONSOLE=y` and `CONFIG_NETPOLL=y`; the boot
configuration must also bring up `eth0` with an address before Android's
network services start. The normal release image may not contain diagnostic
netconsole settings. Confirm the exact image and its boot arguments before a
test. A missing UDP stream does not prove that Linux failed to boot: netconsole
starts only after the network driver is usable and UDP messages can be lost.

The tracked Linux 7.3 config enables netconsole and netpoll, but that config
does not prove that an unrelated or unqualified prebuilt kernel contains those
options. Check the exact image or its reproducible build configuration.

## Start both captures before boot

Use one host for the UDP receiver and ADB. Connect its wired interface and the
PS4's Ethernet port to the same trusted LAN. Keep the host awake and allow
inbound UDP port `6666` on that private interface if its firewall blocks it.

### Terminal 1: start netconsole capture

Run this first and leave it running:

```sh
mkdir -p "$HOME/ps4-captures/run-001"
cd "$HOME/ps4-captures/run-001"
socat -u UDP-RECV:6666,reuseaddr - | tee -a netconsole.log
```

If `socat` is unavailable, a BSD-style netcat can listen with:

```sh
nc -u -l 6666 | tee -a netconsole.log
```

### Terminal 2: wait for ADB and save logcat

Replace `REPLACE_WITH_CONSOLE_IP` with the same PS4 Ethernet address from the
table above. This loop reconnects until the console's TCP ADB transport is
available, then keeps `logcat` running:

```sh
PS4_IP='REPLACE_WITH_CONSOLE_IP'
ADB_SERIAL="${PS4_IP}:5555"

while :; do
    adb connect "$ADB_SERIAL" >/dev/null 2>&1 || true
    ADB_STATE=$(adb -s "$ADB_SERIAL" get-state 2>/dev/null || true)
    if [ "$ADB_STATE" = "device" ]; then
        break
    fi
    sleep 1
done

adb -s "$ADB_SERIAL" logcat -b all -v monotonic | tee -a "$HOME/ps4-captures/run-001/adb-logcat.log"
```

If ADB reports `unauthorized`, the capture host's public key is not authorized
by that test image. Use an already-authorized development host; do not share a
private ADB key. For a USB ADB transport, use `adb wait-for-device` and omit
`adb connect` and the TCP serial.

### Start the boot test

Only after Terminal 1 is listening and Terminal 2 is waiting, start the
authorized boot test. Keep both terminals running together. Netconsole records
messages before ADB is available; logcat starts as soon as ADB connects. If the
screen stays blank but ADB connects, preserve both streams and the HDMI capture
video so kernel, Android, and display timing can be compared.

When the test ends, stop each logger with Ctrl+C. Keep the raw files local.
Before sharing excerpts, remove local IP and MAC addresses, serials, account
data, keys, and unrelated user content. Do not post a full flash dump or raw
device diagnostic archive publicly.

## Read the result

| Observation | What it narrows down |
| --- | --- |
| Netconsole and ADB both connect; HDMI remains blank | Linux and Android reached userspace; continue investigating the display bridge, encoder, and Composer path. This alone does not confirm a particular register value. |
| Netconsole logs stop before Android and ADB never connects | Inspect the last kernel lines for a driver, init, storage, or kexec handoff failure. |
| ADB connects but netconsole is empty | Check the exact kernel config and boot arguments, then the receiver IP/MAC, Ethernet interface, and host firewall. |
| Neither stream appears | Check the Ethernet link and addresses first. The result alone cannot distinguish an early boot failure from an incorrectly configured capture path. |

For a display-register A/B test, record the exact kernel SHA-256 and change only
one register value between images. Keep a separate HDMI capture for each run.

## Limits

Netconsole is UDP: it has no delivery guarantee, encryption, or authentication.
Use a trusted private LAN and do not expose the receiver port to the public
Internet. Kernel messages can contain device and network details, so review and
sanitize logs before sharing them.

If no second host is available, netconsole cannot be received. ADB can still
capture Android logs after it starts, but it cannot replace early kernel
output. A local pstore/ramoops file is only an alternative when the exact
kernel and reserved-memory configuration have both been verified.

See the [Linux kernel netconsole documentation](https://docs.kernel.org/networking/netconsole.html)
for the complete command-line format and transport limits.
