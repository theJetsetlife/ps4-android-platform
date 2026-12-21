"""Validate Ruby 17068098 private boolean references against the installed framework."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

# Numeric references in NexusLauncherRelease's two DEX files, resolved by
# name against Ruby 17068098 framework-res.apk.
RUBY = {
    0x01110071: "config_canInternalDisplayHostDesktops",
    0x0111018A: "config_enableAppLaunchBlur",
    0x0111018F: "config_enableBlurExpansion",
    0x011101BD: "config_enableSurfaceShadow",
    0x011101D6: "config_enterDesktopByDefaultOnFreeformDisplay",
    0x011101E8: "config_freshStartOnReboot",
    0x01110208: "config_isDesktopModeDevOptionSupported",
    0x01110209: "config_isDesktopModeSupported",
    0x0111027B: "config_searchAllEntrypointsEnabledDefault",
    0x0111028A: "config_showHomeBehindDesktop",
}


# Preserve the displaced cp2a names as well. Failing to reserve these slots
# can cause an unrelated private resource to move when aapt2 assigns IDs.
DISPLACED = {
    0x0111006E: "config_carDockEnablesAccelerometer",
    0x0111017C: "config_enableFailedAuthLockToggle",
    0x01110180: "config_enableGeolocationTimeZoneDetection",
    0x011101C5: "config_force_phone_globals_creation",
    0x011101F2: "config_letterboxIsEnabledForTranslucentActivities",
    0x011101F3: "config_letterboxIsHorizontalReachabilityEnabled",
    0x01110263: "config_silenceSensorAvailable",
    0x01110272: "config_softwareLskfRateLimiterEnforcing",
    0x01110315: "config_enable_a11y_magnification_single_panning",
    0x01110316: "config_honor_data_retry_timer_for_emergency_network",
}


def check(table):
    resolved = {int(id_hex, 16): name for id_hex, name in
                re.findall(r"resource 0x([0-9a-fA-F]+) bool/(\w+)", table)}
    for number, name in (RUBY | DISPLACED).items():
        if resolved.get(number) != name:
            raise ValueError(f"{number:#010x} expected {name}, found {resolved.get(number)}")
        if re.search(rf"resource {number:#010x} bool/{name} .*PUBLIC", table):
            raise ValueError(f"unexpected public resource {name}")
    print(f"Resolved {len(RUBY)} launcher and {len(DISPLACED)} displaced private IDs")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    out = args.out.resolve(strict=True)
    image = out / "target/product/ps4/system.img"
    with tempfile.TemporaryDirectory() as folder:
        apk = Path(folder) / "framework-res.apk"
        with apk.open("wb") as stream:
            subprocess.run(["dump.erofs", "--cat", "--path=/system/framework/framework-res.apk",
                            image], stdout=stream, check=True)
        check(subprocess.check_output([out / "host/linux-x86/bin/aapt2", "dump", "resources", apk],
                                      text=True))
    desktop = Path(__file__).resolve().parents[1] / "product35/verify_desktop.py"
    subprocess.run(["python3", "-B", desktop, out], check=True)


if __name__ == "__main__":
    main()
