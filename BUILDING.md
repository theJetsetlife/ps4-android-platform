# PS4 Android build and validation

For a new build start with the [replay wrapper](reproduce/README.md) using
target `38` ([Product 38](reproduce/product38/README.md)).
For existing work check [job ownership](#nvme-resume) and the
[latest module and image](docs/HANDOFF.md). Earlier product sections
describe the original investigations.

## Product 38

Use [reproduce/product38/README.md](reproduce/product38/README.md) and
`./reproduce/build.sh 38 "$work" "$ruby" "$fw"`.

Key build requirements learned during Product 38 bring-up:

- **Explicit `OUT_DIR=out-ps4` inside `bwrap`**: Never build into the AOSP
  root's `out` symlink. Always map NVMe build storage to `out-ps4`.
- **Relative `PS4_ADB_KEYS`**: Soong rejects absolute paths outside the AOSP
  source tree. Stage your local public key (outside Git) at a relative path
  such as `vendor/sony/ps4/adb_keys` and export `PS4_ADB_KEYS=vendor/sony/ps4/adb_keys`
  (installs to `/system/product/etc/security/adb_keys`).
- **Avoid `metalava` OOM on framework edits**: When modifying `frameworks/base`
  or `systemfeatures`, use `m -j2` instead of `-j4`/`-j6` so four concurrent
  `metalava` JVMs (~14 GiB RSS each) do not trip `systemd-oomd` (`exit 143`).
  Incremental `sepolicy` / `VmTerminalApp` / image-only repacks run safely at `-j4`.
- **Linux 7.3.0 kernel rebuild**: Build from base commit
  `d43da64c7ce678a14384409d1625556551df93d1` + the 5 ordered patches in
  [patches/kernel/README.md](patches/kernel/README.md) +
  `device/sony/ps4/kernel/ps4-mainline-7.3.config` using Android clang `r596125`:

```bash
PATH="$ANDROID_BUILD_TOP/prebuilts/clang/host/linux-x86/clang-r596125/bin:$PATH" \
  make -C "$KERNEL_SRC" O="$KERNEL_OUT" ARCH=x86_64 LLVM=1 LLVM_IAS=1 -j2 bzImage
```

## Product 36

Use the [desktop replay instructions](reproduce/product36/README.md).
They add a checked framework patch between the Product 35 source replay
and board staging. Preserve the existing NVMe job and run the packed
resource check on the resulting image.

## Product 35

For a new checkout, follow the [source replay guide](reproduce/product35/README.md).
It reconstructs the pinned manifest, replays the cumulative Android and ACK
changes, stages the Ruby inputs and checks the packed desktop resources.
Use the individual patches below for historical review. Applying them again
to the replayed source can duplicate changes. Preserve active build outputs.

## Historical desktop candidate after Product 29

Product 29 booted on the Slim. For the follow-up build, use its verified
diagnostic bzImage as a separate kernel input. The digest is recorded in
[the handoff](docs/HISTORY.md#product-29-desktop-and-radio-evidence).
Apply the [release ART, Shell and SystemUI patches](patches/android17/README.md) and
sync the device overlay as well as BoardConfig.mk and ps4_android.mk.
The product needs `handheld_product.mk` for standard apps and their user
policy. Skip the intermediate image that omitted this layer.

Check the packed system model in `system/build.prop`, desktop characteristics
in `system/product/etc/build.prop` and density in `system/vendor/build.prop`.
After the host checks, verify the foreground user's apps on the console.

## Product 28 build history · 19 December

The incremental `m -j6 droid` target completed successfully in 56m59s
(2,408 Ninja steps). The final image-target pass completed in 13m12s overall;
its Ninja phase took 3m01s and ran 31 incremental actions. It packaged the
adapted 60 fps Ruby Googlebook animation and regenerated `system.img`,
`vbmeta.img` and `super.img`. The packed-product verifier passed, as did all
121 host tests with the pinned kernel source and product output configured.
Two earlier image attempts omitted `OUT_DIR=out-ps4` and resolved the preserved default
`out` symlink instead; they failed before touching the NVMe product outputs.
The successful pass explicitly mapped the NVMe tree and bind-mounted the legacy
output read-only.
Product 28 lost HDMI signal during the first boot attempt. The receiver saw
no kernel messages. The subsequent test used a [diagnostic kernel](docs/HISTORY.md#product-28-diagnostic)
that schedules AMDGPU registration after netconsole.

Review the completed build log with:

```sh
tail -n 30 "$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/product28-keys.log"
```

The successful pass reused the compiled no-SAMU kernel and rebuilt only the
image targets after syncing the product rule and animation asset into AOSP.
The earlier mistaken launches triggered `installclean` in the preserved legacy
output and then failed at the missing staged-kernel dependency. The successful
pass used the verified NVMe output mapping and read-only legacy binds. The
[handoff](docs/HANDOFF.md#current-checkpoint) records the exact commands,
output mapping, offline findings and validation.

## NVMe resume

The [current checkpoint](docs/HANDOFF.md#current-checkpoint) records the
checkout, hashes and completed stages. The product uses a relative output
path. An absolute output path caused Siso v1.5.8 to lose header dependencies.
The [reproduction](tools/siso/deps_abs_vs_rel.sh) and
[diagnosis](docs/HISTORY.md#every-build-recompiles-from-zero-root-cause-2026-12-17)
explain the one-time recompilation. The previous HDD output is preserved.

```bash
work="$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work"
nv="$HOME/Documents/Codex/ps4-native-06a5fc8/out"
top=/mnt/boot28/cleanroom/android17-full
ls -lt "$work"/product*.log | head
ps -C rsync,soong_ui,soong_build,ckati,siso,ninja -o pid,ppid,stat,etime,time,comm
tail -n 15 "$work/boot27/product-no-samu-droid.log"
for pid in $(pgrep -x soong_ui); do
  stat -Lc '%d:%i %n' "$nv" "/proc/$pid/root$top/out-ps4"
done
```

The two device and inode pairs must match. The current build runs inside a
mapped `bwrap`; its AOSP `out-ps4` view is the NVMe directory. The log is
specific to this attempt, so inspect its final exit status instead of looking
for the old `Resume product build exit 0` marker. The original full build and
Product 13 wrapper are historical. Those wrappers and output directories are
local to the development host. The pre-migration Mesa cache is preserved in
`$work/before/ps4-mesa`; the product9 logs remain under
`$HOME/Documents/Codex/2026-12-15/updated-and-pushed-to-the-canonical/work`.
On failure, fix the first failed action and resume only the affected stage
and subsequent stages. Do not clean or run a competing graph.

### Watch the active build

```sh
tail -n 30 -F "$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/boot27/product-no-samu-droid.log"
```

Ctrl+C stops this viewer. The build keeps running. Soong prerequisites,
Meson, prebuilt ELF validation and `droid` each have their own counters.
A successful stage can be followed by a new counter starting at zero.

During a quiet stretch, watch the process CPU time alongside the log.
On 18 December the two Soong graph passes ran for 6m15s and 6m23s.
Progress can continue with no new terminal output while the graph is
being generated. CPU time is cumulative across threads.

```sh
watch -n 2 'ps -C soong_build,soong_ui,ckati,siso,clang++-real -o comm,etime,time,%cpu,rss'
```

If both CPU time and output stay flat, check disk activity, free space,
the current process holding the output lock and the latest entries in
`$nv/soong.log` and `$nv/error.log` before considering a restart.

The image-completion pass is separate from `droid` and reuses the same
incremental output tree. Its current targets and log are recorded in
[`docs/HANDOFF.md`](docs/HANDOFF.md#current-checkpoint). Follow that log with
the command shown there. Do not start another Soong invocation while its
`soong_ui`, `ckati`, `siso` or `ninja` process is active.

| Where the job stopped | First check | Resume point |
| --- | --- | --- |
| Graphics prerequisites or Meson | First failing action and pinned source checks | Correct the source, then use the integrated wrapper. It rebuilds the staged set. |
| Prebuilt ELF checks | SONAME, vendor dependencies, alignment and the first unresolved import | Complete the Mesa build and verify its record before running `droid`. |
| Full product | First failed command, output mapping, kernel and Mesa record | With unchanged graphics inputs and a valid record, resume `m droid` inside the mapping. Run the payload verifier afterward. |
| Image completion | Current targets and log in `docs/HANDOFF.md`; inspect the first failed image action | Resume only the failed image target and its dependencies in the same output tree. Do not rerun `droid` or rebuild the kernel without evidence that either input changed. |
| Payload verification | First mismatched file or property | Recheck existing images directly. Rebuild only what failed and the images that depend on it. |

In a normal host shell, this read-only check uses the physical tree. It
does not prepare overlays or remove prebuilts.

```sh
nv="$HOME/Documents/Codex/ps4-native-06a5fc8/out"
platform="$HOME/ps4-android-platform"
python3 -B "$platform/hardware/ps4/graphics/mesa/provenance.py" --verify "$nv/ps4-mesa"
```

Before changing Java tools, check the [compiler candidates](patches/android17/README.md#api-37-compiler-and-java-annotations).
Product10 began with the original cp2a compiler. A toolchain change can
invalidate dependent Java and DEX targets.

## Development SSD with authenticated TCP ADB

For the private diagnostic build, export `PS4_ADB_KEYS=device/sony/ps4/adbkey.pub`
before lunch and retain it across every image pass. Compare that file in the
AOSP checkout with `$HOME/.android/adbkey.pub`. Keep both keys outside Git.
Run the following before packaging for the development SSD. Without this
option, the verifier also accepts builds deliberately made without a host key.

```sh
python3 -B "$PS4_PLATFORM/tools/verify_product.py" "$ANDROID_BUILD_TOP" "$NVME_OUT" "$PS4_KERNEL_SHA256" --expected-adb-key "$HOME/.android/adbkey.pub"
```

### Private engineering image without ADB host authentication

For an isolated `eng`/`userdebug` bring-up image where no ADB key may be
shared, export `PS4_ADB_AUTH_REQUIRED=false` before `lunch`. The product keeps
the TCP listener on port `5555` but sets `ro.adb.secure=0`. Do not set
`PS4_ADB_KEYS`, do not pass `--expected-adb-key`, and keep the port on a trusted
lab network only:

```sh
unset PS4_ADB_KEYS
export PS4_ADB_AUTH_REQUIRED=false
source build/envsetup.sh
lunch ps4_android-cp2a-eng
get_build_var PRODUCT_SYSTEM_PROPERTIES | tr ' ' '\\n' | \\
    grep -E '^(ro\\.adb\\.secure=0|service\\.adb\\.tcp\\.port=5555)
## Incremental image build

For an existing verified `droid` tree, sync the reviewed PS4 device files
first. Keep the relative output mapping and [integrated build environment](#integrated-product-build).
With no other job using the tree, run these targets from the AOSP root.

```sh
lunch ps4_android-cp2a-eng
m -j6 selinux_policy check-vintf-all bootimage initbootimage systemimage \
    vbmetaimage superimage userdataimage fastboot_info
```

### The API 37 d8/r8 compiler

The tree's pinned `prebuilts/r8` (`65fe8f9f`) supports API 36 at most. This
product is API 37, so every `d8` and `r8` action prints

```text
Warning: An API level of 37 is not supported by this compiler.
         Please use an API level of 36 or earlier)
```

and the compiler clamps the level it compiles against. Point `PS4_R8_API37`
at an AOSP `prebuilts/r8` checkout at `7966fc3f199dd167c1a7acc9ea5fa62241e58b7a`
and `tools/build_product.sh` re-executes itself through
[the compiler wrapper](tools/with_android17_r8.sh), which verifies both Git
revisions and the SHA-256 of `r8.jar`, `r8.jar.map` and `r8.spdx.json` before
mounting them read-only. Without the variable the build still runs and warns.

```sh
export PS4_R8_API37="$HOME/Documents/Codex/android17-qpr2-r8"
```

For a bare `m` invocation, add the three mounts to the same `bwrap` command as
the output mapping rather than nesting a second namespace:

```sh
r8=$PS4_R8_API37
bwrap --bind / / --dev /dev --bind "$nv" "$top/out-ps4" \
    --ro-bind "$r8/r8.jar"       "$top/prebuilts/r8/r8.jar" \
    --ro-bind "$r8/r8.jar.map"   "$top/prebuilts/r8/r8.jar.map" \
    --ro-bind "$r8/r8.spdx.json" "$top/prebuilts/r8/r8.spdx.json" \
    --chdir "$top" -- /usr/bin/bash -ec '...'
```

Confirm the compiler in use before trusting a quiet log: the mounted
`prebuilts/r8/r8.jar` must hash to `de0485f1d89852a1…`.

Before a build, check the JNI tables against their Java classes. A registered
native method that the Java class does not declare compiles cleanly on both
sides and then aborts the first process that loads the library, which in
zygote is a boot loop. The check is part of `tools/build_product.sh` and runs
standalone against any tree.

```sh
python3 -B tools/check_jni_registration.py "$ANDROID_BUILD_TOP"
```

It prints the registering file and line for each unmatched method. Treat a
failure as a build error. Add a `--pair <cpp> <java>` argument when a new
registration table is introduced.

The last target is `fastboot_info`. Leave the kernel and Mesa outputs in place
when their pinned inputs are unchanged. A new audio APEX can compile many
dependencies. Soong, Make and Ninja report their own counters. Confirm the
final command status before reading the product as a matching set.

After a successful pass, run the [payload verifier](#integrated-product-build)
and [package checks](docs/BOOT-INTEGRATION.md#packaging-a-private-test-image).
The private raw image and the SSD's diagnostic loader have different network
settings. Keep the loader, ramdisk and vbmeta digest together for each boot.
For the PS4 host tests, point `PS4_ACK_SOURCE` at the matching ACK tree.

```sh
cd "$PS4_PLATFORM"
PS4_ACK_SOURCE_REQUIRED=1 PS4_ACK_SOURCE="$PS4_ACK_SOURCE" \
    python3 -B -m unittest discover -s tools/tests
```

The Product 27 SAMU probe checker and its regression test were removed because
the user prohibited SAMU and the log pattern never proved Linux hardware
support. The [no-SAMU kernel patch](patches/kernel/ack-6.18.21-ps4-no-samu.patch)
must apply cleanly to the selected ACK source, and the resulting Kconfig and
AMDGPU objects must be inspected after `olddefconfig` and Kbuild.

## Output directory for every build

Every `lunch` and `m` command in this repository needs an explicit
`OUT_DIR`. The AOSP checkout's default `out` is a symlink to
`/mnt/boot28/eng-out`. That is the legacy BOOT28 `gb01_ps4` tree. A build
there starts a second Soong graph and changes preserved legacy output.
Never rely on the default `out`.

Use the existing empty mount point at `$top/out-ps4` inside a private
namespace. Leave `OUT_DIR` relative through lunch and compilation.
Use the physical NVMe directory for host-side verification.

```bash
nv="$HOME/Documents/Codex/ps4-native-06a5fc8/out"
old=/mnt/boot28/ps4-native-06a5fc8/out
legacy=/mnt/boot28/eng-out
top=/mnt/boot28/cleanroom/android17-full
if systemctl --user is-active --quiet ps4-product10.service ||
    pgrep -x 'soong_ui|soong_build|ckati|siso|ninja' >/dev/null ||
    ps -C rsync -o args= | grep -Fq "$nv"; then
  echo 'A build or a transfer into the NVMe tree is active. Do not start another.'
else
  OUT_DIR=out-ps4 NVME_OUT="$nv" bwrap --bind / / --dev /dev --ro-bind "$old" "$old" --ro-bind "$legacy" "$legacy" --bind "$nv" "$top/out-ps4" --chdir "$top" -- /usr/bin/bash -ec '
    test "$OUT_DIR" -ef "$NVME_OUT"
    source build/envsetup.sh
    lunch ps4_android-cp2a-eng
    test "$ANDROID_PRODUCT_OUT" -ef "$NVME_OUT/target/product/ps4"
    m "$@"
  ' _ selinux_policy
fi
```

Replace `selinux_policy` with the targets you need. Pass the physical
`"$nv"` to host-side tools that run outside the namespace, such as the
payload verifier. A new, separate build needs its own empty `OUT_DIR` on
a filesystem with enough space. Export it before `lunch` and record it.

## Googlebook Ruby source verification

The canonical repository pins the preferred Ruby recovery build
17068098 / CL3B.260622.301.R2 in
`device/sony/ps4/ruby-17068098.lock.json`. Keep the recovery archive,
extracted partitions, and `GBVENDOR.img` outside this Git worktree. Verify
the local files before using them in a product import:

```sh
python3 tools/verify_ruby_inputs.py \
  --archive /path/to/ruby-17068098/recovery.zip \
  --partitions /path/to/ruby-17068098/partitions \
  --gbvendor /path/to/GBVENDOR.img
```

This command streams SHA-256 and size checks only. It does not download,
extract, modify, package, or upload the proprietary inputs. The legacy
candidate016 lock is for a different Ruby image set and must not be used
with build 17068098. Run the focused verifier tests with
`python3 -m unittest tools.tests.test_verify_ruby_inputs -v`.

### Ruby launcher and onboarding

Use only the verified 17068098 partitions. Stage the four APKs and the desktop
serviceability library outside Git with their original partition paths. The hash lists are relative to the private
input directory. In the following commands `RUBY_PARTITIONS` is the verified
partition directory and `RUBY_STAGE` is a new empty private directory.

```sh
set -eu
while read -r digest relative; do
    partition=${relative%%/*}
    image_path=/${relative#*/}
    if [ "$partition" = system ]; then image_path=/system$image_path; fi
    mkdir -p "$RUBY_STAGE/$(dirname "$relative")"
    dump.erofs --cat --path="$image_path" "$RUBY_PARTITIONS/${partition}_a.img" > "$RUBY_STAGE/$relative"
    printf '%s  %s\n' "$digest" "$RUBY_STAGE/$relative" | sha256sum -c -
done < <(cat device/sony/ps4/ruby/17068098.sha256 \
              device/sony/ps4/ruby/17068098-libraries.sha256)
```

Expose that staging directory read-only at
`device/sony/ps4/ruby/inputs` in the AOSP build view before lunch. An empty
input directory preserves the component-only product. Partial or altered
inputs fail product evaluation. Inside the
[output mapping](#output-directory-for-every-build), run `m NexusLauncherRelease Login
SetupWizardDesktopPrebuilt_cl3b SetupWizardPrebuilt_cl3b framework-res`
and compare installed APKs against the same hash list at the actual
partition roots. Also compare the installed serviceability JAR with
`17068098-libraries.sha256` and verify its library registration XML. Check effective Recents and secondary HOME settings,
user install lists and privileged permission grants. See the
[Ruby contracts](docs/RUBY-DESKTOP.md) for remaining dependencies.
Package checks do not validate product images or a desktop session.

## Integrated product build

Stage the canonical board and hardware directories in the same AOSP view.
Review the [Android 17 patch list](patches/android17/README.md), including
the [AIDL audio range checks](patches/android17/README.md#audio-range-checks),
against the pinned repositories. Check for applied patches before staging.
Keep the legacy `vendor/boot28/mesa` prebuilts outside that view and mount
verified Ruby inputs as described above. Reuse the existing product tree
through the [output mapping](#output-directory-for-every-build). Set the
Mesa prerequisites and source the Android environment inside that
namespace, so `OUT_DIR` is `out-ps4` and `ANDROID_PRODUCT_OUT` resolves to
`$nv/target/product/ps4`. Set `PS4_PLATFORM` to this checkout,
`PS4_KERNEL_IMAGE` to the selected Kbuild `arch/x86/boot/bzImage` and
`PS4_KERNEL_SHA256` to its independently recorded digest. The wrapper
reads the kernel release from the hashed `bzImage`'s x86 setup header,
the `kernel_version` string at the offset stored at 0x20E plus 0x200.
Run from the AOSP root inside the namespace.

```sh
# Inside the output mapping: OUT_DIR=out-ps4, backed by $nv.
lunch ps4_android-cp2a-eng
"$PS4_PLATFORM/tools/build_product.sh"
```

The first Soong invocation combines the four Ruby applications, Composer3,
allocator, mapper, Vulkan loader and graphics modules with the Android
dependencies needed by Mesa. Meson then builds RADV and RadeonSI against
that output. Every Mesa build also prepares and checks the
[pinned minigbm overlay](hardware/ps4/graphics/mesa/patches/README.md#minigbm)
before Soong and records its digest in the Mesa configuration, whatever
targets follow. The product always installs the minigbm allocator and
mapper. Stage the whole graphics directory, including both patches.

The wrapper stages all five drivers, runs their Android ELF
checks, verifies the completed Mesa record, then runs `droid`. The product inherits Android 17's generic ramdisk
to include first-stage init. It requests separate v4 boot and init_boot
images and a content-sized EROFS system image.

The verifier rechecks the Mesa record and compares packed vendor VINTF,
SELinux policy and init files against staging. The device manifest targets
FCM 202604. The HAL declarations come from the installed service fragments.
The product includes vendor and ODM policy explicitly because the partitions
share system.img. The framework allocator and hwservicemanager provide
the frozen framework compatibility entries used by `vintffm`.

The wrapper runs the following checks after `droid`. Run them directly
after an incremental resume to avoid starting another build. The host
needs `bsdtar`, GNU `readelf`, `fsck.erofs` and a `dump.erofs` that
supports `--cat`. The verifier probes every PATH candidate because lunch
may place an older AOSP host binary ahead of the installed erofs-utils.
Set `PS4_DUMP_EROFS` to a compatible binary to override selection.
From a normal shell, pass the physical NVMe tree. Inside the job, the
same files are available through the relative mapping.
Never pass `$old` outside the namespace. It names the stale HDD tree.

```sh
python3 -B "$PS4_PLATFORM/tools/verify_product.py" \
    /mnt/boot28/cleanroom/android17-full "$nv" "$PS4_KERNEL_SHA256"
```

This uses AOSP's unpacker to compare the kernel and ramdisk with their
product inputs. The verifier checks both v4 headers for Android 17 and
the patch month from Soong. It compares the archived root `/init` with
the installed file and Soong's static x86-64 `init_first_stage` binary.
It checks the first-stage fstab against the device source and rejects the
debug ramdisk marker. The system image must contain the same fstab, both
mount actions, the resize service and the PS4 seeder override. The verifier
also extracts the audio APEX with the product's host `deapexer`,
`debugfs_static` and `fsck.erofs`. It checks AIDL declarations, service
commands, ELF headers, the installed audio policy and the exact mapper
and Gatekeeper service labels.

The EROFS checks cover the PS4 product identity, API 37, x86-64 ABI,
eng variant, full security patch date and the selected `ro.adb.secure` value
(`1` by default, or `0` only with `--allow-unauthenticated-adb`) in
`/system/build.prop`. They also cover the four locked
Ruby APKs, serviceability JAR, permission files, five Mesa libraries,
graphics services, mapper, allocator and DRM libraries, driver properties,
shipping API 37, board API 202604, VINTF data, vendor policy, framework
allocator, hwservicemanager and the system Vulkan flag cache. The verifier reads the
packed `security.selinux` labels in `system.img`. The same-process HAL
graphics libraries need `same_process_hal_file`. Both allocators, Composer
and hwservicemanager need their domain entry types. Property files
that init loads after `/system/build.prop` may not override
`ro.adb.secure` or the system identity. Later partitions must preserve
the shipping and board API levels, `ro.hardware.vulkan` and
`ro.hardware.egl`. An `import` line in those files fails the check.
The build wrapper checks the [Mesa record](#mesa-graphics) before
`droid` and the product verifier checks it again. Check image freshness,
AVB metadata, repeatability, first-stage mounts and the PS4 loader contract
separately. Inspect embedded metadata with the pinned AOSP tool, for example
`python3 -B "$ANDROID_BUILD_TOP/external/avb/avbtool.py" info_image --image "$ANDROID_PRODUCT_OUT/boot.img"`.
Repeat for `init_boot.img` and `system.img`. Record absent metadata and
check any separate vbmeta descriptors against the intended trust chain.
Listing metadata cannot authenticate a signing key or prove enforcement.
Preserve the incremental tree and build records.

## Android CLI and AOSP build boundary

The installed Android CLI is version `1.1.17205650`. Its help exposes APK/JAR/AAB analysis, SDK management, device UI and profiling, and generic Gradle/Bazel/custom builds. This repository has Soong `Android.bp` modules and no project `.androidconfig`, so use the pinned AOSP checkout's `source build/envsetup.sh`, `lunch`, and targeted `m <module>` commands for platform modules, always with the [explicit `OUT_DIR`](#output-directory-for-every-build). Use the CLI for app artifact inspection and device diagnostics when those workflows are in scope; do not add a second Android app/build workflow to replace its existing features.

## Kernel Kconfig fragments

Apply [Gate 1 in requests.md §7](requests.md#7-kernel-boot-and-cpu-compatibility)
independently of Ruby verification and Android packaging. Follow the
[kernel workflow](docs/BOOT-INTEGRATION.md) for source and artifact checks.

After merging PS4 and Android kernel config fragments and running the
selected tree's `olddefconfig`, compare the resolved `.config` with every
input fragment:

Inputs must use Kconfig assignment or `# CONFIG_... is not set` syntax. The
checker rejects empty files, invalid lines and contradictory entries. Legacy
`scripts/config` command lists such as `ps4-ack.cfg` are not Kconfig fragments;
translate and review their requirements explicitly before merging or checking.
The checked [ACK 6.18.21 candidate fragment](device/sony/ps4/kernel/ps4-ack-android.config)
records the selected ICC-node and security settings. Its native Kconfig trial,
historical deviations and remaining qualifications are in
[boot integration](docs/BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15).
The candidate IOMMU patch has a focused mocked host smoke test. Point
`PS4_ACK_SOURCE` at the unmodified pinned patch-tree source and run:

```sh
PS4_ACK_SOURCE=/path/to/ack/source PS4_ACK_SOURCE_REQUIRED=1 \
  python3 -m unittest tools.tests.test_kernel_iommu_policy -v
```

Without `PS4_ACK_SOURCE_REQUIRED=1` a missing source skips the test
instead of failing it. The test applies the patches to a temporary source
copy and compiles extracted detection and policy functions with mocked
devices. It is not a kernel or hardware test.

The built kernel appends the loader command line after `CONFIG_CMDLINE`.
A loader argument such as `amd_iommu=off` or `iommu=pt` would cancel the
requested isolation. Check the loader's boot-argument file, or a captured
`/proc/cmdline`, against the resolved `.config`:

```sh
python3 tools/kernel/check_cmdline.py /path/to/kernel/.config --loader /path/to/bootargs
python3 tools/kernel/check_cmdline.py /path/to/kernel/.config --proc-cmdline /path/to/cmdline
```

This reads files only. It cannot show what a loader passes at boot.

```sh
python3 tools/kernel/check_fragments.py \
  /path/to/kernel/.config \
  /path/to/ps4.config \
  /path/to/pinned/android-base.config
```

Exit status 1 means a requested setting was dropped or changed. Exit status
2 means an input could not be read or no fragments were supplied. This
read-only check does not build or modify the kernel tree. Its automated tests
use synthetic configs. Run them, including the command-line checks, with
`python3 -m unittest tools.tests.test_kernel_fragments -v`. The selected [ACK build](docs/PS4-GPU-FIRMWARE.md)
also passed the PS4 fragment check. Full source qualification remains open.

## Graphics fences and scanout

Use Android NDK r30, CMake and Ninja. Set ANDROID_NDK_HOME to the NDK root and SYSTEM_CORE to a clean
[AOSP system/core](https://android.googlesource.com/platform/system/core/+/545d2487e38192a2ce25040897ced877cf6b4f53/libsync/)
checkout at Android 17 r1 commit `545d2487e38192a2ce25040897ced877cf6b4f53`.
Set LIBDRM_SOURCE to Android 17 r1 external/libdrm at commit `12b44e2c3b5186a7e84a5f21830b077cb8587861` for the DRM UAPI headers.
Use system/core libsync and libcutils/include. Set MINIGBM_SOURCE to Android 17 r1
external/minigbm at `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` for cros_gralloc/cros_gralloc_handle.h.
Set HARDWARE_INTERFACES to Android 17 r1 hardware/interfaces at
`0162af698935100a590b7359581ac8b1b80693e5` for graphics/mapper/stable-c/include.
Retain upstream license notices with distributions.

```sh
cmake -S hardware/ps4/graphics -B out -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-37 \
  -DCMAKE_BUILD_TYPE=Release -DSYSTEM_CORE="$SYSTEM_CORE" -DLIBDRM_SOURCE="$LIBDRM_SOURCE" \
  -DMINIGBM_SOURCE="$MINIGBM_SOURCE" -DHARDWARE_INTERFACES="$HARDWARE_INTERFACES"
cmake --build out
readelf -h -d out/libps4_fences.so
nm -D --defined-only out/libps4_fences.so
```

The library targets btver2. The host test uses real file descriptors and a simulated
merge failure. It cannot verify Linux sync-file ioctls or GPU presentation.

To build and run every host C unit test at once, configure a separate tree
with the host compiler, not the NDK toolchain. It covers the fence,
scanout, present, HDMI, events, discovery, EDID, present fence and hotplug
tests.

```sh
cmake -S hardware/ps4/graphics -B out/host-tests -DPS4_GRAPHICS_HOST_TESTS=ON \
  -DLIBDRM_SOURCE="$LIBDRM_SOURCE"
cmake --build out/host-tests && ctest --test-dir out/host-tests --output-on-failure
```

The individual commands follow.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$d/tests/include" "$d/fence.c" "$d/tests/fence_test.c" -o out/fence_test
out/fence_test
```

The scanout test intercepts DRM calls at link time.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$LIBDRM_SOURCE/include/drm" "$d/scanout.c" "$d/tests/scanout_test.c" -Wl,--wrap=ioctl -o out/scanout_test
out/scanout_test
nm -D --defined-only out/libps4_scanout.so
```

The presentation test simulates acquire-fence status, page flips and DRM
events. It requires no display device.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/tests/present_test.c" -Wl,--wrap=ioctl -o out/present_test
out/present_test
```

## Android platform modules

In an Android 17 r1 source workspace, place this project's hardware/ps4
directory at the same relative path. With an x86_64 Android product selected,
the Soong module targets are `m libps4_fences libps4_scanout`, run in the
[output mapping](#output-directory-for-every-build). The platform
build uses the vendor interface of libsync and the libdrm_headers module.
The standalone CMake build compiles sync.c directly. Only the standalone
build and an offline platform linkage check have been verified so far.

For HDMI timing selection and synchronous fallback, repeat the presentation
test command with `tests/hdmi_test.c` in place of `tests/present_test.c`.
Both tests link the same present.c implementation and intercept all ioctls.
A flip rejected with `-EINVAL` falls back to a modeset for that frame only.
The next frame tries an event flip again.

The discovery test simulates DRM enumeration, routing, access errors,
disconnects and changing resource and timing counts.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/discovery.c" "$d/tests/discovery_test.c" -Wl,--wrap=ioctl -o out/discovery_test
out/discovery_test
```

The EDID test uses the same discovery code with simulated EDID blobs.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/discovery.c" "$d/tests/edid_test.c" -Wl,--wrap=ioctl -o out/edid_test
out/edid_test
```

Repeat the presentation test command with `tests/events_test.c` and
`out/events_test` to exercise batch reads through a host pipe and simulated
KMS shutdown. No GPU or guest is required.

The Minigbm test uses the upstream Android handle layout with simulated
PRIME, framebuffer registration and GEM close operations.

```sh
d=hardware/ps4/graphics
flags="-Wall -Wextra -Werror -fsanitize=address,undefined"
clang $flags -I"$LIBDRM_SOURCE/include/drm" -c "$d/scanout.c" -o out/scanout_host.o
clang++ $flags -I"$LIBDRM_SOURCE/include/drm" -I"$SYSTEM_CORE/libcutils/include" \
  -I"$MINIGBM_SOURCE" "$d/minigbm.cpp" "$d/tests/minigbm_test.cpp" out/scanout_host.o \
  -Wl,--wrap=ioctl -o out/minigbm_test
out/minigbm_test
```

Exercise mapper ownership with the real AIMapper header, simulated mapper
callbacks and simulated framebuffer registration and removal.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  -c "$d/present.c" -o out/present_host.o
clang++ -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$SYSTEM_CORE/libcutils/include" -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$LIBDRM_SOURCE/include/drm" "$d/client_target.cpp" "$d/tests/client_target_test.cpp" \
  out/present_host.o -Wl,--wrap=ioctl -o out/client_target_test
out/client_target_test
```

## Composer3 client-target adapter

Soong target `m libps4_composer_target` uses Composer3 V5. Build it in the
[output mapping](#output-directory-for-every-build). For standalone
compilation use the platform SDK 37 aidl compiler on PATH and set
FRAMEWORKS_NATIVE to Android 17 r1 frameworks/native at
`ae266dcb706d083868578cfedce381ef44488a07`. Include common/support and
the frozen AIDL definitions in HARDWARE_INTERFACES.

```sh
c=$HARDWARE_INTERFACES/graphics/composer/aidl/aidl_api/android.hardware.graphics.composer3/5
g=$HARDWARE_INTERFACES/graphics/common/aidl/aidl_api/android.hardware.graphics.common/7
a=$HARDWARE_INTERFACES/common/aidl/aidl_api/android.hardware.common/2
dm=$HARDWARE_INTERFACES/drm/common/aidl/aidl_api/android.hardware.drm.common/1
ac=$HARDWARE_INTERFACES/graphics/allocator/aidl/aidl_api/android.hardware.graphics.allocator/3
aidl --lang=ndk --structured --stability=vintf --min_sdk_version=37 \
  -I"$c" -I"$g" -I"$a" -I"$dm" -I"$ac" -h out/gen/include -o out/gen \
  "$c"/android/hardware/graphics/composer3/*.aidl \
  "$g"/android/hardware/graphics/common/*.aidl \
  "$a"/android/hardware/common/NativeHandle.aidl \
  "$dm"/android/hardware/drm/{HdcpLevel,HdcpLevels}.aidl \
  "$ac"/android/hardware/graphics/allocator/*.aidl
cmake -S hardware/ps4/graphics -B out -DCOMPOSER_AIDL_INCLUDE="$PWD/out/gen/include" \
  -DFRAMEWORKS_NATIVE="$FRAMEWORKS_NATIVE"
cmake --build out
```

The archive still requires Android platform linkage. The Linux test uses
upstream NativeHandle.cpp, the scanout sources and real host descriptors.
Mapper callbacks, libcutils storage and device ioctls are simulated.
NDEBUG avoids a glibc and Binder assertion macro conflict. Test checks call
abort directly. Upstream NativeHandle.cpp has a signed comparison warning.

```sh
d=hardware/ps4/graphics
for unit in present scanout present_fence; do
  clang -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
    -c "$d/$unit.c" -o "out/${unit}_host.o"
done
clang++ -std=c++20 -DNDEBUG -Wall -Wextra -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
  -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -I"$LIBDRM_SOURCE/include/drm" -I"$MINIGBM_SOURCE" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$SYSTEM_CORE/libcutils/include" "$d/composer_target.cpp" \
  "$d/tests/composer_target_test.cpp" "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp" \
  "$d/client_target.cpp" "$d/minigbm.cpp" "$d/composer_display.cpp" \
  out/{present,scanout,present_fence}_host.o \
  -Wl,--wrap=ioctl -o out/composer_target_test
out/composer_target_test
```

### Platform C++ linkage

Build the Composer3 adapter with Soong for Android platform integration.
The standalone NDK archive checks compilation. Its libc++ uses
`std::__ndk1`, while the platform allocator and composer AIDL libraries
use `std::__1`. The allocator passes a C++ string across this boundary,
so a successful ELF link alone cannot establish compatibility.

For an offline platform link check, set PLATFORM_CLANG to the Android 17
platform Clang directory, ANDROID_SYSROOT to the API 37 NDK sysroot, and
PS4_PRODUCT_OUT to the output of the matching PS4 platform build. Generate
the AIDL headers above first.

```sh
d=hardware/ps4/graphics
mkdir -p out/platform
for source in "$d"/{composer_display,composer_target,composer_vsync,mapper_allocator,mapper_library}.cpp \
    "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp"; do
  "$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
    -nostdinc++ -isystem "$PLATFORM_CLANG/include/c++/v1" \
    -std=c++20 -O2 -fPIC -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma \
    -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
    -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
    -I"$SYSTEM_CORE/libcutils/include" -I"$LIBDRM_SOURCE/include/drm" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
    -c "$source" -o "out/platform/$(basename "${source%.cpp}").o"
done
vendor=$PS4_PRODUCT_OUT/system/vendor/lib64
system=$PS4_PRODUCT_OUT/system/lib64
"$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
  -nostdlib++ -shared -Wl,--no-undefined out/platform/*.o out/libps4_scanout.so \
  "$vendor"/android.hardware.graphics.allocator-V3-ndk.so \
  "$vendor"/android.hardware.graphics.composer3-V5-ndk.so \
  "$vendor"/android.hardware.common-V2-ndk.so "$vendor"/libcutils.so \
  "$system"/libbinder_ndk.so "$vendor"/libc++.so -ldl -o out/platform/libps4_composer_linkcheck.so
readelf -d out/platform/libps4_composer_linkcheck.so
```

The check links the adapter against platform artifacts. It also passed with
the entire Soong-built `libps4_composer_target.a` and the Soong-built
`libps4_scanout.so` in place of the separately compiled adapter objects and
scanout library. That check used the matching platform Clang and the vendor
`libaidlcommonsupport.a` in place of `NativeHandle.o`. The ELF uses platform
libc++ and has no RPATH or RUNPATH. Runtime loading, service registration
and image integration require separate verification.

## PS4 Android product

Place both `device/sony/ps4` and `hardware/ps4` under an Android 17 r1 source
root. The development selection is `lunch ps4_android-cp2a-eng`.
Use `m libps4_fences libps4_scanout libps4_composer_target` for component
builds, in the [output mapping](#output-directory-for-every-build). The product packages the two shared graphics libraries. The
Composer3 adapter is a static library for the future service executable.

The board uses upstream x86_64 as its native baseline. PS4 graphics modules
use btver2. For [image verification](docs/BOOT-INTEGRATION.md), use the same
`ps4_android-cp2a-eng` product and its actual Android image targets. Check
that each target produces a fresh artifact. Disabled targets and standalone
repacks cannot satisfy Gate 2.

AOSP product resolution and the three Soong module builds passed on Android
17 cp2a. The two shared libraries were installed into the vendor output.
Service registration and runtime display validation are separate.

## Hotplug and mapper loader tests

The hotplug test simulates netlink messages and checks card matching,
sender identity, and truncated messages. It does not open a netlink socket.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined \
  "$d/hotplug.c" "$d/tests/hotplug_test.c" -Wl,--wrap=recvmsg -o out/hotplug_test
out/hotplug_test
```

The mapper loader test simulates Android's HAL loader and checks failure
handling and library lifetime. It uses the pinned platform Binder headers.

```sh
d=hardware/ps4/graphics
clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" -I"$SYSTEM_CORE/libcutils/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  "$d/mapper_library.cpp" "$d/tests/mapper_library_test.cpp" \
  -Wl,--wrap=dlsym,--wrap=dlclose -o out/mapper_library_test
out/mapper_library_test
```

## Present fences

`ComposerDisplay::presentWithFence` waits for a flip event or, after a
legacy modeset, a subsequent vblank. It then exports a signaled DRM sync
object as a sync file. The caller owns the returned descriptor. This
synchronous path requires DRM sync-object support. A timeout or export error
can occur after submission, so continue dispatching events and avoid
resubmitting the frame. The display owner must remain the sole DRM reader.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present_fence.c" "$d/tests/present_fence_test.c" -Wl,--wrap=ioctl -o out/present_fence_test
out/present_fence_test
```

## Android CLI

`android info` and `android sdk list` inspect the CLI and SDK environment.
The platform checkout uses Soong for native module builds. The installed
CLI's project description command expects a Gradle wrapper, which this
platform repository does not use. Build the native targets with the
Soong commands above. Physical deployment and testing need separate explicit
authorization; the startup-menu milestone scopes an authorized first boot but
does not itself grant deployment permission. Focused QEMU verification is
authorized as a secondary check.

## Mesa graphics

The product packages RadeonSI for EGL/GLES and RADV for Vulkan. Build their
Android libraries before building the product image. The Mesa build uses the
platform's `external/mesa3d`, AOSP's libdrm and Android platform libraries,
including `libui` for gralloc mapper 5 and platform `libc++` for ABI
compatibility. Soong builds the native dependencies and the NDK cross-compiles
Mesa. The script requires a clean pinned manifest and the pinned Mesa
revision. It applies the PS4 overlay to a clean Mesa tree and verifies the
exact resulting diff on every run. It also checks the effective
`repo manifest` Mesa revision before Soong and after Meson setup. To run
the same source preparation and checks directly, use
`python3 hardware/ps4/graphics/mesa/provenance.py "$ANDROID_BUILD_TOP"`.
That run checks the minigbm overlay too. The `--minigbm` option is
accepted for compatibility and has no effect.
Keep Git and repo on PATH. Use a clean staging view without the legacy
`vendor/boot28/mesa/Android.bp` prebuilts. They install to the same five
paths as the canonical Mesa modules. Preserve the legacy tree separately.
The script checks for the selected tree’s mapper 5 source in Meson’s
compilation database because the `ui` dependency is optional upstream.
This is a configuration check. It cannot verify mapper operation. Verify the driver-reported
Vulkan API, Android-required extensions, external memory/fence paths and dEQP
level before adding Vulkan feature XML or enabling HWUI/SurfaceFlinger Vulkan.
RADV's inspected source supports GFX6/GFX7 at Vulkan 1.3 outside `ANDROID_STRICT`
and caps strict builds at 1.1. The source's Meson `android-strict` option
is pinned to true on both setup and reconfiguration. Meson introspection
must confirm it before compilation. The script first writes the record as
`$OUT_DIR/ps4-mesa/configuration.pending.json`. Only a complete,
successful `build.sh` run writes `$OUT_DIR/ps4-mesa/configuration.json`.
That record adds an `artifacts` map with the SHA-256 of each of the five
staged libraries. Each run first deletes the previous prebuilts and
record. A run that fails or is interrupted before staging leaves no
prebuilts. One that stops later, for example in the Soong ELF checks,
can leave staged prebuilts without `configuration.json`. Either way no
complete record exists, and `--verify` rejects the libraries. Before
packaging with `droid`, check the record against the staged libraries:

```sh
python3 hardware/ps4/graphics/mesa/provenance.py --verify "$nv/ps4-mesa"
```

Use the physical tree from a normal shell, or `"$OUT_DIR/ps4-mesa"`
inside the [output mapping](#output-directory-for-every-build). The
record covers source, option and artifact checks. It cannot verify
driver operation. The archived product8 prebuilts predate
this record format. `--verify` rejects them because their record does
not match the current minigbm pins. The [product10 library record](hardware/ps4/graphics/mesa/patches/README.md#product10-libraries)
identifies the newer verified staging set.
GFX6 compute queues are disabled in that snapshot because of a possible hang.
Android 17's Vulkan loader provides required presentation extensions behind aconfig flags:
`present_mode_fifo_latest_ready_ext2`, `present_id2_khr`, and
`vk_khr_present_wait2_gpu`. The product verifier compares the image and
staged `system/etc/aconfig_flags.pb` and runs the product host `aconfig`
tool to check that cp2a sets all three to enabled and read-only. Verify
the actual driver and loader behavior separately. RADV source includes Android
AHardwareBuffer support for Android API 26+, but its comments also require
kernel support for working exposure. These facts do not establish PS4 runtime
compatibility or Android 17 Vulkan conformance.

### Vulkan versus GLES performance capture

After the relevant runtime test is authorized, compare Vulkan and GLES on the
same PS4, image revision, display mode, resolution and repeatable application
scene. Capture the same duration several times and record median and tail frame
times, missed frames, CPU thread time, available GPU counters, Vulkan CPU
timing, process/system memory, and buffer/fence behavior. Do not infer zero-copy
from API selection or memory totals alone. Use the installed Android CLI's
Perfetto system trace for these signals:

```sh
android profiler systemtrace prepare --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --package "$APP_ID" --preset graphics \
  --enable cpu.sched,cpu.slices,gpu.frame-lifecycle,gpu.counters,gpu.memory,vulkan.cpu-timing,memory.process,memory.system
android profiler systemtrace start --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --duration 30 --output "$TRACE_OUTPUT"
```

The CLI exposes these trace categories, but actual PS4 measurements remain
uncollected until an authorized hardware run. Host/QEMU traces cannot prove PS4
GPU performance.

Inside the [output mapping](#output-directory-for-every-build), after
selecting `ps4_android`, set `ANDROID_NDK_HOME` to an NDK with the
Android 37 x86_64 toolchain and run

```sh
hardware/ps4/graphics/mesa/build.sh
```

Meson, Ninja, pkg-config, Python with Mako and PyYAML, and patchelf must be
available. Set `MESON` if the Meson executable is outside PATH. The script
uses the Android 17 AOSP linker for the platform's LLVM bitcode libraries.
Set `PS4_MESA_PLATFORM_LD` if the checkout uses a different linker version.
The script compiles Mesa C++ against the platform Clang's libc++ headers,
in the order Soong uses for the platform libc++ module. It reads the Clang
version from `LLVM_PREBUILTS_VERSION`, or else asks Soong for
`RELEASE_BUILD_CLANG_VERSION` with `soong_ui.bash --dumpvar-mode`. Earlier
builds used the old `external/libcxx` headers. Product10 compiled against
the matching platform headers, linked all five libraries and passed the
Android ELF checks.
The staged libraries are written under `$OUT_DIR/ps4-mesa/prebuilts` and
installed by the product's normal build rules. `libgbm_mesa.so` is not
built. Enabling it currently breaks PS4 scanout; see the
[minigbm notes](hardware/ps4/graphics/mesa/patches/README.md#minigbm).

Compilation and packaging do not establish PS4 GPU operation. The current ACK
6.18.21 candidate embeds its AMDGPU firmware in the built-in firmware table,
and the integrated product build receives the hash-verified kernel artifact.
Verify those inputs in the completed product images. GPU initialization,
firmware provenance for all ASIC revisions, buffer allocation, scanout,
Android presentation and physical operation remain open. See the
[PS4 GPU firmware and initialization record](docs/PS4-GPU-FIRMWARE.md).


python3 -B "$PS4_PLATFORM/tools/verify_product.py" \\
    "$ANDROID_BUILD_TOP" "$NVME_OUT" "$PS4_KERNEL_SHA256" \\
    --allow-unauthenticated-adb
```

The verifier rejects `ro.adb.secure=0` unless this explicit option is passed;
the default verification path continues to require authenticated ADB.

## Incremental image build

For an existing verified `droid` tree, sync the reviewed PS4 device files
first. Keep the relative output mapping and [integrated build environment](#integrated-product-build).
With no other job using the tree, run these targets from the AOSP root.

```sh
lunch ps4_android-cp2a-eng
m -j6 selinux_policy check-vintf-all bootimage initbootimage systemimage \
    vbmetaimage superimage userdataimage fastboot_info
```

### The API 37 d8/r8 compiler

The tree's pinned `prebuilts/r8` (`65fe8f9f`) supports API 36 at most. This
product is API 37, so every `d8` and `r8` action prints

```text
Warning: An API level of 37 is not supported by this compiler.
         Please use an API level of 36 or earlier)
```

and the compiler clamps the level it compiles against. Point `PS4_R8_API37`
at an AOSP `prebuilts/r8` checkout at `7966fc3f199dd167c1a7acc9ea5fa62241e58b7a`
and `tools/build_product.sh` re-executes itself through
[the compiler wrapper](tools/with_android17_r8.sh), which verifies both Git
revisions and the SHA-256 of `r8.jar`, `r8.jar.map` and `r8.spdx.json` before
mounting them read-only. Without the variable the build still runs and warns.

```sh
export PS4_R8_API37="$HOME/Documents/Codex/android17-qpr2-r8"
```

For a bare `m` invocation, add the three mounts to the same `bwrap` command as
the output mapping rather than nesting a second namespace:

```sh
r8=$PS4_R8_API37
bwrap --bind / / --dev /dev --bind "$nv" "$top/out-ps4" \
    --ro-bind "$r8/r8.jar"       "$top/prebuilts/r8/r8.jar" \
    --ro-bind "$r8/r8.jar.map"   "$top/prebuilts/r8/r8.jar.map" \
    --ro-bind "$r8/r8.spdx.json" "$top/prebuilts/r8/r8.spdx.json" \
    --chdir "$top" -- /usr/bin/bash -ec '...'
```

Confirm the compiler in use before trusting a quiet log: the mounted
`prebuilts/r8/r8.jar` must hash to `de0485f1d89852a1…`.

Before a build, check the JNI tables against their Java classes. A registered
native method that the Java class does not declare compiles cleanly on both
sides and then aborts the first process that loads the library, which in
zygote is a boot loop. The check is part of `tools/build_product.sh` and runs
standalone against any tree.

```sh
python3 -B tools/check_jni_registration.py "$ANDROID_BUILD_TOP"
```

It prints the registering file and line for each unmatched method. Treat a
failure as a build error. Add a `--pair <cpp> <java>` argument when a new
registration table is introduced.

The last target is `fastboot_info`. Leave the kernel and Mesa outputs in place
when their pinned inputs are unchanged. A new audio APEX can compile many
dependencies. Soong, Make and Ninja report their own counters. Confirm the
final command status before reading the product as a matching set.

After a successful pass, run the [payload verifier](#integrated-product-build)
and [package checks](docs/BOOT-INTEGRATION.md#packaging-a-private-test-image).
The private raw image and the SSD's diagnostic loader have different network
settings. Keep the loader, ramdisk and vbmeta digest together for each boot.
For the PS4 host tests, point `PS4_ACK_SOURCE` at the matching ACK tree.

```sh
cd "$PS4_PLATFORM"
PS4_ACK_SOURCE_REQUIRED=1 PS4_ACK_SOURCE="$PS4_ACK_SOURCE" \
    python3 -B -m unittest discover -s tools/tests
```

The Product 27 SAMU probe checker and its regression test were removed because
the user prohibited SAMU and the log pattern never proved Linux hardware
support. The [no-SAMU kernel patch](patches/kernel/ack-6.18.21-ps4-no-samu.patch)
must apply cleanly to the selected ACK source, and the resulting Kconfig and
AMDGPU objects must be inspected after `olddefconfig` and Kbuild.

## Output directory for every build

Every `lunch` and `m` command in this repository needs an explicit
`OUT_DIR`. The AOSP checkout's default `out` is a symlink to
`/mnt/boot28/eng-out`. That is the legacy BOOT28 `gb01_ps4` tree. A build
there starts a second Soong graph and changes preserved legacy output.
Never rely on the default `out`.

Use the existing empty mount point at `$top/out-ps4` inside a private
namespace. Leave `OUT_DIR` relative through lunch and compilation.
Use the physical NVMe directory for host-side verification.

```bash
nv="$HOME/Documents/Codex/ps4-native-06a5fc8/out"
old=/mnt/boot28/ps4-native-06a5fc8/out
legacy=/mnt/boot28/eng-out
top=/mnt/boot28/cleanroom/android17-full
if systemctl --user is-active --quiet ps4-product10.service ||
    pgrep -x 'soong_ui|soong_build|ckati|siso|ninja' >/dev/null ||
    ps -C rsync -o args= | grep -Fq "$nv"; then
  echo 'A build or a transfer into the NVMe tree is active. Do not start another.'
else
  OUT_DIR=out-ps4 NVME_OUT="$nv" bwrap --bind / / --dev /dev --ro-bind "$old" "$old" --ro-bind "$legacy" "$legacy" --bind "$nv" "$top/out-ps4" --chdir "$top" -- /usr/bin/bash -ec '
    test "$OUT_DIR" -ef "$NVME_OUT"
    source build/envsetup.sh
    lunch ps4_android-cp2a-eng
    test "$ANDROID_PRODUCT_OUT" -ef "$NVME_OUT/target/product/ps4"
    m "$@"
  ' _ selinux_policy
fi
```

Replace `selinux_policy` with the targets you need. Pass the physical
`"$nv"` to host-side tools that run outside the namespace, such as the
payload verifier. A new, separate build needs its own empty `OUT_DIR` on
a filesystem with enough space. Export it before `lunch` and record it.

## Googlebook Ruby source verification

The canonical repository pins the preferred Ruby recovery build
17068098 / CL3B.260622.301.R2 in
`device/sony/ps4/ruby-17068098.lock.json`. Keep the recovery archive,
extracted partitions, and `GBVENDOR.img` outside this Git worktree. Verify
the local files before using them in a product import:

```sh
python3 tools/verify_ruby_inputs.py \
  --archive /path/to/ruby-17068098/recovery.zip \
  --partitions /path/to/ruby-17068098/partitions \
  --gbvendor /path/to/GBVENDOR.img
```

This command streams SHA-256 and size checks only. It does not download,
extract, modify, package, or upload the proprietary inputs. The legacy
candidate016 lock is for a different Ruby image set and must not be used
with build 17068098. Run the focused verifier tests with
`python3 -m unittest tools.tests.test_verify_ruby_inputs -v`.

### Ruby launcher and onboarding

Use only the verified 17068098 partitions. Stage the four APKs and the desktop
serviceability library outside Git with their original partition paths. The hash lists are relative to the private
input directory. In the following commands `RUBY_PARTITIONS` is the verified
partition directory and `RUBY_STAGE` is a new empty private directory.

```sh
set -eu
while read -r digest relative; do
    partition=${relative%%/*}
    image_path=/${relative#*/}
    if [ "$partition" = system ]; then image_path=/system$image_path; fi
    mkdir -p "$RUBY_STAGE/$(dirname "$relative")"
    dump.erofs --cat --path="$image_path" "$RUBY_PARTITIONS/${partition}_a.img" > "$RUBY_STAGE/$relative"
    printf '%s  %s\n' "$digest" "$RUBY_STAGE/$relative" | sha256sum -c -
done < <(cat device/sony/ps4/ruby/17068098.sha256 \
              device/sony/ps4/ruby/17068098-libraries.sha256)
```

Expose that staging directory read-only at
`device/sony/ps4/ruby/inputs` in the AOSP build view before lunch. An empty
input directory preserves the component-only product. Partial or altered
inputs fail product evaluation. Inside the
[output mapping](#output-directory-for-every-build), run `m NexusLauncherRelease Login
SetupWizardDesktopPrebuilt_cl3b SetupWizardPrebuilt_cl3b framework-res`
and compare installed APKs against the same hash list at the actual
partition roots. Also compare the installed serviceability JAR with
`17068098-libraries.sha256` and verify its library registration XML. Check effective Recents and secondary HOME settings,
user install lists and privileged permission grants. See the
[Ruby contracts](docs/RUBY-DESKTOP.md) for remaining dependencies.
Package checks do not validate product images or a desktop session.

## Integrated product build

Stage the canonical board and hardware directories in the same AOSP view.
Review the [Android 17 patch list](patches/android17/README.md), including
the [AIDL audio range checks](patches/android17/README.md#audio-range-checks),
against the pinned repositories. Check for applied patches before staging.
Keep the legacy `vendor/boot28/mesa` prebuilts outside that view and mount
verified Ruby inputs as described above. Reuse the existing product tree
through the [output mapping](#output-directory-for-every-build). Set the
Mesa prerequisites and source the Android environment inside that
namespace, so `OUT_DIR` is `out-ps4` and `ANDROID_PRODUCT_OUT` resolves to
`$nv/target/product/ps4`. Set `PS4_PLATFORM` to this checkout,
`PS4_KERNEL_IMAGE` to the selected Kbuild `arch/x86/boot/bzImage` and
`PS4_KERNEL_SHA256` to its independently recorded digest. The wrapper
reads the kernel release from the hashed `bzImage`'s x86 setup header,
the `kernel_version` string at the offset stored at 0x20E plus 0x200.
Run from the AOSP root inside the namespace.

```sh
# Inside the output mapping: OUT_DIR=out-ps4, backed by $nv.
lunch ps4_android-cp2a-eng
"$PS4_PLATFORM/tools/build_product.sh"
```

The first Soong invocation combines the four Ruby applications, Composer3,
allocator, mapper, Vulkan loader and graphics modules with the Android
dependencies needed by Mesa. Meson then builds RADV and RadeonSI against
that output. Every Mesa build also prepares and checks the
[pinned minigbm overlay](hardware/ps4/graphics/mesa/patches/README.md#minigbm)
before Soong and records its digest in the Mesa configuration, whatever
targets follow. The product always installs the minigbm allocator and
mapper. Stage the whole graphics directory, including both patches.

The wrapper stages all five drivers, runs their Android ELF
checks, verifies the completed Mesa record, then runs `droid`. The product inherits Android 17's generic ramdisk
to include first-stage init. It requests separate v4 boot and init_boot
images and a content-sized EROFS system image.

The verifier rechecks the Mesa record and compares packed vendor VINTF,
SELinux policy and init files against staging. The device manifest targets
FCM 202604. The HAL declarations come from the installed service fragments.
The product includes vendor and ODM policy explicitly because the partitions
share system.img. The framework allocator and hwservicemanager provide
the frozen framework compatibility entries used by `vintffm`.

The wrapper runs the following checks after `droid`. Run them directly
after an incremental resume to avoid starting another build. The host
needs `bsdtar`, GNU `readelf`, `fsck.erofs` and a `dump.erofs` that
supports `--cat`. The verifier probes every PATH candidate because lunch
may place an older AOSP host binary ahead of the installed erofs-utils.
Set `PS4_DUMP_EROFS` to a compatible binary to override selection.
From a normal shell, pass the physical NVMe tree. Inside the job, the
same files are available through the relative mapping.
Never pass `$old` outside the namespace. It names the stale HDD tree.

```sh
python3 -B "$PS4_PLATFORM/tools/verify_product.py" \
    /mnt/boot28/cleanroom/android17-full "$nv" "$PS4_KERNEL_SHA256"
```

This uses AOSP's unpacker to compare the kernel and ramdisk with their
product inputs. The verifier checks both v4 headers for Android 17 and
the patch month from Soong. It compares the archived root `/init` with
the installed file and Soong's static x86-64 `init_first_stage` binary.
It checks the first-stage fstab against the device source and rejects the
debug ramdisk marker. The system image must contain the same fstab, both
mount actions, the resize service and the PS4 seeder override. The verifier
also extracts the audio APEX with the product's host `deapexer`,
`debugfs_static` and `fsck.erofs`. It checks AIDL declarations, service
commands, ELF headers, the installed audio policy and the exact mapper
and Gatekeeper service labels.

The EROFS checks cover the PS4 product identity, API 37, x86-64 ABI,
eng variant, full security patch date and `ro.adb.secure=1` in
`/system/build.prop`. They also cover the four locked
Ruby APKs, serviceability JAR, permission files, five Mesa libraries,
graphics services, mapper, allocator and DRM libraries, driver properties,
shipping API 37, board API 202604, VINTF data, vendor policy, framework
allocator, hwservicemanager and the system Vulkan flag cache. The verifier reads the
packed `security.selinux` labels in `system.img`. The same-process HAL
graphics libraries need `same_process_hal_file`. Both allocators, Composer
and hwservicemanager need their domain entry types. Property files
that init loads after `/system/build.prop` may not override
`ro.adb.secure` or the system identity. Later partitions must preserve
the shipping and board API levels, `ro.hardware.vulkan` and
`ro.hardware.egl`. An `import` line in those files fails the check.
The build wrapper checks the [Mesa record](#mesa-graphics) before
`droid` and the product verifier checks it again. Check image freshness,
AVB metadata, repeatability, first-stage mounts and the PS4 loader contract
separately. Inspect embedded metadata with the pinned AOSP tool, for example
`python3 -B "$ANDROID_BUILD_TOP/external/avb/avbtool.py" info_image --image "$ANDROID_PRODUCT_OUT/boot.img"`.
Repeat for `init_boot.img` and `system.img`. Record absent metadata and
check any separate vbmeta descriptors against the intended trust chain.
Listing metadata cannot authenticate a signing key or prove enforcement.
Preserve the incremental tree and build records.

## Android CLI and AOSP build boundary

The installed Android CLI is version `1.1.17205650`. Its help exposes APK/JAR/AAB analysis, SDK management, device UI and profiling, and generic Gradle/Bazel/custom builds. This repository has Soong `Android.bp` modules and no project `.androidconfig`, so use the pinned AOSP checkout's `source build/envsetup.sh`, `lunch`, and targeted `m <module>` commands for platform modules, always with the [explicit `OUT_DIR`](#output-directory-for-every-build). Use the CLI for app artifact inspection and device diagnostics when those workflows are in scope; do not add a second Android app/build workflow to replace its existing features.

## Kernel Kconfig fragments

Apply [Gate 1 in requests.md §7](requests.md#7-kernel-boot-and-cpu-compatibility)
independently of Ruby verification and Android packaging. Follow the
[kernel workflow](docs/BOOT-INTEGRATION.md) for source and artifact checks.

After merging PS4 and Android kernel config fragments and running the
selected tree's `olddefconfig`, compare the resolved `.config` with every
input fragment:

Inputs must use Kconfig assignment or `# CONFIG_... is not set` syntax. The
checker rejects empty files, invalid lines and contradictory entries. Legacy
`scripts/config` command lists such as `ps4-ack.cfg` are not Kconfig fragments;
translate and review their requirements explicitly before merging or checking.
The checked [ACK 6.18.21 candidate fragment](device/sony/ps4/kernel/ps4-ack-android.config)
records the selected ICC-node and security settings. Its native Kconfig trial,
historical deviations and remaining qualifications are in
[boot integration](docs/BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15).
The candidate IOMMU patch has a focused mocked host smoke test. Point
`PS4_ACK_SOURCE` at the unmodified pinned patch-tree source and run:

```sh
PS4_ACK_SOURCE=/path/to/ack/source PS4_ACK_SOURCE_REQUIRED=1 \
  python3 -m unittest tools.tests.test_kernel_iommu_policy -v
```

Without `PS4_ACK_SOURCE_REQUIRED=1` a missing source skips the test
instead of failing it. The test applies the patches to a temporary source
copy and compiles extracted detection and policy functions with mocked
devices. It is not a kernel or hardware test.

The built kernel appends the loader command line after `CONFIG_CMDLINE`.
A loader argument such as `amd_iommu=off` or `iommu=pt` would cancel the
requested isolation. Check the loader's boot-argument file, or a captured
`/proc/cmdline`, against the resolved `.config`:

```sh
python3 tools/kernel/check_cmdline.py /path/to/kernel/.config --loader /path/to/bootargs
python3 tools/kernel/check_cmdline.py /path/to/kernel/.config --proc-cmdline /path/to/cmdline
```

This reads files only. It cannot show what a loader passes at boot.

```sh
python3 tools/kernel/check_fragments.py \
  /path/to/kernel/.config \
  /path/to/ps4.config \
  /path/to/pinned/android-base.config
```

Exit status 1 means a requested setting was dropped or changed. Exit status
2 means an input could not be read or no fragments were supplied. This
read-only check does not build or modify the kernel tree. Its automated tests
use synthetic configs. Run them, including the command-line checks, with
`python3 -m unittest tools.tests.test_kernel_fragments -v`. The selected [ACK build](docs/PS4-GPU-FIRMWARE.md)
also passed the PS4 fragment check. Full source qualification remains open.

## Graphics fences and scanout

Use Android NDK r30, CMake and Ninja. Set ANDROID_NDK_HOME to the NDK root and SYSTEM_CORE to a clean
[AOSP system/core](https://android.googlesource.com/platform/system/core/+/545d2487e38192a2ce25040897ced877cf6b4f53/libsync/)
checkout at Android 17 r1 commit `545d2487e38192a2ce25040897ced877cf6b4f53`.
Set LIBDRM_SOURCE to Android 17 r1 external/libdrm at commit `12b44e2c3b5186a7e84a5f21830b077cb8587861` for the DRM UAPI headers.
Use system/core libsync and libcutils/include. Set MINIGBM_SOURCE to Android 17 r1
external/minigbm at `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` for cros_gralloc/cros_gralloc_handle.h.
Set HARDWARE_INTERFACES to Android 17 r1 hardware/interfaces at
`0162af698935100a590b7359581ac8b1b80693e5` for graphics/mapper/stable-c/include.
Retain upstream license notices with distributions.

```sh
cmake -S hardware/ps4/graphics -B out -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-37 \
  -DCMAKE_BUILD_TYPE=Release -DSYSTEM_CORE="$SYSTEM_CORE" -DLIBDRM_SOURCE="$LIBDRM_SOURCE" \
  -DMINIGBM_SOURCE="$MINIGBM_SOURCE" -DHARDWARE_INTERFACES="$HARDWARE_INTERFACES"
cmake --build out
readelf -h -d out/libps4_fences.so
nm -D --defined-only out/libps4_fences.so
```

The library targets btver2. The host test uses real file descriptors and a simulated
merge failure. It cannot verify Linux sync-file ioctls or GPU presentation.

To build and run every host C unit test at once, configure a separate tree
with the host compiler, not the NDK toolchain. It covers the fence,
scanout, present, HDMI, events, discovery, EDID, present fence and hotplug
tests.

```sh
cmake -S hardware/ps4/graphics -B out/host-tests -DPS4_GRAPHICS_HOST_TESTS=ON \
  -DLIBDRM_SOURCE="$LIBDRM_SOURCE"
cmake --build out/host-tests && ctest --test-dir out/host-tests --output-on-failure
```

The individual commands follow.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$d/tests/include" "$d/fence.c" "$d/tests/fence_test.c" -o out/fence_test
out/fence_test
```

The scanout test intercepts DRM calls at link time.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$LIBDRM_SOURCE/include/drm" "$d/scanout.c" "$d/tests/scanout_test.c" -Wl,--wrap=ioctl -o out/scanout_test
out/scanout_test
nm -D --defined-only out/libps4_scanout.so
```

The presentation test simulates acquire-fence status, page flips and DRM
events. It requires no display device.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/tests/present_test.c" -Wl,--wrap=ioctl -o out/present_test
out/present_test
```

## Android platform modules

In an Android 17 r1 source workspace, place this project's hardware/ps4
directory at the same relative path. With an x86_64 Android product selected,
the Soong module targets are `m libps4_fences libps4_scanout`, run in the
[output mapping](#output-directory-for-every-build). The platform
build uses the vendor interface of libsync and the libdrm_headers module.
The standalone CMake build compiles sync.c directly. Only the standalone
build and an offline platform linkage check have been verified so far.

For HDMI timing selection and synchronous fallback, repeat the presentation
test command with `tests/hdmi_test.c` in place of `tests/present_test.c`.
Both tests link the same present.c implementation and intercept all ioctls.
A flip rejected with `-EINVAL` falls back to a modeset for that frame only.
The next frame tries an event flip again.

The discovery test simulates DRM enumeration, routing, access errors,
disconnects and changing resource and timing counts.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/discovery.c" "$d/tests/discovery_test.c" -Wl,--wrap=ioctl -o out/discovery_test
out/discovery_test
```

The EDID test uses the same discovery code with simulated EDID blobs.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/discovery.c" "$d/tests/edid_test.c" -Wl,--wrap=ioctl -o out/edid_test
out/edid_test
```

Repeat the presentation test command with `tests/events_test.c` and
`out/events_test` to exercise batch reads through a host pipe and simulated
KMS shutdown. No GPU or guest is required.

The Minigbm test uses the upstream Android handle layout with simulated
PRIME, framebuffer registration and GEM close operations.

```sh
d=hardware/ps4/graphics
flags="-Wall -Wextra -Werror -fsanitize=address,undefined"
clang $flags -I"$LIBDRM_SOURCE/include/drm" -c "$d/scanout.c" -o out/scanout_host.o
clang++ $flags -I"$LIBDRM_SOURCE/include/drm" -I"$SYSTEM_CORE/libcutils/include" \
  -I"$MINIGBM_SOURCE" "$d/minigbm.cpp" "$d/tests/minigbm_test.cpp" out/scanout_host.o \
  -Wl,--wrap=ioctl -o out/minigbm_test
out/minigbm_test
```

Exercise mapper ownership with the real AIMapper header, simulated mapper
callbacks and simulated framebuffer registration and removal.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  -c "$d/present.c" -o out/present_host.o
clang++ -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$SYSTEM_CORE/libcutils/include" -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$LIBDRM_SOURCE/include/drm" "$d/client_target.cpp" "$d/tests/client_target_test.cpp" \
  out/present_host.o -Wl,--wrap=ioctl -o out/client_target_test
out/client_target_test
```

## Composer3 client-target adapter

Soong target `m libps4_composer_target` uses Composer3 V5. Build it in the
[output mapping](#output-directory-for-every-build). For standalone
compilation use the platform SDK 37 aidl compiler on PATH and set
FRAMEWORKS_NATIVE to Android 17 r1 frameworks/native at
`ae266dcb706d083868578cfedce381ef44488a07`. Include common/support and
the frozen AIDL definitions in HARDWARE_INTERFACES.

```sh
c=$HARDWARE_INTERFACES/graphics/composer/aidl/aidl_api/android.hardware.graphics.composer3/5
g=$HARDWARE_INTERFACES/graphics/common/aidl/aidl_api/android.hardware.graphics.common/7
a=$HARDWARE_INTERFACES/common/aidl/aidl_api/android.hardware.common/2
dm=$HARDWARE_INTERFACES/drm/common/aidl/aidl_api/android.hardware.drm.common/1
ac=$HARDWARE_INTERFACES/graphics/allocator/aidl/aidl_api/android.hardware.graphics.allocator/3
aidl --lang=ndk --structured --stability=vintf --min_sdk_version=37 \
  -I"$c" -I"$g" -I"$a" -I"$dm" -I"$ac" -h out/gen/include -o out/gen \
  "$c"/android/hardware/graphics/composer3/*.aidl \
  "$g"/android/hardware/graphics/common/*.aidl \
  "$a"/android/hardware/common/NativeHandle.aidl \
  "$dm"/android/hardware/drm/{HdcpLevel,HdcpLevels}.aidl \
  "$ac"/android/hardware/graphics/allocator/*.aidl
cmake -S hardware/ps4/graphics -B out -DCOMPOSER_AIDL_INCLUDE="$PWD/out/gen/include" \
  -DFRAMEWORKS_NATIVE="$FRAMEWORKS_NATIVE"
cmake --build out
```

The archive still requires Android platform linkage. The Linux test uses
upstream NativeHandle.cpp, the scanout sources and real host descriptors.
Mapper callbacks, libcutils storage and device ioctls are simulated.
NDEBUG avoids a glibc and Binder assertion macro conflict. Test checks call
abort directly. Upstream NativeHandle.cpp has a signed comparison warning.

```sh
d=hardware/ps4/graphics
for unit in present scanout present_fence; do
  clang -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
    -c "$d/$unit.c" -o "out/${unit}_host.o"
done
clang++ -std=c++20 -DNDEBUG -Wall -Wextra -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
  -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -I"$LIBDRM_SOURCE/include/drm" -I"$MINIGBM_SOURCE" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$SYSTEM_CORE/libcutils/include" "$d/composer_target.cpp" \
  "$d/tests/composer_target_test.cpp" "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp" \
  "$d/client_target.cpp" "$d/minigbm.cpp" "$d/composer_display.cpp" \
  out/{present,scanout,present_fence}_host.o \
  -Wl,--wrap=ioctl -o out/composer_target_test
out/composer_target_test
```

### Platform C++ linkage

Build the Composer3 adapter with Soong for Android platform integration.
The standalone NDK archive checks compilation. Its libc++ uses
`std::__ndk1`, while the platform allocator and composer AIDL libraries
use `std::__1`. The allocator passes a C++ string across this boundary,
so a successful ELF link alone cannot establish compatibility.

For an offline platform link check, set PLATFORM_CLANG to the Android 17
platform Clang directory, ANDROID_SYSROOT to the API 37 NDK sysroot, and
PS4_PRODUCT_OUT to the output of the matching PS4 platform build. Generate
the AIDL headers above first.

```sh
d=hardware/ps4/graphics
mkdir -p out/platform
for source in "$d"/{composer_display,composer_target,composer_vsync,mapper_allocator,mapper_library}.cpp \
    "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp"; do
  "$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
    -nostdinc++ -isystem "$PLATFORM_CLANG/include/c++/v1" \
    -std=c++20 -O2 -fPIC -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma \
    -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
    -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
    -I"$SYSTEM_CORE/libcutils/include" -I"$LIBDRM_SOURCE/include/drm" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
    -c "$source" -o "out/platform/$(basename "${source%.cpp}").o"
done
vendor=$PS4_PRODUCT_OUT/system/vendor/lib64
system=$PS4_PRODUCT_OUT/system/lib64
"$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
  -nostdlib++ -shared -Wl,--no-undefined out/platform/*.o out/libps4_scanout.so \
  "$vendor"/android.hardware.graphics.allocator-V3-ndk.so \
  "$vendor"/android.hardware.graphics.composer3-V5-ndk.so \
  "$vendor"/android.hardware.common-V2-ndk.so "$vendor"/libcutils.so \
  "$system"/libbinder_ndk.so "$vendor"/libc++.so -ldl -o out/platform/libps4_composer_linkcheck.so
readelf -d out/platform/libps4_composer_linkcheck.so
```

The check links the adapter against platform artifacts. It also passed with
the entire Soong-built `libps4_composer_target.a` and the Soong-built
`libps4_scanout.so` in place of the separately compiled adapter objects and
scanout library. That check used the matching platform Clang and the vendor
`libaidlcommonsupport.a` in place of `NativeHandle.o`. The ELF uses platform
libc++ and has no RPATH or RUNPATH. Runtime loading, service registration
and image integration require separate verification.

## PS4 Android product

Place both `device/sony/ps4` and `hardware/ps4` under an Android 17 r1 source
root. The development selection is `lunch ps4_android-cp2a-eng`.
Use `m libps4_fences libps4_scanout libps4_composer_target` for component
builds, in the [output mapping](#output-directory-for-every-build). The product packages the two shared graphics libraries. The
Composer3 adapter is a static library for the future service executable.

The board uses upstream x86_64 as its native baseline. PS4 graphics modules
use btver2. For [image verification](docs/BOOT-INTEGRATION.md), use the same
`ps4_android-cp2a-eng` product and its actual Android image targets. Check
that each target produces a fresh artifact. Disabled targets and standalone
repacks cannot satisfy Gate 2.

AOSP product resolution and the three Soong module builds passed on Android
17 cp2a. The two shared libraries were installed into the vendor output.
Service registration and runtime display validation are separate.

## Hotplug and mapper loader tests

The hotplug test simulates netlink messages and checks card matching,
sender identity, and truncated messages. It does not open a netlink socket.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined \
  "$d/hotplug.c" "$d/tests/hotplug_test.c" -Wl,--wrap=recvmsg -o out/hotplug_test
out/hotplug_test
```

The mapper loader test simulates Android's HAL loader and checks failure
handling and library lifetime. It uses the pinned platform Binder headers.

```sh
d=hardware/ps4/graphics
clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" -I"$SYSTEM_CORE/libcutils/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  "$d/mapper_library.cpp" "$d/tests/mapper_library_test.cpp" \
  -Wl,--wrap=dlsym,--wrap=dlclose -o out/mapper_library_test
out/mapper_library_test
```

## Present fences

`ComposerDisplay::presentWithFence` waits for a flip event or, after a
legacy modeset, a subsequent vblank. It then exports a signaled DRM sync
object as a sync file. The caller owns the returned descriptor. This
synchronous path requires DRM sync-object support. A timeout or export error
can occur after submission, so continue dispatching events and avoid
resubmitting the frame. The display owner must remain the sole DRM reader.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present_fence.c" "$d/tests/present_fence_test.c" -Wl,--wrap=ioctl -o out/present_fence_test
out/present_fence_test
```

## Android CLI

`android info` and `android sdk list` inspect the CLI and SDK environment.
The platform checkout uses Soong for native module builds. The installed
CLI's project description command expects a Gradle wrapper, which this
platform repository does not use. Build the native targets with the
Soong commands above. Physical deployment and testing need separate explicit
authorization; the startup-menu milestone scopes an authorized first boot but
does not itself grant deployment permission. Focused QEMU verification is
authorized as a secondary check.

## Mesa graphics

The product packages RadeonSI for EGL/GLES and RADV for Vulkan. Build their
Android libraries before building the product image. The Mesa build uses the
platform's `external/mesa3d`, AOSP's libdrm and Android platform libraries,
including `libui` for gralloc mapper 5 and platform `libc++` for ABI
compatibility. Soong builds the native dependencies and the NDK cross-compiles
Mesa. The script requires a clean pinned manifest and the pinned Mesa
revision. It applies the PS4 overlay to a clean Mesa tree and verifies the
exact resulting diff on every run. It also checks the effective
`repo manifest` Mesa revision before Soong and after Meson setup. To run
the same source preparation and checks directly, use
`python3 hardware/ps4/graphics/mesa/provenance.py "$ANDROID_BUILD_TOP"`.
That run checks the minigbm overlay too. The `--minigbm` option is
accepted for compatibility and has no effect.
Keep Git and repo on PATH. Use a clean staging view without the legacy
`vendor/boot28/mesa/Android.bp` prebuilts. They install to the same five
paths as the canonical Mesa modules. Preserve the legacy tree separately.
The script checks for the selected tree’s mapper 5 source in Meson’s
compilation database because the `ui` dependency is optional upstream.
This is a configuration check. It cannot verify mapper operation. Verify the driver-reported
Vulkan API, Android-required extensions, external memory/fence paths and dEQP
level before adding Vulkan feature XML or enabling HWUI/SurfaceFlinger Vulkan.
RADV's inspected source supports GFX6/GFX7 at Vulkan 1.3 outside `ANDROID_STRICT`
and caps strict builds at 1.1. The source's Meson `android-strict` option
is pinned to true on both setup and reconfiguration. Meson introspection
must confirm it before compilation. The script first writes the record as
`$OUT_DIR/ps4-mesa/configuration.pending.json`. Only a complete,
successful `build.sh` run writes `$OUT_DIR/ps4-mesa/configuration.json`.
That record adds an `artifacts` map with the SHA-256 of each of the five
staged libraries. Each run first deletes the previous prebuilts and
record. A run that fails or is interrupted before staging leaves no
prebuilts. One that stops later, for example in the Soong ELF checks,
can leave staged prebuilts without `configuration.json`. Either way no
complete record exists, and `--verify` rejects the libraries. Before
packaging with `droid`, check the record against the staged libraries:

```sh
python3 hardware/ps4/graphics/mesa/provenance.py --verify "$nv/ps4-mesa"
```

Use the physical tree from a normal shell, or `"$OUT_DIR/ps4-mesa"`
inside the [output mapping](#output-directory-for-every-build). The
record covers source, option and artifact checks. It cannot verify
driver operation. The archived product8 prebuilts predate
this record format. `--verify` rejects them because their record does
not match the current minigbm pins. The [product10 library record](hardware/ps4/graphics/mesa/patches/README.md#product10-libraries)
identifies the newer verified staging set.
GFX6 compute queues are disabled in that snapshot because of a possible hang.
Android 17's Vulkan loader provides required presentation extensions behind aconfig flags:
`present_mode_fifo_latest_ready_ext2`, `present_id2_khr`, and
`vk_khr_present_wait2_gpu`. The product verifier compares the image and
staged `system/etc/aconfig_flags.pb` and runs the product host `aconfig`
tool to check that cp2a sets all three to enabled and read-only. Verify
the actual driver and loader behavior separately. RADV source includes Android
AHardwareBuffer support for Android API 26+, but its comments also require
kernel support for working exposure. These facts do not establish PS4 runtime
compatibility or Android 17 Vulkan conformance.

### Vulkan versus GLES performance capture

After the relevant runtime test is authorized, compare Vulkan and GLES on the
same PS4, image revision, display mode, resolution and repeatable application
scene. Capture the same duration several times and record median and tail frame
times, missed frames, CPU thread time, available GPU counters, Vulkan CPU
timing, process/system memory, and buffer/fence behavior. Do not infer zero-copy
from API selection or memory totals alone. Use the installed Android CLI's
Perfetto system trace for these signals:

```sh
android profiler systemtrace prepare --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --package "$APP_ID" --preset graphics \
  --enable cpu.sched,cpu.slices,gpu.frame-lifecycle,gpu.counters,gpu.memory,vulkan.cpu-timing,memory.process,memory.system
android profiler systemtrace start --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --duration 30 --output "$TRACE_OUTPUT"
```

The CLI exposes these trace categories, but actual PS4 measurements remain
uncollected until an authorized hardware run. Host/QEMU traces cannot prove PS4
GPU performance.

Inside the [output mapping](#output-directory-for-every-build), after
selecting `ps4_android`, set `ANDROID_NDK_HOME` to an NDK with the
Android 37 x86_64 toolchain and run

```sh
hardware/ps4/graphics/mesa/build.sh
```

Meson, Ninja, pkg-config, Python with Mako and PyYAML, and patchelf must be
available. Set `MESON` if the Meson executable is outside PATH. The script
uses the Android 17 AOSP linker for the platform's LLVM bitcode libraries.
Set `PS4_MESA_PLATFORM_LD` if the checkout uses a different linker version.
The script compiles Mesa C++ against the platform Clang's libc++ headers,
in the order Soong uses for the platform libc++ module. It reads the Clang
version from `LLVM_PREBUILTS_VERSION`, or else asks Soong for
`RELEASE_BUILD_CLANG_VERSION` with `soong_ui.bash --dumpvar-mode`. Earlier
builds used the old `external/libcxx` headers. Product10 compiled against
the matching platform headers, linked all five libraries and passed the
Android ELF checks.
The staged libraries are written under `$OUT_DIR/ps4-mesa/prebuilts` and
installed by the product's normal build rules. `libgbm_mesa.so` is not
built. Enabling it currently breaks PS4 scanout; see the
[minigbm notes](hardware/ps4/graphics/mesa/patches/README.md#minigbm).

Compilation and packaging do not establish PS4 GPU operation. The current ACK
6.18.21 candidate embeds its AMDGPU firmware in the built-in firmware table,
and the integrated product build receives the hash-verified kernel artifact.
Verify those inputs in the completed product images. GPU initialization,
firmware provenance for all ASIC revisions, buffer allocation, scanout,
Android presentation and physical operation remain open. See the
[PS4 GPU firmware and initialization record](docs/PS4-GPU-FIRMWARE.md).
