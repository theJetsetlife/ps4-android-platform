# Claude handoff for PS4 Android 17

Work in `theJetsetlife/ps4-android-platform` on `main`. Start with
[AGENTS.md](AGENTS.md), [requests.md](requests.md) in full, the
[engineering handoff](docs/HANDOFF.md) and the
[bring-up workflow](.agents/skills/aosp-bringup/SKILL.md).
The [current checkpoint](docs/HANDOFF.md#current-checkpoint) identifies
the source revision, actual build inputs and test scope. The log and
service state determine whether the job is still active.

## First session on the build host

1. Check [job ownership](BUILDING.md#nvme-resume), the latest
   `work/product29.log` and `work/product29-verify.log`, and the user
   services `ps4-product29` and `ps4-verify29`. Keep the NVMe output.
2. Match the running vbmeta digest to the packaging record. Product 28
   diagnostic reached Ruby welcome and exposed launcher, power and Wi-Fi
   failures. Keep the no-SAMU diagnostic kernel. Follow the
   [acceptance checks](docs/HANDOFF.md#product-29-acceptance).
3. Check where the single SSD is connected before choosing diagnostics.
   On the laptop use offline evidence only. On the PS4 use authorized
   runtime diagnostics. Verify the target identity, payloads, loader and
   policy before a clean development install. Preserve the GPT and follow
   the [development storage policy](requests.md#8-validation-and-hardware-authorization-stages).
4. Record the command, commit, result and next action in
   [HANDOFF.md](docs/HANDOFF.md). Update [compiler findings](docs/BUILD-DEPRECATIONS.md)
   from the final log. The [Java compiler candidates](patches/android17/README.md)
   ran in isolation. Check their integration status before reporting results.

## Engineering priorities

- Use the [architecture](docs/ARCHITECTURE.md) for layer boundaries.
  Prioritize RADV, retain RadeonSI/GLES, minigbm and Composer3. Preserve
  equal coverage for Aeolia, Belize and Baikal. Verify [GPU firmware](docs/PS4-GPU-FIRMWARE.md)
  provenance and the Baikal IOMMU detection path before hardware claims.
- Keep [Ruby Desktop 17068098](docs/RUBY-DESKTOP.md) active. Preserve signed
  inputs outside Git. Continue independent kernel and graphics development.
- Discover available MCP services in this session. Use Lightrion for
  Android 17 source discovery and REA for authorized proprietary interface
  work. Check against pinned sources. Consult the [read-only BOOT28 inventory](docs/LEGACY-TOOL-INVENTORY.md)
  before creating new tools. Do not mix ACK 6.18.21 with Linux 7.3.0.
