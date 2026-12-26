# Android 17 DRM Integration & Widevine L3 Feasibility

## 1. Root-Cause Analysis (Missing DRM HAL)

Physical runtime checks on the pre-DRM Product 38 build showed:

- `service list | grep -i drm` returned no results.
- `ps -A | grep -i drm` showed only `com.androidfung.drminfo`.
- `/vendor/bin/hw/` and `/vendor/etc/vintf/` contained no DRM HAL binary or `android.hardware.drm` VINTF fragment.
- `/system/bin/drmserver` was present, yet `MediaDrm` reported zero supported crypto schemes (neither ClearKey nor Widevine).

### Why this happened

1. **Legacy `drmserver` vs. Android 17 `MediaDrm`:** `/system/bin/drmserver` is installed by `build/make/target/product/media_system.mk` (`frameworks/av/drm/drmserver`). It only serves the deprecated `IDrmManagerService` framework and is unrelated to modern `android.media.MediaDrm` / `android.media.MediaCrypto`.
2. **Direct AIDL `IDrmFactory` discovery in Android 17:** In Android 17 (`frameworks/av/drm/libmediadrm/DrmUtils.cpp` and `frameworks/base/media/jni/android_media_MediaDrm.cpp`), there is no separate `mediadrmserver` daemon in `/system/bin`. Apps (`appdomain -isolated_app_all -sdk_sandbox_all`, granted `hal_drm_client` in `system/sepolicy/private/technical_debt.cil`) call `DrmHalAidl` / `CryptoHalAidl` in-process, which queries ServiceManager via `AServiceManager_forEachDeclaredInstance("android.hardware.drm.IDrmFactory", ...)`.
3. **Omitted vendor DRM HAL:** [ps4_android.mk](../device/sony/ps4/ps4_android.mk) intentionally omits `base_vendor.mk` (which pulls in `zygote32` and recovery targets incompatible with this 64-bit-only product) and did not add `android.hardware.drm-service.clearkey` (or `com.android.hardware.drm.clearkey`), so no `android.hardware.drm.IDrmFactory` instance was ever built, declared in VINTF, or started by `init`.

## 2. Native AOSP DRM Architecture Implemented

### Product configuration & upstream modules

- **[device/sony/ps4/ps4_android.mk](../device/sony/ps4/ps4_android.mk):** Adds upstream `android.hardware.drm-service.clearkey` (`frameworks/av/drm/mediadrm/plugins/clearkey/aidl/Android.bp`) to `PRODUCT_PACKAGES` for all build variants (`eng`, `userdebug`, `user`).
- **AIDL interface:** Implements `android.hardware.drm.IDrmFactory/clearkey` version 2 (matching `hardware/interfaces/compatibility_matrices/compatibility_matrix.202604.xml`, which specifies `android.hardware.drm` version `1-2`, `IDrmFactory`, `regex-instance=".*"`). Under AIDL DRM HAL, `IDrmFactory` provides both `createDrmPlugin()` (`IDrmPlugin`) and `createCryptoPlugin()` (`ICryptoPlugin`); `ICryptoFactory` is a legacy HIDL-only interface.
- **Upstream init, VINTF, and base SELinux (no duplicates):**
  - Binary: `/vendor/bin/hw/android.hardware.drm-service.clearkey` (`x86_64`)
  - Init `.rc`: `/vendor/etc/init/android.hardware.drm-service.clearkey.rc` (`class hal`, `user media`, `group mediadrm drmrpc`)
  - VINTF fragment: `/vendor/etc/vintf/manifest/android.hardware.drm-service.clearkey.xml` (`IDrmFactory/clearkey` v2)
  - Storage: `/data/mediadrm` (`0770 mediadrm mediadrm`, created by upstream `system/core/rootdir/init.rc`)
  - Base SELinux: `system/sepolicy/vendor/hal_drm_clearkey.te` (`hal_drm_clearkey_aidl`), `system/sepolicy/vendor/file_contexts`, `system/sepolicy/private/service_contexts` (`android.hardware.drm.IDrmFactory/clearkey u:object_r:hal_drm_service:s0`), and `system/sepolicy/private/hal_drm.te`.

### PS4-specific SELinux interoperability (`sys.use_memfd=true` + `mediaswcodec`)

- **[device/sony/ps4/sepolicy/hal_drm_clearkey.te](../device/sony/ps4/sepolicy/hal_drm_clearkey.te):**
  - Upstream `system/sepolicy/vendor/hal_drm_clearkey.te` grants `mediacodec:fd use`, but PS4 has no hardware `mediacodec` HAL—all Codec2 decoding runs in `mediaswcodec` (`hal_codec2_server`).
  - PS4 Linux 7.3 has no `/dev/ashmem` and AOSP does not enable `policycap memfd_class`, so under `sys.use_memfd=true`, `CryptoHalAidl::setHeap()` / `CryptoPlugin::setSharedBufferBase()` passes `memfd` descriptors labeled as `tmpfs` file types (`ps4_media_fmq_tmpfs`, `appdomain_tmpfs`, `mediaserver_tmpfs`).
  - `hal_drm_clearkey.te` grants the narrowest permissions required for `ICryptoPlugin::setSharedBufferBase()` `mmap()` and Codec2 decryption while preserving SELinux enforcing and MLS isolation:
    - `allow hal_drm_clearkey_aidl hal_codec2_server:fd use;`
    - `allow hal_drm_clearkey_aidl { ps4_media_fmq_tmpfs appdomain_tmpfs mediaserver_tmpfs }:file { getattr map read write };`

## 3. Protected Media & HDMI Pipeline Audit

| Layer | PS4 Android 17 Implementation | Protected / Secure Capability |
| --- | --- | --- |
| `MediaDrm` / `MediaCrypto` | `libmediadrm.so`, `android.hardware.drm-V2-ndk.so`, `android.hardware.drm-service.clearkey` | Software ClearKey (`e2719d58-a985-b3c9-781a-b030af78d30e`), non-secure only (`CryptoPlugin::decrypt` rejects `secure=true`) |
| `MediaExtractor` / `MediaCodec` / Codec2 | `mediaextractor`, `mediaswcodec` (`c2.android.*`), `media.c2.hal.selection=aidl` | Software decoding on AMD Jaguar CPU (`VP9`, `H.264/AVC`, `HEVC`, `AAC`, `Opus`; software `AV1` disabled in [media_codecs.xml](../device/sony/ps4/media_codecs.xml)); no hardware video decoders and no `.secure` decoders |
| Buffer allocation | `android.hardware.graphics.allocator-service.minigbm`, `mapper.minigbm`, `sys.use_memfd=true` | No hardware TEE / protected carveout; standard non-secure DMA-BUF and `memfd` buffers |
| SurfaceFlinger & HWC3 | `android.hardware.graphics.composer3-service.ps4` ([composer_client.cpp](../hardware/ps4/composer/composer_client.cpp)) | Reports `DisplayConnectionType::INTERNAL` so `FLAG_SECURE` UI windows render instead of blacking out; `startHdcpNegotiation()` truthfully returns `EX_UNSUPPORTED` |
| Kernel AMDGPU & HDMI | Linux 7.3.0 (`CONFIG_DRM_AMDGPU=y`, `CONFIG_DRM_DISPLAY_HDCP_HELPER=y`, `CONFIG_DRM_AMD_SECURE_DISPLAY` unset) + Panasonic MN864729 HDMI bridge | Standard unencrypted HDMI output; no Linux HDCP authentication or AMD PSP/SAMU TA display protection advertised |

## 4. Legitimate Widevine L3 Feasibility Investigation

### Authoritative integration pathway

- **Reference x86_64 Android implementations:** Upstream AOSP x86_64 targets (such as `device/google/cuttlefish/shared/device.mk`) pull Widevine from proprietary, non-public partner trees (`vendor/widevine/libwvdrmengine/apex/device/device.mk` and `vendor/google/widevine/cdm/android/level3/generic/widevine_release_level3.mk`), which are absent from public AOSP.
- **Android MediaDrm vs. Browser Widevine CDM:** Desktop/browser Widevine CDMs (`libwidevinecdm.so` for Chromium/Firefox) use the Chromium CDM ABI and are **not** interchangeable with Android's `MediaDrm` HAL (`android.hardware.drm.IDrmFactory/widevine` + `libwvdrmengine` / `com.google.android.widevine` APEX).
- **Software L3 technical feasibility on PS4 (AMD Jaguar x86_64):**
  - **CPU ISA:** Widevine L3 executes entirely in host-CPU software without requiring a hardware TEE (no SAMU/TrustZone dependency). AMD Jaguar (`btver2`) supports `x86_64` up through `SSE4.2`, `AVX`, `AES-NI`, `PCLMULQDQ`, `BMI1`, and `F16C` (no `AVX2`), so an x86_64 Widevine L3 binary targeting baseline `x86_64` / `x86_64-v2` + `AES-NI` is ISA-compatible provided it does not emit unconditional `AVX2` instructions.
  - **HAL, VINTF, SELinux, and storage:** Android 17 already defines `hal_drm_service`, `IDrmFactory` regex instance matching in `compatibility_matrix.202604.xml`, `/data/mediadrm`, and `hal_drm` SELinux policies. A licensed `com.google.android.widevine` vendor APEX or `android.hardware.drm-service.widevine` binary would register `android.hardware.drm.IDrmFactory/widevine` alongside ClearKey, plus a vendor `service_contexts` entry (`android.hardware.drm.IDrmFactory/widevine u:object_r:hal_drm_service:s0`) and persistent vendor storage (`/data/vendor/mediadrm` labeled `mediadrm_vendor_data_file`).
  - **Software OEMCrypto & provisioning:** Widevine L3 requires Google-compiled, obfuscated software `OEMCrypto` + CDM binaries and authorized Widevine provisioning (keybox or field-provisioning credentials issued via Google's Widevine Integration Portal / CWIP program) so the device can obtain a valid device certificate from Google's provisioning servers.

### External licensing and integration blockers

An independent open-source platform developer **cannot** obtain authorized Android Widevine L3 binaries or production provisioning credentials without executing Google's commercial Widevine licensing / OEM integration agreement (or engaging a Certified Widevine Implementation Partner, CWIP):

1. **No public AOSP binaries:** `vendor/widevine` and `vendor/google/widevine` are proprietary and excluded from AOSP.
2. **Provisioning & attestation:** Legitimate provisioning requires Google-issued Widevine device credentials; extracting or transplanting credentials/keyboxes from other devices or images violates licensing and security boundaries and is explicitly out of scope.
3. **Play Integrity:** Uncertified engineering/custom builds with unlocked/orange verified boot and software-only `keymint-service.nonsecure` fail Play Integrity hardware attestation regardless of GSF uncertified-device registration.

## 5. Streaming Service Compatibility Assessment

- **ClearKey:** Independent of Widevine. Validates `MediaDrm` / `MediaCrypto` / `MediaCodec` (`mediaswcodec`) end-to-end using W3C/DASH ClearKey test streams and Android CTS/VTS ClearKey suites.
- **Widevine L3 (if legitimately licensed & integrated later):** Enables non-secure software DRM playback on services that permit L3, generally capped at SD (`480p`/`540p`) or service-specific low-HD limits without HDR/4K.
- **Netflix:** ClearKey does not enable Netflix. Even with Widevine L3, Netflix enforces its own device certification/allowlist and Play Integrity/device-trust checks; uncertified builds without licensed Widevine and Play Integrity will fail or refuse playback, and L3-only devices are capped at SD.
- **Other DRM streaming apps (Disney+, Prime Video, Max, Spotify, YouTube paid/DRM):** Require licensed Widevine (L3 minimum for SD; L1 + hardware TEE + HDCP for HD/4K) and increasingly gate access on Play Integrity (`MEETS_DEVICE_INTEGRITY` / `MEETS_BASIC_INTEGRITY`). Free/unencrypted YouTube and non-DRM media play normally via software VP9/H.264.

## 6. Runtime Verification

Once a build containing these changes is booted on physical PS4 hardware, run:

```bash
./tools/check_drm.sh
```

And, when running CTS/VTS on hardware:

- VTS: `VtsAidlHalDrmTargetTest` (ClearKey AIDL `IDrmFactory` / `IDrmPlugin` / `ICryptoPlugin`)
- CTS: `CtsMediaDrmFrameworkTestCases` (e.g., `MediaDrmClearkeyTest`)
