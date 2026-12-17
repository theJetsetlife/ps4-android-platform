# Claude handoff for PS4 Android 17

Work in `theJetsetlife/ps4-android-platform` on `main`. Start with
[AGENTS.md](AGENTS.md), [requests.md](requests.md) in full, the
[engineering handoff](docs/HANDOFF.md) and the
[bring-up workflow](.agents/skills/aosp-bringup/SKILL.md).
The handoff owns current status. Check local processes and logs before
acting on any snapshot.

## First session on the build host

1. Run the [read-only job checks](BUILDING.md#nvme-resume). A user service
   handles the Mesa rebuild, product build and verification.
   Do not start another build or rerun the local migration script.
   The log's `Product10 exit` line is authoritative. An unloaded unit
   reports success but means the outcome is unknown. Run any later
   `lunch` or `m` only through the [output mapping](BUILDING.md#output-directory-for-every-build),
   never in the checkout's default `out`.
   If the host is unavailable, report that live state is unknown.
2. Follow the first failed action in the log. An interrupt in product8
   was intentional. Preserve both trees, logs, caches and the dirty ACK
   and AOSP checkouts. Check free space before and after builds.
3. For the Android 17 x86-64 product, verify `boot.img`, `ramdisk.img`,
   `init_boot.img` and `system.img` against the staged inputs.
   [Boot acceptance](docs/BOOT-INTEGRATION.md) also requires a confirmed
   loader, fstab, partition mapping and AVB trust chain. Keep security
   controls intact. No hardware writes or tests are part of this handoff.
4. Record the command, commit, result and next action in
   [HANDOFF.md](docs/HANDOFF.md). Update [compiler findings](docs/BUILD-DEPRECATIONS.md)
   from the final log and fix warnings at their source.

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
