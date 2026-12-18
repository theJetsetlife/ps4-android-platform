# Claude handoff for PS4 Android 17

Work in `theJetsetlife/ps4-android-platform` on `main`. Start with
[AGENTS.md](AGENTS.md), [requests.md](requests.md) in full, the
[engineering handoff](docs/HANDOFF.md) and the
[bring-up workflow](.agents/skills/aosp-bringup/SKILL.md).
The [current checkpoint](docs/HANDOFF.md#current-checkpoint) identifies
the source revision, actual build inputs and test scope. The log and
service state determine whether the job is still active.

## First session on the build host

1. Check [job ownership](BUILDING.md#nvme-resume), the latest start and
   exit lines in `work/product13.log` and the active build processes.
   Keep the NVMe output and avoid a second Soong job. The original
   `droid` target passed. Use the [image targets](BUILDING.md#incremental-image-build)
   for this repair.
2. Match the boot's vbmeta digest to its packaging record. The Baikal
   capture from 11:17 Pacific reached writable metadata and userdata.
   The [crash evidence](docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts)
   identifies AudioServer, SurfaceFlinger and Gatekeeper failures. Check
   the [SAMU sequence](docs/BOOT-INTEGRATION.md#checking-a-samu-discovery-fault)
   independently of Android crashes.
3. Verify the installed and packed payloads, the loader files and the
   compiled policy. Preserve the external SSD's existing GPT, metadata
   and userdata on updates. Physical actions need separate authorization.
   The first hardware milestone is the startup menu.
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
