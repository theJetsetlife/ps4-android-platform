# Rebuild PS4 Android

Use a dedicated Linux x86-64 build host. The script writes a **new directory**
and never installs to an SSD. Keep the platform checkout outside the new
workspace. Allow space for the Android source, build outputs and packaging.
The reference outputs alone exceeded 108 GiB. Reserve at least 48 GiB
additional free space before packaging.

## Choose a target

| Argument | Source | Evidence |
| --- | --- | --- |
| `36` | [Desktop baseline](product36/README.md) | [Private image hashes](product36/reference-images.json) and a Slim boot |
| `37` | [Desktop launch candidate](product37/README.md) | Source replay and incremental SystemUI compilation only |
| `38` | [OpenBook + Linux 7.3 + ARM64](product38/README.md) | Current. Boots on the Fat, Slim and Pro; the latest r5.5 patches still need a full build |

The [Product 35 kit](product35/README.md) supplies the common manifest,
kernel and Android patch series. For historical Product 35 checkout
`2916e39b95daff9302d7e8c53972350dbbd62358` separately. For the exact
Product 36 repository snapshot use `cf1878abf3a3f74d0882b149183814ab73665582`
and its manual instructions. The wrapper below lives on the newer branch.

## Inputs

1. Install the [host prerequisites](product35/README.md#host-and-checkout).
   Configure Git identity for repo, Python 3.11+ with venv and pip, and
   NDK `30.0.16248370`. Network access to Android sources and PyPI is required.
2. Supply the extracted [Ruby 17068098](../BUILDING.md#googlebook-ruby-source-verification)
   directory containing `system_a/system`, `product_a`, `system_ext_a` and, for `38`, `vendor_a`.
   Keep signed apps and the service APEX outside this repository.
3. Supply the firmware root matching all [45 hashes](product38/firmware.sha256) for `38`, or the
   [39 older ones](product35/firmware.sha256) for `36` and `37`.
   A list of hashes cannot recreate missing firmware.
4. For authorized development ADB, optionally export `PS4_REPLAY_ADB_PUBLIC_KEY`
   with the absolute path to your own `adbkey.pub`. This changes the image.

## Run from a clean platform clone

Replace the example paths with local absolute paths. Use Bash and preserve
the log outside the new workspace. Do not run a second build on an active host.

```bash
set -eo pipefail
export ANDROID_NDK_HOME=/opt/android-ndk-r30
work=/build/ps4-36
ruby=/private/ruby-17068098/tree
fw=/private/firmware
./reproduce/build.sh 36 "$work" "$ruby" "$fw" 2>&1 | tee "$work.log"
```

The [wrapper](build.sh) records the platform commit and selected revision,
checks input hashes, reconstructs the manifest, applies the staged changes,
builds ACK and Android and verifies the package. Choose `37` and a different
new directory for the candidate. If a step fails, keep its outputs and log.
See [incremental builds](../BUILDING.md#incremental-image-build) before resuming.

## Verify independently

```bash
python3 -B reproduce/check.py --aosp "$work/android" --ack "$work/ack"
python3 -B reproduce/product36/verify.py "$work/android/out-ps4"
sha256sum -c "$work/SystemUI.sha256"
cat "$work/package/sha256.json"
```

The first command reads the pinned Git objects using temporary indexes.
It checks all 1,084 Android revisions, reconstructs 21 modified project
trees and both framework revisions, then checks the two ACK trees. It
does not certify local uncommitted edits. Without arguments it checks
the manifest identity, 21 project patch hashes, the animation and
[desktop and kernel input hashes](inputs.sha256).

The raw file is `package/ps4-android17-cp2a-eng.raw` under the workspace.
Its 1.75 GiB userdata seed requires [target preparation](../docs/BOOT-INTEGRATION.md#packaging-a-private-test-image)
for the development layout. Do not use this guide to flash a disk.

## Reproducibility limits

- **Checked:** the kernel source (`#94`, tree `dec45db3...`) and all 34 patched Android projects are recreated
  from public commits and this repository alone. Commands: `reproduce/check.py --mainline "$mainline"` and
  [check_android.py](product38/README.md#clean-room-check). The real
  `apply.sh` was also run on clean copies of the projects and gave the same trees.
- **Kernel build:** `kernel.sh` was run from start to finish. The result has the same configuration, symbols and
  name as our `#58` and passes the module check. It was not byte-identical, and it was not started on a console. Repeat this with `#94`.
- **Not checked:** a complete `./reproduce/build.sh 38` on a clean host, from `repo sync` to the packed image,
  has not been run from start to finish.
- **Not in the repository:** the Ruby 17068098 image and the 45 firmware files. Both are locked by hash.
- **The prebuilt kernel** in `device/sony/ps4/kernel/prebuilt-7.3` is replaced by `#94` before the release. `build.sh 38` builds and uses `#94`.
- **Releases** are built with [build_release.sh](../tools/release/build_release.sh) in a tree that is already
  patched and staged. It runs the clean-room check first. Release and OTA signing keys stay private, so your
  images carry your own signatures.
- [Product 35 packaging](product35/README.md#product-35-verification-record)
  matched byte for byte using the same compiled outputs. An independent
  kernel replay differed in three build IDs. Host tools, timestamps,
  signing and local ADB inputs can change the image. Preserve the commit,
  kernel digest, SystemUI digest, build log and package hash list for comparison.
