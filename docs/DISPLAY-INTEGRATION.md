# PS4 display integration

See the [current hardware checkpoint](HANDOFF.md) for the tested image and
[replay guide](../reproduce/README.md) for the active build procedure.
The investigations below retain their original build context.

## Product 38 HDMI line-0 VSYNC resync and Mesa3D GCN2 fixes

Live HDMI capture (`/dev/video2`, YUYV 4:2:2 1080p60) compared row-by-row against
`adb screencap` on the PS4 Slim (Baikal, `0x1002:0x9923`) proved that a thin 1-pixel
white line across `y=0` was row `1079` (the white taskbar) wrapping vertically onto `y=0`
on ~1 in 4–5 modesets and staying locked across recaptures until the next modeset, while
Android's framebuffer remained clean at `y=0`.

Two kernel bugs in the DCE8 / MN864729 modeset path caused the 1-line phase lock:

1. `drm_crtc_helper_set_config()` called `dce_v8_0_encoder_dpms(ON)` twice (in `commit()`
   and again 11 ms later in `drm_helper_connector_dpms(ON)`). On the second call,
   `ps4_bridge` skipped because it was already enabled, but `amdgpu_atombios_encoder_dpms(ON)`
   ran a 3rd `amdgpu_atombios_dp_link_train()`, stopping and restarting DP video mid-frame
   while MN864729 was live.
2. `ps4_bridge_retrain_dp()` ran after `ps4_bridge_enable_mn864729_video()` unmuted HDMI,
   restarting DP video without resetting the MN864729 video input FIFO or re-latching
   `UPDCTRL` on VSYNC.

[android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch](../patches/kernel/android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch)
(built into `bzImage #14`) makes `dce_v8_0_encoder_dpms(ON)` a no-op once
`ps4_bridge_legacy_is_enabled()` is true and adds `ps4_bridge_resync_mn864729_video()`
(`TSRST_FIFOSRST | TSRST_VIFSRST` + `UPDCTRL` on VSYNC `0x10f6 & 0x80`) right after
`ps4_bridge_retrain_dp()`.

Separately, an audit against the AMD Sea Islands ISA identified three Mesa3D Liverpool
GCN2 defects fixed in [mesa3d-ps4-liverpool-gcn2-fixes.patch](../patches/android17/mesa3d-ps4-liverpool-gcn2-fixes.patch)
(physically validated on PS4 Slim): Liverpool 128 KiB/TCC L2 cache sizing (`ac_gpu_info.c`),
14-bit SDMA 2.0 copy limits (`si_sdma_copy_image.c`), and 2-SE VGT workarounds
(`si_state_draw.cpp`, `radv_cmd_buffer.c`, `radv_pipeline_graphics.c`).

The [graphics path](ARCHITECTURE.md#graphics-path) ends with a client
target supplied by SurfaceFlinger. Composer3 imports that target, associates
it with a framebuffer, and requests scanout on the PS4 HDMI output. Product
27 reached Ruby setup and continued page flips. The previous SurfaceFlinger
abort during EGL initialization was traced to the missing mapper service and
was fixed before Product 27. During the Personal/Work setup transition the
screen briefly went black and redrew. The early netconsole interval showed no
GPU reset or HDMI link retraining. Offline observations recorded `mCurrentFocus=null`
while the desktop welcome activity remained focused, at the same time as
repeated launcher taskbar crashes for a missing framework dimension. The later
SetupWizard network/check-in activity then crashed on a null `WifiManager`.
These user-space failures align with the blank/redraw sequence. Product 28 diagnostic
reached welcome without either earlier crash signature. It also exposed a
separate launcher search crash and taskbar issue.

The 841×1080 Ruby animation is centered on 1920×1080 and requests 60 fps.
Netconsole recorded one 96.796 s run ending normally at 150.093 s.
Successive 20 s windows beginning at 76, 96 and 116 s averaged 58.00,
40.09 and 58.24 page flips/s. These are kernel flip requests. They do
not establish unique frames or steady desktop performance. A later wake
restored a visible ADB capture despite DP clock-recovery errors. Confirm
physical HDMI recovery independently.

## Product 31 horizontal bands

The Slim operator reports brief full-black flashes during boot animation
and throughout setup. The 30 fps camera captured partial darkening across
the full display width. No single recorded frame was uniformly black.
Across 606 camera frames, examples at 0.964, 5.034
and 17.300 seconds span the wallpaper and dialog. Both neighboring frames
look normal in each example. The image remains aligned through the band.
This differs from the sustained black screen when SystemUI lost focus.
The phone's exposure can affect the captured shape and duration.

SurfaceFlinger reported RadeonSI on Liverpool and a 16,666,667 ns display
period. Composer waits on acquire fences and requests a page-flip event
without the async flag. The approximate video window (754–775 s uptime)
contained 700 netconsole flip requests, no reported GPU reset, DP retraining
or unexpected flip IRQ. During 60–235 s of boot, dmesg logged 111 unexpected
flip IRQs. Neither count measures successful unique frames. The kernel skips
`dce_v8_0_bandwidth_update` for both PS4 ASICs. There is no direct evidence
of underflow yet. Leave those clock and watermark calculations alone until
instrumented. Compare synchronized pre-scanout capture and HDMI capture,
check underflow status at matching vblanks and repeat through idle desktop.

### Product 31 crash evidence and next measurement

Read-only inspection of the Slim SSD found no native tombstones in
`/data/tombstones` or the vendor tombstone tree. DropBox had six Play Store
and five desktop setup Java crashes, all outside the approximate camera
interval of 04:12:16–04:12:38 local time. Its six ANRs occurred earlier.
The 385.808 s memory report listed SurfaceFlinger and Composer3 alive and
3,621,644 KiB free. These observations do not exclude a transient display
failure without process death.

The optional [PS4 DCE8 diagnostic](../patches/kernel/diagnostic/ack-6.18.21-ps4-scanout-sample.patch)
applies alongside the netconsole ordering patch. At submitted flip IRQs on
head 0 it compares the address in use to the requested address, without
logging either. `PS4 DCE8` lines contain cumulative observations. Flags 1,
2 and 4 indicate a pending update, address mismatch and DMIF underflow
respectively at that sample. Compare deltas against filmed blackouts.
A latched global underflow bit can count repeatedly. Register reads can also
change timing. Compare a control boot before changing display behavior.

## Before debugging scanout

Check that the allocator publishes `IAllocator/default` and that the matching
`mapper/minigbm` lookup succeeds. Android 17's Gralloc5 loader obtains the
mapper suffix from the allocator and uses the service manager to open the
passthrough library. The vendor service context must resolve to
`hal_graphics_mapper_service`. The mapper library itself needs
`same_process_hal_file`. Confirm access to the AMD PCI identity files and
look for a stable SurfaceFlinger PID before diagnosing flips or fences. Do
not attribute Android activity changes or display redraws to GPU faults
without matching timestamps and kernel evidence. The Product 27 VMID fault
came from a prohibited SAMU probe and is not a valid scanout test.

## Framebuffer and fence ownership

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

## Mode selection and flip completion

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

## Mapper imports and slot reuse

For Android 17 r1 minigbm, pass a mapper-imported handle to
`ps4_import_minigbm` under the same serialization and cleanup rules.
The adapter borrows the first plane fd and excludes the optional metadata
region from scanout bounds. Keep the imported buffer alive until retirement.
The adapter depends on this allocator's private handle layout. The mapper
and composer must keep these handles valid throughout scanout. Format support
depends on the display controller.

For the BGR orders, ADDFB2 is the authoritative test and the import attempts it
first. `ps4_import_framebuffer` registers the buffer directly, and only if the
kernel refuses it does the library fall back to converting each frame into an
ARGB copy. Do not route a BGR target to the converter without trying the direct
import: a kernel whose primary plane advertises those formats can scan the
buffer unchanged, and the DCE8 red and blue crossbars can exchange channels at
scanout time. The earlier conversion path was the measured bottleneck on
Boot 25; the code and host coverage now use direct import first.

Boot 26 recorded 16.42 ms flip intervals in a short post-boot capture. That
boot later panicked during a wake attempt, so the interval is not a sustained
desktop result. Product 27's longer trace contains 58,336 post-boot flips at a
16.72 ms median interval (59.81 Hz), with a 17.40 ms p90. These are kernel
page-flip records, not app-rendered FPS, and the Ruby setup session is not a
desktop benchmark. A kernel without the BGR formats keeps the software
converter fallback, which is host-tested; both paths need a fresh, stable
hardware validation pass.

For raw composer client targets, use one zero-initialized `ps4_client_target`
per slot. Pass the loaded Minigbm AIMapper and the output's display state to
`ps4_import_client_target`. Present the returned framebuffer only on success.
Keep the mapper, display and KMS connection alive until
`ps4_release_client_target` succeeds. Release returns `-EBUSY` while the
framebuffer is queued or active. After a failed import, check `cleanup_error`
and release any populated slot. A GEM close failure requires connection
recovery. The [mapper loader](../hardware/ps4/graphics/mapper_library.cpp) and
[display adapter](../hardware/ps4/graphics/composer_display.cpp) implement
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

## Submission and recovery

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

### Product 33 Slim display fault review

The 702 s capture matched Product 33 by vbmeta digest. No GPU VM fault,
ring timeout, reset, or native tombstone was observed. Automatic GPU recovery
was disabled. The two VMID 15 SAM read/write faults in the combined receiver
log belong to Product 27. Product 33 logged no SAMU initialization.

The driver ignored 48 page-flip interrupts without a submitted flip, 36
while idle and 12 while pending. Those paths return before sending a
completion event. Separately, the last DCE8 sample recorded 83 pending
updates at 16,321 submitted flip interrupts, zero underflow observations
and 16,321 address mismatches. A constant mismatch cannot distinguish a
flash from normal display. Compare the programmed primary, previous and
in-use surfaces at the interrupt and following vblank before changing
buffer retirement. Count matches without recording raw addresses.

At 218.98 s userspace set the CRTC to NOFB. At 293.73 s it restored
1920x1080 at 60 Hz. Clock recovery errors clustered at initial modesets,
this restore and shutdown. No synchronized recording identifies which
events, if any, accompanied brief flashes. Keep the launcher exceptions
separate from the display diagnosis.

### Product 36 first modeset

On the Slim, Product 35 cleared the visible flicker but the initial HDMI
picture wrapped vertically. The Android capture was centered. A display
off/reset cycle restored HDMI alignment at the same mode, pitch and
viewport. The bridge logged training messages both before and after
recovery, so those messages alone do not isolate the cause.

The new Composer path records an active connector route during discovery.
Once the first framebuffer is ready, it disables that inherited CRTC once
before setting the Android mode. It skips the reset when there is no
inherited route or an Android frame is already owned. Host tests exercise
the ioctl order. The first cold boot must establish whether the immediate
disable and modeset reproduce the physical recovery without a delay.

### Product 34 flip completion candidate

Use [the latch patch](../patches/kernel/diagnostic/ack-6.18.21-ps4-flip-latch.patch)
in place of the Product 33 sampler on the same ACK base, retaining the
netconsole ordering patch. The framebuffer address mismatch is not a
completion condition. ACK takes a vblank reference before page_flip_target
and allocates each flip with kzalloc. The driver now retains the event,
reference and prior buffer when a synchronous Liverpool or Gladius head 0
flip interrupt arrives with GRPH_SURFACE_UPDATE_PENDING set. A subsequent
flip interrupt or vblank can finish that deferred work once the bit clears.
The event lock serializes submission and both completion paths. Vblank
alone cannot retire a fresh request.

The host test extracts the patched completion function and simulates IRQ
ordering. It cannot establish register semantics on PS4. On the Slim,
check for "PS4 DCE8 deferred pending flip" followed by "PS4 DCE8 latched"
and continued page flips. Messages are rate limited. If the pending bit
never clears, the flip remains outstanding and presentation may stall.
Check boot animation, setup transitions, repeated Recents, idle and wake
against a simultaneous HDMI recording. Compare with Product 33 if stalls
or frame pacing regress. Preserve the prior diagnostic kernel for rollback.
