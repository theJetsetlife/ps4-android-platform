# Local OTA testing

This guide is only for isolated testing of the existing updater. It does not
install the current major modification, which is delivered as a full-disk raw
image flashed to an SSD; see [FLASHING-README.md](../FLASHING-README.md). The
Settings updater remains available for later compatible releases.

This workflow exercises the updater's manifest, resumable download, checksum,
and A/B installation path without publishing a test package. The HTTP server
binds only to host loopback. The PS4 reaches it through `adb reverse`, so no
workstation LAN address is stored in the app, manifest, or release.

## Prepare the candidate

Use the unsigned `dev` manifest and the full A/B OTA ZIP for the same candidate.
The preparation tool stages the ZIP in a dedicated directory (using a hard link
when possible), updates its size and SHA-256, points its URL at loopback, removes
incremental entries, and writes `manifest-dev.json`. It refuses signed manifests
and non-`dev` channels because changing a signed payload would invalidate its
signature.

```sh
test_root=/path/to/private/ota-test-root
python3 -B tools/prepare_local_ota.py \
  --manifest /path/to/candidate/manifest-dev.json \
  --ota /path/to/candidate/FULL_OTA_FILENAME_FROM_MANIFEST \
  --output-dir "$test_root"
python3 -B tools/ota_test_server.py --root "$test_root"
```

Keep the staging directory outside Git and put only the test manifest and OTA
ZIP in it. The server is read only, does not list directories or accept uploads,
and supports `HEAD` and single byte-range requests for download resume.

## Connect the PS4

Start the UDP 6666 netconsole capture first. With it running, connect to the
PS4 over ADB and create the reverse port mapping:

```sh
adb -s PS4_SERIAL reverse tcp:8765 tcp:8765
adb -s PS4_SERIAL reverse --list
```

Replace `FULL_OTA_FILENAME_FROM_MANIFEST` with the exact value in
`full_package.filename`, and `PS4_SERIAL` with the serial shown by `adb devices`.

In **Settings → System → System update → Configure OTA endpoint**, set:

```text
http://127.0.0.1:8765/manifest-%s.json
```

Select the `dev` channel, then check for updates. The updater's Android network
security config denies cleartext HTTP generally and permits it only for
`127.0.0.1`. HTTPS endpoints remain unchanged. Recreate the ADB reverse mapping
after any device reboot or ADB reconnect, with netconsole already running.

## Verify the install

Use a candidate whose `build_utc` is newer than the installed build and whose
fingerprint differs. The updater's downgrade and sequence checks remain active;
the local test path does not bypass them. Confirm the manifest describes the
expected candidate before starting the download.

Before the download, turn off **Automatically check for updates**.
The updater requires an explicit manual restart after applying an OTA. Monitor
netconsole and ADB through download and installation. When UpdateEngine reports
that the package is applied and waiting for reboot, stop there. Do not reboot
until the operator explicitly says to. After that authorization, reboot through
the PS4 kexec path. When Android returns, verify the new fingerprint, active A/B slot,
green verified-boot state, completed boot, and successful slot marking. Confirm
the updater records the new boot in its history. Keep the corresponding GitHub
release in draft until those checks pass.

The local unsigned manifest is for `eng` development builds only. Do not
publish it or replace a signed release manifest with it.
