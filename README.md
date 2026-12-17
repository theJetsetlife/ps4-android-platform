# PS4 Android Platform

A native x86-64 Android 17 (API 37) desktop port targeting original, Slim
and Pro PlayStation 4 systems. This repository contains the PS4 device
configuration, hardware services and build tools. The full AOSP source tree
and proprietary Googlebook Ruby inputs are separate.

**2026-12-17 checkpoint.** Product10 uses relative `out-ps4` on NVMe.
The scratch run passed kernel extraction, VINTF and image packaging with
retained inputs. Check the [live job](BUILDING.md#nvme-resume) for fresh
Mesa and product results. Physical boot remains unverified.

Start with the [engineering handoff](docs/HANDOFF.md). Claude sessions
should also read [CLAUDE.md](CLAUDE.md).

## Platform status

| Area | Current evidence | Still to verify |
| --- | --- | --- |
| Graphics | Android 17 Mesa is pinned at `875160ed32cc5bc32777fa04870a0a57ed38c987` with a hash-checked PS4 overlay. RADV, RadeonSI, EGL and GLES passed the integrated graphics build. Composer3 acquire-fence handling and host regression coverage are present. | Installed artifact verification, GPU capabilities, buffer and fence interoperability, and HDMI output. Vulkan is not forced for HWUI or SurfaceFlinger. |
| [Ruby Desktop](docs/RUBY-DESKTOP.md) | Input hashes and signatures were checked for build `17068098`. All four staged APKs for setup, login and the launcher match the input hashes. | Final image contents, permissions, desktop services, native bridge compatibility and runtime behavior. |
| [Kernel](docs/BOOT-INTEGRATION.md) | ACK 6.18.21 Kbuild completed with the PS4 IOMMU policy patch; release is `6.18.21-ps4-boot-test+`. The patch has no effect on Baikal, where the pinned tree skips AMD IOMMU detection. An unbuilt Baikal detection candidate is recorded in [boot integration](docs/BOOT-INTEGRATION.md). The exact kernel artifact is SHA-256 checked before product linkage. `tools/kernel/check_cmdline.py` checks that loader arguments keep the built-in isolation. Linux 7.3.0 remains a separate experiment. | Kernel configuration/artifact qualification and hardware DMA validation remain incomplete. |
| Product images | The product requests v4 `boot.img`, `init_boot.img` and EROFS `system.img`. It selects Android 17's generic ramdisk for first-stage init. | Verify image freshness, contents, AVB metadata and reproducibility. The actual PS4 boot chain, partition layout and loader requirements remain unqualified. |

The kernel's Liverpool/Gladius firmware request paths and built-in firmware
embedding have been checked against the current `bzImage`. Provenance for an
alternate set of nine differing GPU firmware blobs, per-console revision
mapping, and runtime operation on Aeolia, Belize and Baikal remain open. See
[GPU firmware and initialization evidence](docs/PS4-GPU-FIRMWARE.md).

## Build the Android product

For a separate build after the current job has ended, follow [BUILDING.md](BUILDING.md) to prepare the Android 17 checkout,
Mesa toolchain, verified Ruby inputs and dedicated output directory.
Never build into the checkout's default `out`. It links to the legacy
BOOT28 output. Use the [output mapping](BUILDING.md#output-directory-for-every-build)
so `OUT_DIR` is set before `lunch`. With the Android environment sourced
and `PS4_PLATFORM` pointing to this repository, run from the AOSP root:

```sh
lunch ps4_android-cp2a-eng
"$PS4_PLATFORM/tools/build_product.sh"
```

The [integrated build](BUILDING.md#integrated-product-build) builds Android
dependencies and Ruby modules together, stages the Mesa drivers, links the
hash-verified ACK kernel, then runs `droid`. On success it compares the
packed kernel, ramdisk and first-stage init against their build inputs.
It checks Android 17 metadata, ADB authentication settings, Ruby and
graphics files inside the images. Preserve build outputs for incremental
work and keep images out of Git as described in [requests.md](requests.md).

Kernel qualification and compilation can proceed independently of Ruby
integration and Android boot-image packaging. Product image builds are
permitted for verification during integration. A successful build alone
cannot establish PS4 boot compatibility. Physical deployment and testing
require separate authorization.

Contributors should read [AGENTS.md](AGENTS.md), the [project requirements
and acceptance gates](requests.md) and the [architecture](docs/ARCHITECTURE.md).

## Display integration reference

The x86-64 Jaguar fence library merges display synchronization fences.
It borrows input descriptors and transfers ownership of the result to the caller.

The scanout library registers single-plane linear XRGB8888, ARGB8888, XBGR8888 or ABGR8888
buffers through DRM ADDFB2. It requests the explicit linear modifier first.
If the driver rejects that with `-EINVAL` and reports
`DRM_CAP_ADDFB2_MODIFIERS=0`, the library registers the linear buffer with
the implicit layout. The fallback is host-tested only and remains unconfirmed
on PS4 hardware. The allocator owns the GEM handle. The caller must retire the framebuffer before removal.
The legacy KMS path uses the primary plane.

For DMA-BUF import, serialize calls to `ps4_import_framebuffer` on a dedicated
KMS file description. A duplicate of an allocator fd shares its handle table
and is unsuitable. Pass zero for the layout handle. The function borrows both
descriptors and releases the temporary GEM handle after registration. Check
the return value for registration and `cleanup_error` for handle disposal.
A cleanup failure requires retiring any created framebuffer and reopening the
connection before further imports.

Queue flips and dispatch individual DRM events on one display thread. Use a
unique increasing cookie per connection. A pending acquire fence returns
`-EAGAIN`. Wait for readiness outside the display lock before retrying.
Keep both framebuffers alive until a matching flip event identifies the old
one for retirement. A missing event leaves the flip pending. The caller must
handle device teardown and hotplug. No present fence is synthesized.

At startup call `ps4_discover_hdmi` on the KMS master with the target size.
It probes HDMI-A, reuses the bound CRTC or selects an idle compatible one,
and returns a progressive timing. Retry discovery on `-EAGAIN` after a
topology change. The Composer3 service also retries `-EAGAIN`, `-ENODATA`,
`-EBUSY` and `-EINTR` on a backoff without waiting for a new uevent. Drain pending flips and tear down the old display before
rediscovery. Keep the connection-wide event cookie increasing across probes.
Supply a framebuffer of the selected size. The selector prefers a
progressive sink-preferred mode, then the highest refresh rate at that size.
Call `ps4_present_hdmi` with the same timing until a mode change. A return of
1 means SETCRTC completed synchronously. A return of 0 requires a matching
flip event. If a same-mode event flip returns EINVAL, the library uses
SETCRTC for that frame only and tries an event flip again on the next
frame. Hardware validation remains pending.

On a dedicated flip-event connection, call `ps4_dispatch_flips` from the
display thread when the fd becomes readable. It consumes one batch and
returns 1 only when a matching event retires a framebuffer. Use
`ps4_complete_flip` instead when an existing event loop owns DRM reads.
If a malformed batch consumes a completion, keep both buffers alive until
the connection is torn down. For normal shutdown, drain the pending flip,
call `ps4_disable_hdmi`, then remove the returned nonzero framebuffer.
A failed disable leaves the display state and framebuffer ownership intact.

For Android 17 r1 Minigbm, pass a mapper-imported handle to
`ps4_import_minigbm` under the same serialization and cleanup rules.
The adapter borrows the first plane fd and excludes the optional metadata
region from scanout bounds. Keep the imported buffer alive until retirement.
The adapter depends on this allocator's private handle layout. The mapper
and composer must keep these handles valid throughout scanout. Format support
depends on the display controller.

For raw composer client targets, use one zero-initialized `ps4_client_target`
per slot. Pass the loaded Minigbm AIMapper and the output's display state to
`ps4_import_client_target`. Present the returned framebuffer only on success.
Keep the mapper, display and KMS connection alive until
`ps4_release_client_target` succeeds. Release returns `-EBUSY` while the
framebuffer is queued or active. After a failed import, check `cleanup_error`
and release any populated slot. A GEM close failure requires connection
recovery. The [mapper loader](hardware/ps4/graphics/mapper_library.cpp) and
[display adapter](hardware/ps4/graphics/composer_display.cpp) implement
mapper loading and client-target preparation.

For Composer3 Buffer commands, initialize a `ps4_target_cache` with the
negotiated number of empty slots. Bind it to one display and KMS connection.
Call `ps4_resolve_target` with the slot index and optional handle. A null
handle reuses that slot's buffer. Pass each command's acquire fence separately
to presentation. Replacing a slot can displace both an active frame and a
pending flip. Call `ps4_collect_targets` after flip completion or a synchronous
modeset to retire displaced buffers. After disabling the output, call
`ps4_clear_targets` before freeing slot storage. A failed clear can partially
release the cache and must be retried before discarding it.

The Composer3 V5 adapter accepts the generated `ClientTarget.buffer` in
`ps4::prepareTarget`. It retains a private acquire fence and borrows parcel
descriptors only during import. Call `ps4::presentTarget` before
changing the slot. Retry an unsignaled acquire fence after readiness on the
display thread. Successful submission consumes the prepared target. For
queued flips, use `ps4::dispatchTarget` on the dedicated DRM connection.
Both operations report deferred cleanup errors separately so callers can
retry collection without resubmitting a frame. The service remains responsible
for display validation, color handling, damage, scheduling and present fences.

The legacy client target must match the HDMI mode dimensions. Rebuild the
scanout library and its consumers together when updating the import and
slot structures. Call `ps4::waitForTarget` with a positive timeout and the
submitted cookie only from the one thread that touches the cache, output and
KMS fd. A caller that shares them with other threads keeps its lock held
while it waits. `ComposerClient::executeCommands` does this, so vsync and
hotplug processing and other users of that lock wait up to the timeout,
1000 ms in the service. Timeout keeps the flip pending. Continue dispatching late events before releasing
buffers. The legacy flip event provides no Android sync-file present fence.

If a DRM connection must be abandoned after an event error, stop its event
reader and close every descriptor sharing that DRM file description. Then
call `ps4_clear_closed_targets` to release the mapper imports. Retry any
failed release before discarding the cache. Rediscover the output and
initialize a fresh cache for the new connection.
