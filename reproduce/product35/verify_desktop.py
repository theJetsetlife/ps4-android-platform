"""Validate desktop policy from a packed PS4 system image."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

FLAGS = {
    "framework/framework-res.apk": ("isDesktopModeSupported", "enterDesktopByDefaultOnFreeformDisplay",
                                    "showNavigationBar", "showHomeBehindDesktop"),
    "system_ext/priv-app/SystemUI/SystemUI.apk": ("useDesktopStatusBar", "statusBarTapToExpandShade",
                                                "enableHideNotificationsShadeOnAllAppsKey"),
}
LAUNCHER = "system_ext/priv-app/NexusLauncherRelease/NexusLauncherRelease.apk"
OVERLAY = "system_ext/overlay/Ps4RubyLauncherOverlay.apk"


def verify(out):
    host = out / "host/linux-x86/bin"
    image = out / "target/product/ps4/system.img"

    def packed(name):
        return subprocess.check_output(["dump.erofs", "--cat", "--path=/system/" + name, image])

    settings = ET.fromstring(packed("vendor/etc/display_settings.xml"))
    if (settings.find("config[@identifier='1']") is None or
            settings.find("display[@name='port:0'][@windowingMode='5']") is None):
        raise ValueError("Freeform display policy missing on HDMI port 0")
    with tempfile.TemporaryDirectory() as td:
        for name, flags in FLAGS.items():
            apk = Path(td) / Path(name).name
            apk.write_bytes(packed(name))
            table = subprocess.check_output([host / "aapt2", "dump", "resources", apk], text=True)
            for flag in flags:
                if not re.search(r"bool/config_" + flag + r"\n\s+\(\) true\b", table):
                    raise ValueError(f"{name}: missing or false config_{flag}")
        target, overlay, mapping = (Path(td) / name for name in ("target.apk", "overlay.apk", "idmap"))
        target.write_bytes(packed(LAUNCHER))
        overlay.write_bytes(packed(OVERLAY))
        subprocess.run([host / "idmap2", "create", "--target-apk-path", target, "--overlay-apk-path",
                        overlay, "--idmap-path", mapping, "--policy", "public", "--policy", "system"],
                       check=True)
        for name in ("desktop_form_factor", "apps_list_pref_two_lines_toggle",
                     "pref_add_icon_to_home_default", "reduce_workspace_blur_usage"):
            expected = "false" if name == "pref_add_icon_to_home_default" else "true"
            result = subprocess.check_output([host / "idmap2", "lookup", "--idmap-path", mapping,
                                              "--config", "", "--resid", "bool/" + name], text=True)
            if "value=" + expected not in result:
                raise ValueError(f"{name}: {result}")
    print("Verified packed HDMI policy, framework, SystemUI and launcher resource mappings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    verify(parser.parse_args().out.resolve(strict=True))
