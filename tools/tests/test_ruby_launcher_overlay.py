"""Run with PS4_TEST_OUT pointing to the built Android OUT_DIR."""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


@unittest.skipUnless(os.getenv("PS4_TEST_OUT"), "requires a built Ruby product")
class RubyLauncherOverlayTest(unittest.TestCase):
    def test_setup_progress_dimension_is_packed_for_desktop(self):
        out = Path(os.environ["PS4_TEST_OUT"]).resolve()
        system = out / "target/product/ps4/system"
        framework = subprocess.check_output(
            [out / "host/linux-x86/bin/aapt2", "dump", "resources",
             system / "framework/framework-res.apk"], text=True)
        self.assertRegex(
            framework,
            r"resource 0x010501d5 dimen/indeterminate_progress_alpha_04\n"
            r"\s+\(\) 2\.000000dp")

    def test_private_framework_references(self):
        out = Path(os.environ["PS4_TEST_OUT"]).resolve()
        host = out / "host/linux-x86/bin"
        system = out / "target/product/ps4/system"
        launcher = system / "system_ext/priv-app/NexusLauncherRelease/NexusLauncherRelease.apk"
        overlay = system / "system_ext/overlay/Ps4RubyLauncherOverlay.apk"
        framework = subprocess.check_output(
            [host / "aapt2", "dump", "resources", system / "framework/framework-res.apk"],
            text=True)
        expected = {
            "config_wallpaperMaxScale": "config_wallpaperMaxScale",
            "taskbar_phone_rounded_corner_content_margin": "rounded_corner_content_padding",
            "taskbar_phone_size": "navigation_bar_frame_height",
            "taskbar_size": "taskbar_frame_height",
            "taskbar_stashed_size": "taskbar_stashed_size",
        }
        with tempfile.TemporaryDirectory() as tmp:
            mapping = Path(tmp) / "launcher.idmap"
            subprocess.run([host / "idmap2", "create", "--target-apk-path", launcher,
                            "--overlay-apk-path", overlay, "--idmap-path", mapping,
                            "--policy", "public", "--policy", "system"], check=True)
            for key, name in expected.items():
                with self.subTest(key=key):
                    result = subprocess.check_output(
                        [host / "idmap2", "lookup", "--idmap-path", mapping,
                         "--config", "", "--resid", "dimen/" + key], text=True)
                    match = re.search(r"dataType=0x01 data=(0x[0-9a-f]+)", result)
                    self.assertIsNotNone(match, result)
                    resource = rf"resource {match[1]} dimen/{name}\n"
                    if key == "config_wallpaperMaxScale":
                        resource += r"\s+\(\) 1\.10*\n"
                    self.assertIsNotNone(re.search(resource, framework), result)

    def test_ac_only_systemui(self):
        out = Path(os.environ["PS4_TEST_OUT"]).resolve()
        system = out / "target/product/ps4/system"
        aapt = out / "host/linux-x86/bin/aapt2"
        framework = subprocess.check_output(
            [aapt, "dump", "resources", system / "framework/framework-res.apk"], text=True)
        ui = subprocess.check_output(
            [aapt, "dump", "resources", system / "system_ext/priv-app/SystemUI/SystemUI.apk"],
            text=True)
        excluded = re.search(
            r"array/config_statusBarIconsToExclude\n\s+\(\) \(array\) size=\d+\n\s+\[([^]]*)\]", ui)
        self.assertIsNotNone(excluded)
        for slot in ("rotate", "headset", "battery"):
            name = re.search(rf"resource (0x[0-9a-f]+) string/status_bar_{slot}\n", framework)
            self.assertIsNotNone(name, slot)
            self.assertIn("@" + name[1], excluded[1], slot)
        policy = (system / "vendor/etc/selinux/vendor_sepolicy.cil").read_text()
        self.assertIn('(genfscon sysfs "/devices/platform/ps4-desktop-power/power_supply/ps4-ac" '
                      '(u object_r sysfs_batteryinfo ', policy)

    def test_local_search_and_navigation(self):
        out = Path(os.environ["PS4_TEST_OUT"]).resolve()
        system = out / "target/product/ps4/system"
        aapt = out / "host/linux-x86/bin/aapt2"
        framework = subprocess.check_output(
            [aapt, "dump", "resources", system / "framework/framework-res.apk"], text=True)
        self.assertRegex(framework, r'string/config_defaultSearchUiService[^\n]*\n'
                         r'\s+\(\) "org\.ps4android\.search/\.LocalSearchService"')
        self.assertRegex(framework, r'integer/config_navBarInteractionMode[^\n]*\n'
                         r'\s+\(\) 2\b')
        apk = system / "system_ext/app/Ps4LocalSearch/Ps4LocalSearch.apk"
        tree = subprocess.check_output(
            [aapt, "dump", "xmltree", apk, "--file", "AndroidManifest.xml"], text=True)
        for required in ("org.ps4android.search", ".LocalSearchService",
                         "android.permission.MANAGE_SEARCH_UI",
                         "android.service.search.SearchUiService"):
            self.assertIn(required, tree)
        self.assertNotIn("android.permission.INTERNET", tree)
