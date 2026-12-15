# PS4 Android Platform

An independent Android 17 desktop port for original, Slim and Pro PS4 systems.
The intended Android product is `ps4_android` and the device is `ps4`.
The first component merges display synchronization fences on x86-64 Jaguar.
It borrows input descriptors and transfers ownership of the result to the caller.
See [build instructions](BUILDING.md). Integration with the display HAL and hardware testing remain open.

The scanout library registers single-plane linear XRGB8888, ARGB8888, XBGR8888 or ABGR8888
buffers on a DRM device supporting explicit framebuffer modifiers. The allocator
owns the GEM handle. The caller must retire the framebuffer before removal.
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
topology change. Drain pending flips and tear down the old display before
rediscovery. Keep the connection-wide event cookie increasing across probes.
Supply a framebuffer of the selected size. The selector prefers a
progressive sink-preferred mode, then the highest refresh rate at that size.
Call `ps4_present_hdmi` with the same timing until a mode change. A return of
1 means SETCRTC completed synchronously. A return of 0 requires a matching
flip event. If a same-mode event flip returns EINVAL, the library tries
SETCRTC and remembers that path only after success. Hardware validation remains pending.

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
and composer still need to supply and manage these handles. Format support
depends on the display controller.

For raw composer client targets, use one zero-initialized `ps4_client_target`
per slot. Pass the loaded Minigbm AIMapper and the output's display state to
`ps4_import_client_target`. Present the returned framebuffer only on success.
Keep the mapper, display and KMS connection alive until
`ps4_release_client_target` succeeds. Release returns `-EBUSY` while the
framebuffer is queued or active. After a failed import, check `cleanup_error`
and release any populated slot. A GEM close failure requires connection
recovery. The composer service still needs to load the mapper and drive these
calls from its client-target cache.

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
slot structures. A sole DRM reader can use `ps4::waitForTarget` with a
positive timeout and the submitted cookie outside composer locks. Timeout
keeps the flip pending. Continue dispatching late events before releasing
buffers. The legacy flip event provides no Android sync-file present fence.

If a DRM connection must be abandoned after an event error, stop its event
reader and close every descriptor sharing that DRM file description. Then
call `ps4_clear_closed_targets` to release the mapper imports. Retry any
failed release before discarding the cache. Rediscover the output and
initialize a fresh cache for the new connection.
