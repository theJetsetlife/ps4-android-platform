# Capture PS4 kernel and Android logs with netconsole + ADB

This guide configures a Product 38 development image and its current
`googlebook-loader.elf` payload so one wired host captures both Linux kernel
messages and Android logs from the same boot. It explains how
to build the matching image and diagnostic payload, prepare the host, start
both captures before boot, and interpret what arrives.

Netconsole starts at kernel boot and can report failures before Android is
available. ADB connects when Android's authenticated `adbd` service is
running. Keep the UDP receiver and ADB wait/logcat process running together
for the entire boot.

ADB is optional. A developer can capture kernel netconsole without any ADB
key or Android image rebuild. `eng` and `userdebug` images use unauthenticated
TCP ADB by default so no private host key has to be shared during bring-up.
`user` images require authenticated TCP ADB: the image trusts a
public key whose matching private key stays with the developer. Never give a
developer your private ADB key. If neither mode is needed, follow the
netconsole steps and skip the ADB-specific steps below.

For a remote tester who should only run one script and send back one archive,
use the [tester guide](BOOT-LOG-TESTER-GUIDE.md) instead.

## R5 release capture

Download the matching `googlebook-loader.elf` and `receive_netconsole.py`.
Run `python3 receive_netconsole.py --self-test` to check local multicast.
Start `python3 receive_netconsole.py`, select Ethernet if prompted, and
wait for **Listening**. On Windows use `py -3` in place of `python3`.
The receiver displays live messages and saves a new timestamped log.
Press Ctrl+C after the test to see the packet count and file path.

The standard loader sends to multicast group `239.255.66.66` on UDP 6666
when the console has a wired IPv4 address. The destination MAC is
`01:00:5e:7f:42:42`. Start the [release receiver](../FLASHING-README.md#capture-kernel-logs)
before boot. An ordinary unicast listener does not join the group. Keep the
receiver open while waiting for authorized ADB in a separate terminal.
The R5 release build sets `PS4_ADB_AUTH_REQUIRED=true` and embeds no personal
host key. The private builds below have different defaults.

## Current boot path

Product 38 uses `ps4-abl` from the ELF payload to verify and boot Android's
`boot` and `init_boot` partitions. The current path does not read the old
`EFI-SYSTEM/bootargs.txt` file. For a private unicast target, build the development ELF with the receiver
address described below. See [boot integration](BOOT-INTEGRATION.md) for the boot path.

The development ELF reads the console's active Orbis IPv4 address and
netmask, then adds early `ip=` and `netconsole=` arguments to the Linux boot
command line. Android uses the same wired interface (`eth0`). The receiver's
address and MAC are compiled into the diagnostic ELF; the console address is
detected when the ELF runs.

There are two roles:

- **Image maintainer:** stages the tester's public ADB key and builds and
  verifies the full Android image.
- **Tester or maintainer:** builds or receives the matching diagnostic ELF,
  starts both host captures, and only then starts the test boot.

## Replace these placeholders locally

Every `REPLACE_WITH_*` value is a placeholder. Substitute real values in
local shell commands only. Do not commit personal addresses, MAC addresses,
ADB keys, or per-console identifiers.

| Placeholder | Meaning |
| --- | --- |
| `REPLACE_WITH_CONSOLE_IP` | Stable Orbis IPv4 address used during this test |
| `REPLACE_WITH_NETMASK` | Netmask Orbis has assigned to the wired interface |
| `REPLACE_WITH_RECEIVER_IP` | IPv4 address of the capture host's wired interface |
| `REPLACE_WITH_RECEIVER_MAC` | MAC address of that same host interface |
| `REPLACE_WITH_TESTER_PUBLIC_KEY` | Local path to the tester's `adbkey.pub` |
| `REPLACE_WITH_PS4_PAYLOAD_SDK` | Local path to the PS4 payload SDK used by `make` |
| `REPLACE_WITH_PLATFORM_REPO` | Checkout containing this repository's `tools/` directory |
| `REPLACE_WITH_ANDROID_NDK_R30` | Installed Android NDK `30.0.16248370` directory |
| `REPLACE_WITH_BUILD_WORKSPACE` | New, nonexistent directory for this replay |
| `REPLACE_WITH_RUBY_TREE` | Extracted Ruby 17068098 source tree |
| `REPLACE_WITH_FIRMWARE_ROOT` | Local firmware tree matching the Product 38 hash list |

## 1. Set up the wired network

On the capture host, identify the wired interface and its IPv4 address and
MAC address:

```sh
ip -brief -4 address
ip -brief link
```

Connect the host and PS4 to the same wired LAN for the test. The host must
have a stable IPv4 address. Use a DHCP reservation or a static Orbis network
configuration so the console gets a known address and netmask. Confirm the
Orbis side has a working wired IPv4 connection before launching the ELF.
The payload detects the address and mask already assigned by Orbis; it does
not configure the Orbis network itself.

The target passed to `NETCONSOLE` is the **capture host** destination in
`port@IPv4/MAC` form. The payload sets the console source to UDP port `6665`
and sends to the destination port supplied here, normally `6666`. Use the
host MAC for the wired interface on the same LAN. If the receiver is on a
different subnet, the destination MAC may need to be the next-hop router;
keep both systems on the same subnet for the first test.

## 2. Optional: prepare a developer-owned ADB key

This section is only for a developer who is meant to use ADB and controls the
matching private key. Run it on that developer's capture host. It creates a
separate key so their normal Android key remains untouched. The image
maintainer does not create or distribute the developer's private key.
`adb keygen FILE` writes the private key to `FILE` and its public key to
`FILE.pub`.

```sh
umask 077
TEST_KEY_DIR="$HOME/.android/ps4-debug"
TEST_KEY="$TEST_KEY_DIR/adbkey"
mkdir -p "$TEST_KEY_DIR"

if [ ! -s "$TEST_KEY" ]; then
    adb keygen "$TEST_KEY"
fi

test -s "$TEST_KEY"
test -s "$TEST_KEY.pub"
chmod 0600 "$TEST_KEY"
```

If the developer is authorized for ADB, give the image maintainer **only**
`adbkey.pub`. Keep `adbkey` on the developer's host. Never send or commit the
private key. If no new developer keys are being provisioned, skip Sections 2
and 3 and use netconsole-only capture.

## 3. Configure ADB authentication for the tester

The eng image requires ADB authentication and sets `adbd` to TCP port `5555`.
The console has no host-approval UI, so the tester's public key must already
be in the image. If the key is absent or mismatched, the host will report
`unauthorized`; there is no approval prompt to accept on the console.

If the image already contains the developer's public key, no Android image
rebuild is needed. The diagnostic ELF build in the next section is separate
and only needs rebuilding when its receiver IP or MAC changes.

If the image does not contain a public key for a developer who should use
ADB, add that developer-owned public key to an existing verified Product 38
AOSP build tree and rebuild the image targets. This is an incremental Android
build; it does not require replaying the whole source checkout or rebuilding
the Linux kernel. From the AOSP root, keep the public key local and outside
Git, then export `PS4_ADB_KEYS` before lunch:

```sh
TESTER_ADB_PUBLIC_KEY="REPLACE_WITH_TESTER_PUBLIC_KEY"
install -D -m 0644 "$TESTER_ADB_PUBLIC_KEY" device/sony/ps4/adbkey.pub
export PS4_ADB_KEYS=device/sony/ps4/adbkey.pub

source build/envsetup.sh
lunch ps4_android-cp2a-eng
m -j6 selinux_policy check-vintf-all bootimage initbootimage systemimage \
    vbmetaimage superimage userdataimage fastboot_info
```

Package and verify the resulting image with the existing build's procedure.
Use the full [incremental image build instructions](../BUILDING.md#incremental-image-build)
and run `tools/verify_product.py` with `--expected-adb-key` as shown in
[BUILDING.md](../BUILDING.md#development-ssd-with-authenticated-tcp-adb).
If several testers need access, include each tester's public-key line in the
image's ADB key input before building.

### Private engineering image without host-key authentication

When the console and capture host are on a trusted, isolated lab network, an
`eng` image deliberately disables ADB host-key authentication. This keeps every
private ADB key off the image and avoids an authorization prompt that the PS4
cannot display. It is a build-time policy, not an `adb` command or a runtime
property override:

```sh
unset PS4_ADB_KEYS

source build/envsetup.sh
lunch ps4_android-cp2a-eng

# Confirm the product variables before spending time on the image build.
get_build_var PRODUCT_SYSTEM_PROPERTIES | tr ' ' '\n' |
    grep -E '^(ro\.adb\.secure=0|service\.adb\.tcp\.port=5555)$'

m -j6 selinux_policy check-vintf-all bootimage initbootimage systemimage \
    vbmetaimage superimage userdataimage fastboot_info
```

The build must fail if `PS4_ADB_AUTH_REQUIRED=false` is paired with the `user`
variant. After flashing an `eng` image, do **not** set
`ADB_VENDOR_KEYS`; `adb connect REPLACE_WITH_CONSOLE_IP:5555` should become
`device` without an `unauthorized` state. Keep port `5555` on the private LAN
only. Do not publish this image or expose that port to an untrusted network.
For a shared or distributed build, select `user`, or export
`PS4_ADB_AUTH_REQUIRED=true`, and use the authenticated-key procedure above.

For an independent clean-source replay, the Product 38 wrapper also accepts
the public key as a local input. It stages the key into its fresh Android
checkout as `device/sony/ps4/adbkey.pub`, then builds the full image. This
replay is useful for reproducing the entire build; it is not required just to
add a tester key to an existing build tree. Review the
[replay prerequisites and inputs](../reproduce/README.md#inputs) first.

```sh
set -eo pipefail
export ANDROID_NDK_HOME="REPLACE_WITH_ANDROID_NDK_R30"
export PS4_REPLAY_ADB_PUBLIC_KEY="REPLACE_WITH_TESTER_PUBLIC_KEY"
WORK="REPLACE_WITH_BUILD_WORKSPACE"
RUBY="REPLACE_WITH_RUBY_TREE"
FIRMWARE="REPLACE_WITH_FIRMWARE_ROOT"

./reproduce/build.sh 38 "$WORK" "$RUBY" "$FIRMWARE" 2>&1 | tee "$WORK.log"
```

The replay wrapper requires the platform checkout to be clean, the build
workspace to be new, the pinned NDK and host prerequisites, Ruby inputs, and
firmware matching all hashes in `reproduce/product35/firmware.sha256`. The
public key stays outside Git and the wrapper records the platform revision,
kernel input, build log, and package hashes. An updater-only build does not
install a new ADB key into Android.

Verify the complete replay and the exact tester key before handing off the
image:

```sh
python3 -B reproduce/check.py --aosp "$WORK/android" --ack "$WORK/ack"
PS4_KERNEL_SHA256=$(sha256sum "$WORK/kernel/out/arch/x86/boot/bzImage" | awk '{print $1}')
python3 -B tools/verify_product.py \
  "$WORK/android" "$WORK/android/out-ps4" "$PS4_KERNEL_SHA256" \
  --expected-adb-key "$PS4_REPLAY_ADB_PUBLIC_KEY"
cat "$WORK/package/sha256.json"
```

The verifier fails if the expected key is not selected. The product installs
the authorized key under `/system/product/etc/security/adb_keys`. Keep ADB
authentication enabled; fix the image key input if the tester gets
`unauthorized`.

## 4. Build the matching diagnostic ELF

The tracked Linux 7.3 kernel config enables `CONFIG_NETCONSOLE=y`,
`CONFIG_NETCONSOLE_DYNAMIC=y`, and `CONFIG_NETPOLL=y`. Confirm the kernel
selected for the image was built from the intended verified inputs. A
tracked config by itself does not prove the contents of an unrelated kernel
prebuilt.

Build the ELF from the repository source with the capture host's receiver
IPv4 and wired MAC. `NETCONSOLE` is the destination only; the payload adds
the `netconsole=` prefix and the console's live source address. The loader relinks on each make invocation. Pass `NETCONSOLE=` to disable output.

```sh
PS4_PAYLOAD_SDK="REPLACE_WITH_PS4_PAYLOAD_SDK"
RECEIVER_IP="REPLACE_WITH_RECEIVER_IP"
RECEIVER_MAC="REPLACE_WITH_RECEIVER_MAC"

make -C payload/googlebook-loader-elf clean
make -C payload/googlebook-loader-elf \
  PS4_PAYLOAD_SDK="$PS4_PAYLOAD_SDK" \
  NETCONSOLE="6666@$RECEIVER_IP/$RECEIVER_MAC"

cd payload/googlebook-loader-elf
sha256sum -c build/googlebook-loader.elf.sha256
```

Record the repository commit, SDK/toolchain version, receiver IP/MAC, and
ELF SHA-256 with the test results. The built file is
`payload/googlebook-loader-elf/build/googlebook-loader.elf`. Build details
and the supported send methods are in the
[payload README](../payload/googlebook-loader-elf/README.md).

The payload detects the console's current non-loopback IPv4 address and
netmask in Orbis. It passes Linux an early static `ip=` argument with DHCP
waiting disabled, plus netconsole arguments equivalent to:

```text
netconsole=6665@REPLACE_WITH_CONSOLE_IP/eth0,6666@REPLACE_WITH_RECEIVER_IP/REPLACE_WITH_RECEIVER_MAC
ip=REPLACE_WITH_CONSOLE_IP::0.0.0.0:REPLACE_WITH_NETMASK::eth0:off
```

These lines illustrate the generated arguments; the payload fills in the
console IP and netmask at runtime. A same-subnet LAN works without a gateway.
The host must be reachable at the compiled receiver address, and the
receiver MAC must belong to the selected host interface.

## 5. Start both host captures before boot

Install Android platform-tools (`adb`) and `socat` on the capture host:

```sh
adb version
socat -V
```

Allow inbound UDP port `6666` from the PS4 on the private wired interface.
Keep the test on a trusted local network; do not forward the ADB or
netconsole ports from the public Internet. Netconsole is unauthenticated UDP
and can drop packets.

Create a private directory for the run:

```sh
umask 077
RUN_DIR="$HOME/ps4-captures/run-001"
mkdir -p "$RUN_DIR"
date --iso-8601=seconds | tee "$RUN_DIR/capture-start.txt"
```

The terminals below may be separate shells. Set `RUN_DIR` in each one as
shown so both logs land in the same directory.

### Terminal 1: start the UDP receiver

For the release loader use the Python multicast receiver above. The commands
below apply to a custom unicast loader.

Start this first and leave it running:

```sh
RUN_DIR="$HOME/ps4-captures/run-001"
mkdir -p "$RUN_DIR"
socat -u UDP-RECV:6666,reuseaddr - | tee -a "$RUN_DIR/netconsole.log"
```

If `socat` is unavailable, a BSD-style netcat can listen instead:

```sh
nc -u -l 6666 | tee -a "$RUN_DIR/netconsole.log"
```

### Terminal 2: wait for ADB and save logcat

For the normal authenticated image, use the private key matching the public
key included in the image. Set `ADB_VENDOR_KEYS` **before** starting this
dedicated local ADB server. The separate server port keeps this test key away
from the host's default ADB server:

```sh
RUN_DIR="$HOME/ps4-captures/run-001"
mkdir -p "$RUN_DIR"
TEST_KEY="$HOME/.android/ps4-debug/adbkey"
export ADB_VENDOR_KEYS="$TEST_KEY"
ADB_SERVER_PORT=5038
PS4_IP="REPLACE_WITH_CONSOLE_IP"
ADB_SERIAL="$PS4_IP:5555"

adb -P "$ADB_SERVER_PORT" start-server
```

For an `eng` image, use the same commands but omit the key entirely:

```sh
unset ADB_VENDOR_KEYS
ADB_SERVER_PORT=5038
PS4_IP="REPLACE_WITH_CONSOLE_IP"
ADB_SERIAL="$PS4_IP:5555"
adb -P "$ADB_SERVER_PORT" start-server
```

The polling loop below is identical in both modes. In an `eng` no-auth mode an
`unauthorized` result indicates that the running image is not the no-auth
image that was intended, so stop and identify the booted build before
continuing.

Start this loop and leave it running. It keeps trying while the console is
still booting. Once authenticated ADB appears, it switches to continuous
logcat capture:

```sh
while :; do
    adb -P "$ADB_SERVER_PORT" connect "$ADB_SERIAL" >/dev/null 2>&1 || true
    STATE=$(adb -P "$ADB_SERVER_PORT" devices |
        awk -v serial="$ADB_SERIAL" '$1 == serial { print $2; exit }')

    if [ "$STATE" = "device" ]; then
        break
    fi
    if [ "$STATE" = "unauthorized" ]; then
        echo "ADB key is not authorized by this image; stop and fix the image key input." >&2
        exit 1
    fi
    sleep 1
done

adb -P "$ADB_SERVER_PORT" -s "$ADB_SERIAL" \
    logcat -b all -v monotonic | tee -a "$RUN_DIR/adb-logcat.log"
```

Use another unused local ADB server port if `5038` is occupied. The `-P`
value is the local ADB server port on the capture host. The console's
`adbd` transport remains TCP port `5555`. Do not run `adb tcpip`; the eng
image configures the listener at boot.

### Start the test boot

Start the boot only after Terminal 1 is receiving. If the developer has an
authorized ADB key, also wait until Terminal 2 is running. Keep the active
captures open together. In netconsole-only mode, skip Terminal 2 and start
the matching diagnostic ELF using the project's existing nexHEN loader
procedure. For the `elfldr` TCP listener on port `9021`, the payload README
gives this send form:

```sh
PLATFORM_REPO="REPLACE_WITH_PLATFORM_REPO"
cd "$PLATFORM_REPO"
PS4_IP="REPLACE_WITH_CONSOLE_IP"
nc -q0 "$PS4_IP" 9021 < payload/googlebook-loader-elf/build/googlebook-loader.elf
```

The receiver's UDP address and MAC are embedded in this ELF. Use the same
host interface and address that Terminal 1 is listening on. Do not start the
payload before both capture processes are ready.

When the operator ends the run, stop each logger with Ctrl+C. Keep both logs,
the Android image identity, kernel identity, payload hash, and network
interface details together under the same run ID. Review logs for account,
serial, or other identifying data before sharing them publicly.

## 6. Confirm boot state and interpret the logs

After ADB connects, record the image identity, kernel release, slot, and
Android boot-complete property:

```sh
adb -P "$ADB_SERVER_PORT" -s "$ADB_SERIAL" shell getprop ro.build.fingerprint
adb -P "$ADB_SERVER_PORT" -s "$ADB_SERIAL" shell uname -r
adb -P "$ADB_SERVER_PORT" -s "$ADB_SERIAL" shell getprop ro.boot.slot_suffix
adb -P "$ADB_SERVER_PORT" -s "$ADB_SERIAL" shell getprop sys.boot_completed
```

An ADB connection proves that `adbd` is available; `sys.boot_completed=1`
confirms Android reported its boot complete. Interpret both streams together:

| Observation | Meaning and next check |
| --- | --- |
| Netconsole arrives, then ADB connects | The kernel and Android's ADB service ran. Check `sys.boot_completed` to confirm framework boot completion. |
| Netconsole arrives, ADB never connects | Linux ran far enough to log. Check whether Android reached `adbd`, the image contains the matching public key, TCP port `5555` is reachable, and the console IP matches the Orbis address detected by the payload. |
| ADB connects, netconsole is empty | Android reached `adbd`. Check the exact kernel's netconsole/netpoll config, ELF receiver IP/MAC, Orbis Ethernet address, host firewall, and that this diagnostic ELF was used. |
| Neither stream arrives | Check physical link, Orbis IPv4 configuration, subnet/VLAN, host interface, receiver address, and whether the test boot used the matching ELF. Empty captures alone do not prove the kernel failed to boot. |
| ADB says `unauthorized` | The image did not authorize the private key used by this host. Compare the public key supplied to the image build with the matching local private key, then rebuild and verify the image. |

Netconsole is the kernel timeline, including failures before Android starts.
Logcat is the Android userspace timeline after authenticated ADB becomes
available. A missing logcat file before ADB connects is expected; the
netconsole receiver should already be recording.

## Source references

- [Product 38 build and ADB key verification](../BUILDING.md)
- [PS4 product ADB properties](../device/sony/ps4/ps4_android.mk)
- [ELF payload build and send instructions](../payload/googlebook-loader-elf/README.md)
- [Payload implementation of early network arguments](../payload/ps4-abl/platform/orbis/abl_orbis.c)
- [Current boot integration](BOOT-INTEGRATION.md)
