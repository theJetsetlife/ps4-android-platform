# Product 35 source replay

This recipe targets Android 17 `ps4_android-cp2a-eng` on a Linux x86-64
host. Use **new directories**. It never installs to a disk or boots a console.
Keep the build machine's private ADB key, credentials, signed binaries, raw
images, console logs and firmware outside this checkout.

## What is pinned

* [default.xml](default.xml) and [manifest.commit](manifest.commit) reconstruct
  the original local manifest Git identity required by Mesa. The Linux client
  selects 1,084 projects. Three Darwin projects are excluded.
* [projects.lock](projects.lock) records project path, base commit, resulting
  source tree ID, SHA-256 and patch file for each of 21 changed AOSP projects.
  These are cumulative diffs against the manifest. They include untracked
  sources such as the Ruby task metadata classes and the PS4 storage guard.
  Do not also apply the individual historical Android patches. The integrated
  graphics wrapper owns the separate Mesa and minigbm patches.
* [kernel.sh](kernel.sh) starts at the Android common parent
  `3938c8d97142d5cf31543aa96f864a2cf832dda0`. It uses a temporary index
  to reconstruct the PS4 kernel tree, including local changes not present
  in the historical PS4 commit. It checks the base tree, applies the two
  diagnostic patches, checks the resulting tree, installs verified firmware
  and compares the resolved config before and after Kbuild. Use the resulting
  source directly. Do not apply any additional historical kernel patches.
* [firmware.sha256](firmware.sha256) identifies 39 required payloads. Supply
  the exact files at the listed relative paths, including the 25 AMDGPU files.
  The original source is the private build's `ps4-abgr-src/firmware` directory.
  The alternate all-models and final bundles each matched only 30 of 39
  hashes. The hashes alone cannot recover these files.
* The [Ruby recovery lock](../../device/sony/ps4/ruby-17068098.lock.json)
  and [source verification guide](../../BUILDING.md#googlebook-ruby-source-verification)
  identify the private inputs. Use a verified extracted Ruby 17068098 tree
  containing `system_a/system`, `product_a` and `system_ext_a`. The staging
  tool checks all selected APKs, the serviceability JAR, the APEX and its
  embedded GMS APK. It uses dump.erofs before Android host tools exist.
  Use `--host /path/to/out/host/linux-x86/bin` to use deapexer instead.

## Host and checkout

Install the normal AOSP and Linux Kbuild prerequisites including Git, repo,
Python 3.11 or newer, bison, flex, bc, pahole, libelf, OpenSSL, bubblewrap,
Ninja, pkg-config, patchelf, erofs-utils with dump.erofs --cat, dosfstools,
mtools, util-linux, gdisk and e2fsprogs. The reference host used NDK
30.0.16248370, Ninja 1.13.2 and Clang r584948b from the Android tree.
Reserve room for sources, intermediate outputs and at least 48 GiB free
before packaging. Keep the platform repository **outside** the AOSP tree.

Set the following paths to local absolute paths. Run the shell commands in
order in the same Bash session. The first command runs in this Git checkout.

```bash
set -eo pipefail
export PS4_PLATFORM="$(git rev-parse --show-toplevel)"
kit="$PS4_PLATFORM/reproduce/product35"
work=/path/to/new-workspace
ruby=/path/to/verified-ruby-17068098/tree
fw=/path/to/verified-kernel-firmware
export ANDROID_NDK_HOME=/path/to/android-ndk-r30
mkdir "$work"
top="$work/android"
"$kit/manifest.sh" "$work/manifest"
mkdir "$top"
cd "$top"
repo init -u "file://$work/manifest" -b boot28-pinned --no-clone-bundle
repo sync -j4 --no-clone-bundle
python3 "$kit/apply.py" "$top" --apply
python3 "$kit/stage.py" "$top" "$ruby"
```

To provision ADB for the original development workflow, append
`--adb-public-key "$HOME/.android/adbkey.pub"` to the staging command.
Omitting this optional host-specific input changes the image. The script
refuses to replace existing PS4 directories. The patch command requires
clean projects, preflights all patches and uses the Git index to verify
each resulting tree. If interrupted, inspect and preserve existing work
and restart in a separate checkout.

## Kernel and product

```bash
git init "$work/ack"
git -C "$work/ack" fetch --depth=1 https://android.googlesource.com/kernel/common 3938c8d97142d5cf31543aa96f864a2cf832dda0
"$kit/kernel.sh" "$work/ack" "$fw" "$top" "$work/kernel"
export PS4_R8_API37="$work/r8"
git init "$PS4_R8_API37"
git -C "$PS4_R8_API37" fetch --depth=1 https://android.googlesource.com/platform/prebuilts/r8 7966fc3f199dd167c1a7acc9ea5fa62241e58b7a
git -C "$PS4_R8_API37" checkout --detach FETCH_HEAD
python3 -m venv "$work/venv"
source "$work/venv/bin/activate"
python3 -m pip install meson==1.12.1 Mako==1.4.3 MarkupSafe==3.0.4 packaging==26.4 ply==3.11 PyYAML==6.0.4
export MESON="$work/venv/bin/meson"
kernel="$work/kernel/out/arch/x86/boot/bzImage"
python3 "$kit/verify_kernel.py" "$work/kernel/out"
PS4_KERNEL_SHA256=$(sha256sum "$kernel" | cut -d' ' -f1)
export PS4_KERNEL_SHA256
"$kit/build.sh" "$top" "$kernel" "$work/package"
```

The command selects the digest of the freshly compiled image after checking
its kernel payload. The original Product 35 bzImage SHA-256 is
`eadceea70c3b86e1c2e2b99dd6f7eac92a66913dfaabcc52c0b0604772ce7885`.
The independent replay produced
`1fd87ad00cd96866d876f96d2445565a261ca286d339274331a857d0841070f1`.
[The Kbuild time inputs](replay-time.mk) preserve the original temporary
banner and default ramfs timestamps separately from the final kernel banner.
Across 73,993,664 bytes of uncompressed vmlinux.bin, only the three GNU
build IDs differed. All 1,210,824 bytes of relocation records matched.
The compressed length changed by four bytes, changing the setup header's
payload length and kernel info offset. [The comparison](verify_kernel.py)
ignores only the three 20-byte IDs in memory and verifies the remaining
payload and relocations. It does not validate a complete bzImage by itself.

The wrapper uses relative `out-ps4`, checks packed resources and invokes
the AVB and raw packaging checks. Optional netconsole settings are local
diagnostic inputs. See [the package guide](../../docs/BOOT-INTEGRATION.md#packaging-a-private-test-image).
The clean build does not bake another developer's network addresses into
the diagnostic volume.

## Validation boundary

Use `python3 verify_desktop.py /path/to/out-ps4` for the packed resource
check. This reads the EROFS image, resolves the actual launcher overlay
against NexusLauncher and checks HDMI, desktop, taskbar and SystemUI policy.
The [test guide](../../BUILDING.md) covers additional host and device tests.
The engineering tests that require PS4_ACK_SOURCE use the tree *before*
the two diagnostic patches, with the original IOMMU policy. The kernel
recipe checks that intermediate tree ID before moving on.

A source match does not guarantee identical binary hashes. Timestamps,
filesystem identities, signing inputs, host tooling and the optional ADB
key can change outputs. A separate clean build and byte comparison are
required for a bit-for-bit claim. A physical test is required to confirm
taskbar creation, Recents, HDMI stability, networking and input.

## Product 35 verification record

The [reference hashes](reference-images.json) cover the private development
image and its seven populated GPT partitions. The two packaging runs used
the same built Android outputs and original kernel. A separate checkout
produced an identical manifest and `cmp` confirmed that all 19,858,980,864
bytes of the two raw files matched.

To create `repeat`, run the same package command with a fresh destination
after the first build, without rebuilding Android between runs:

```bash
python3 -B "$PS4_PLATFORM/tools/package_ps4.py" "$top" "$top/out-ps4" "$PS4_KERNEL_SHA256" "$work/repeat"
```

Compare repeats with:

```bash
cmp "$work/package/sha256.json" "$work/repeat/sha256.json"
cmp "$work/package/ps4-android17-cp2a-eng.raw" "$work/repeat/ps4-android17-cp2a-eng.raw"
```

The original development build includes an operator-supplied ADB public
key. The diagnostic netconsole FAT image is separate from the standard
raw image. Do not publish the development build. No second clean Android
compilation was performed. The live NVMe output alone occupied 108 GiB and
available space could not accommodate another full build plus packaging.
