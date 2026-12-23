# ARM64 Binder qualification

> **Product 38 update (December 22, 2026)**: Digitalis `arm64-v8a` native bridge
> (`device/sony/ps4/native-bridge/`, `sepolicy/ps4_native_bridge.te`, and the three
> ABI/Binder patches in [Product 38](../../reproduce/product38/README.md)) is now
> integrated in the product and **physically validated** on PS4 Slim (Play Store
> `arm64-v8a` Minecraft Bedrock installed and ran smoothly with hardware-accelerated
> 3D rendering). The QEMU harness below remains useful for isolated Binder regression
> checks without hardware.

The VM test exercises the selected Android kernel's real Binder driver on an
isolated binderfs instance. It needs no host Binder device, root privileges,
network, console or SSD. Run it on Linux with QEMU x86-64, cpio, NDK r30
and a completed Android product output. The Ruby directory must contain
readable bin, lib64 and etc trees from recovery 17068098. The script checks
84 donor file hashes, including the 21 host proxies. Keep them outside Git.

```sh
export ANDROID_NDK_HOME=/path/to/android-ndk-r30
tools/arm64_binder/run.sh "$OUT/target/product/ps4" "$RUBY/system_a/system"
tools/arm64_binder/apk/build.sh "$ANDROID_BUILD_TOP" "$OUT" /tmp/binderprobe.apk
```

The VM boots a temporary initramfs and an AMD family 16h CPU model with
AVX2, BMI2, GFNI and other newer extensions masked. This approximates part
of Jaguar's instruction set. It cannot establish hardware performance.
The guest runs an x86-64 context manager and a dynamically linked
AArch64 client via Ruby's Berberis runner. Both require protocol v8 and
64-byte transaction headers. The client sends 0x80123456789abcde and
checks the reply equals that value plus seven. The transport test uses the Binder
driver directly. A separate local ping exercises the NDK proxy. The test
stages the host proxies' library dependencies in one temporary namespace.
It does not reproduce Android's linker isolation, ART or service manager.

## December 20 results

The Product 35 kernel beginning eadceea70c3b passed the dynamic test with
jaguar_isa=1 in the VM. The freestanding control crashed inside the translator
with SIGILL when the handler was disabled and passed when enabled.
The dynamic client required the correct guest linker paths and matched
host proxies. Without the proxies the runner aborted while resolving
__clone_for_fork. A separate static Bionic ARM64 executable still triggered
SIGSEGV with the proxies present. A standalone runner is insufficient
evidence to add an ABI to the product.

## App test

The APK contains only ARM64 native code. It uses the activity's window
attributes to obtain a system-owned application token, converts it with
AIBinder_fromJavaBinder, requires a remote endpoint and checks AIBinder_ping.
Builds use a fresh disposable signing key. Uninstall the previous probe
before installing a rebuild. On a development console with the correct
bridge loaded and ARM64 already enabled, run these commands.

```sh
adb install /tmp/binderprobe.apk
adb shell am start -W -n org.ps4.binderprobe/.Probe
adb logcat -d -s Ps4BinderProbe:I
```

Require a new "PASS ARM64 JNI remote Binder ping" from that process,
and inspect the selected ABI, bridge mappings and crash logs. A null
token, failed conversion and local endpoint return -10001, -10002 and
-10003 respectively. The APK has built and passed signature and ABI
inspection. It has not run on the PS4. Neither test establishes graphics,
Play catalog availability or compatibility with 32-bit ARM.
