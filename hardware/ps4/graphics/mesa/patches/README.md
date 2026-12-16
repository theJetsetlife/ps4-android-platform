# PS4 Mesa overlay for Android 17

`ps4-mesa-android17-875160.patch` is a source overlay for the Android 17 manifest revision `0f75e1b6c1a74142563cebbc254004c984893892`, whose `external/mesa3d` project is pinned at `875160ed32cc5bc32777fa04870a0a57ed38c987`.

The overlay is based on source-level review of `blue0x1/PS4-Multiboot` revision `5ddf74610c054a4e66ab847cf7ad99c47eb87064` and independently inspected PS4 GPU identifiers and register behavior. That reference repository is GPL-2.0; no reference implementation code is copied verbatim. This patch is a separate, hand-adapted change against the pinned Mesa tree. Its source changes register the PS4 Liverpool/Gladius PCI IDs, select the PS4 GFX7 family details, disable RADV HiZ for those families, select MUBUF addressing instead of FLAT global addressing in ACO, and apply the Gladius multi-VGT register workarounds in RADV and RadeonSI.

The unexplained RADV meta fast-clear predication hunk in the reference patch was excluded because the reviewed evidence did not establish its failure mechanism. The overlay still requires compilation and physical PS4 validation; a successful userspace build does not establish GPU execution, display scanout, or Android presentation correctness.

`provenance.py` applies this exact patch idempotently and records its SHA-256. It refuses to build if the pinned manifest/Mesa revisions differ or if the Mesa working diff is not exactly this overlay.
