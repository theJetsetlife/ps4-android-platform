# PS4 display integration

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
These user-space failures align with the blank/redraw sequence. The completed
product build now includes the missing taskbar dimension and AOSP radio service
declarations; hardware must confirm that they restore the UI. After boot
animation, Product 27's setup trace had a 16.72 ms median flip interval
(59.81 Hz) across about 58,000 flips. This supports a 60 fps target but is not
a sustained desktop measurement. AOSP deliberately caps its built-in fallback
logo at 12 fps to preserve CPU. The current product change packages Ruby's own
60 fps boot animation at `/product/media/bootanimation.zip`, scaled to
841×1080 and centered on a 1920×1080 canvas without stretching. Its archive
and image packaging are being checked now; physical playback and actual
animation cadence remain unverified. The separate bridge sequence near the
later orderly shutdown is not evidence about the setup transition.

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
