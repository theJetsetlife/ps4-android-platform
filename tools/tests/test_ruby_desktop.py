"""Exercise the product fragment without staging proprietary inputs."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


class RubyDesktopTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        board = Path("device/sony/ps4")
        source = Path(__file__).resolve().parents[2] / board
        self.ruby = self.root / board / "ruby"
        self.ruby.mkdir(parents=True)
        shutil.copy(source / "ps4_android.mk", self.ruby.parent)
        self.paths = [line.split()[1] for line in (source / "ruby/17068098.sha256").read_text().splitlines()]
        self.library_paths = [line.split()[1] for line in
                              (source / "ruby/17068098-libraries.sha256").read_text().splitlines()]
        self.assertEqual(len(self.paths), 4)
        bp = (source / "ruby/Android.bp").read_text()
        for path in self.paths:
            self.assertIn('"inputs/' + path + '"', bp)
        overlay = source / "ruby/overlay/frameworks/base/core/res/res/values/config.xml"
        resources = {e.get("name"): e.text for e in ET.parse(overlay).getroot()}
        self.assertEqual(resources["config_secondaryHomePackage"], "com.google.android.apps.nexuslauncher")
        self.assertEqual(resources["config_recentsComponentName"],
                         resources["config_secondaryHomePackage"] + "/com.android.quickstep.RecentsActivity")
        (self.root / "Makefile").write_text(
            "TARGET_COPY_OUT_SYSTEM := system\n"
            "include device/sony/ps4/ps4_android.mk\n"
            "all:\n\t@echo $(PRODUCT_PACKAGES) $(PRODUCT_PACKAGES_DEBUG) $(PRODUCT_SYSTEM_PROPERTIES) $(PRODUCT_PRODUCT_PROPERTIES) $(PRODUCT_PACKAGE_OVERLAYS) $(PRODUCT_COPY_FILES)\n"
        )

    def evaluate(self, *variables):
        return subprocess.run(["make", "-s", *variables], cwd=self.root,
                              capture_output=True, text=True)

    def test_user_facing_desktop_identity_and_ac_status_icon(self):
        source = Path(__file__).resolve().parents[2] / "device/sony/ps4"
        product = (source / "ps4_android.mk").read_text()
        board = (source / "BoardConfig.mk").read_text()
        self.assertIn("PRODUCT_MODEL := PlayStation 4", product)
        self.assertIn("PRODUCT_NAME := ps4_android", product)
        self.assertIn("PRODUCT_DEVICE := ps4", product)
        self.assertIn("PRODUCT_USE_HSUM := true", product)
        self.assertIn("PRODUCT_CHARACTERISTICS := desktop", product)
        self.assertIn("large_screen_common.mk", product)
        self.assertIn("product/handheld_product.mk", product)
        self.assertNotIn("product/telephony_product.mk", product)
        self.assertNotIn("product/aosp_product.mk", product)
        self.assertIn("TARGET_SCREEN_DENSITY := 160", board)

        status_bar = source / "overlay/frameworks/base/packages/SystemUI/res/values/config.xml"
        root = ET.parse(status_bar).getroot()
        values = {item.text for item in root.find("string-array")}
        self.assertEqual(values, {
            "@*android:string/status_bar_rotate",
            "@*android:string/status_bar_headset",
            "@*android:string/status_bar_battery",
        })

    def test_hdmi_desktop_and_taskbar(self):
        device = Path(__file__).resolve().parents[2] / "device/sony/ps4"
        display = ET.parse(device / "display_settings.xml")
        self.assertEqual(display.find("config").get("identifier"), "1")
        self.assertEqual(display.find("display[@name='port:0']").get("windowingMode"), "5")
        for path, names in (
            ("overlay/frameworks/base/core/res/res/values/config.xml",
             ["config_isDesktopModeSupported", "config_enterDesktopByDefaultOnFreeformDisplay",
              "config_showNavigationBar", "config_showHomeBehindDesktop"]),
            ("overlay/frameworks/base/packages/SystemUI/res/values/config.xml",
             ["config_useDesktopStatusBar", "config_statusBarTapToExpandShade",
              "config_enableHideNotificationsShadeOnAllAppsKey"]),
        ):
            values = ET.parse(device / path)
            for name in names:
                with self.subTest(resource=name):
                    self.assertEqual(values.findtext(f"bool[@name='{name}']"), "true")

    def test_ruby_desktop_launcher_defaults(self):
        device = Path(__file__).resolve().parents[2] / "device/sony/ps4"
        overlay = ET.parse(device / "ruby/launcher-overlay/res/values/bools.xml")
        for name, expected in {
            "desktop_form_factor": "true",
            "apps_list_pref_two_lines_toggle": "true",
            "pref_add_icon_to_home_default": "false",
            "reduce_workspace_blur_usage": "true",
        }.items():
            with self.subTest(resource=name):
                self.assertEqual(overlay.findtext(f"bool[@name='{name}']"), expected)

    def test_unstaged_product_keeps_default(self):
        result = self.evaluate()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("NexusLauncherRelease", result.stdout)
        self.assertNotIn("ruby/overlay", result.stdout)
        for token in ("fw.max_users=2", "setupwizard.theme=glif_expressive", "Ps4RubyLauncherOverlay",
                      "Ps4LocalSearch"):
            self.assertNotIn(token, result.stdout.split())
        self.assertNotIn("privapp-permissions-ps4-ruby", result.stdout)

    def test_adb_auth_switch_is_explicit_and_variant_scoped(self):
        eng_default = self.evaluate("TARGET_BUILD_VARIANT=eng")
        self.assertEqual(eng_default.returncode, 0, eng_default.stderr)
        self.assertIn("ro.adb.secure=0", eng_default.stdout.split())
        self.assertIn("service.adb.tcp.port=5555", eng_default.stdout.split())

        for variant in ("eng", "userdebug", "user"):
            with self.subTest(variant=variant):
                authenticated = self.evaluate(f"TARGET_BUILD_VARIANT={variant}",
                                              "PS4_ADB_AUTH_REQUIRED=true")
                self.assertEqual(authenticated.returncode, 0, authenticated.stderr)
                # Android's gen_build_prop.py adds the line to user builds itself.
                self.assertEqual(authenticated.stdout.split().count("ro.adb.secure=1"),
                                 0 if variant == "user" else 1)
                self.assertIn("service.adb.tcp.port=5555", authenticated.stdout.split())
                self.assertNotIn("ro.adb.secure=0", authenticated.stdout.split())

        for variant in ("eng", "userdebug"):
            with self.subTest(variant=variant):
                debug = self.evaluate(f"TARGET_BUILD_VARIANT={variant}").stdout.split()
                self.assertIn("ro.adb.secure=0", debug)
                self.assertIn("persist.adb.tcp.port=5555", debug)
                self.assertIn("ps4-bootlog", debug)

        user = self.evaluate("TARGET_BUILD_VARIANT=user")
        self.assertEqual(user.returncode, 0, user.stderr)
        self.assertFalse([w for w in user.stdout.split() if w.startswith("ro.adb.secure")])
        for token in ("ro.adb.secure=0", "persist.adb.tcp.port=5555", "ps4-bootlog"):
            self.assertNotIn(token, user.stdout.split())
        # Every variant must be able to install module updates.
        self.assertIn("apexd.config.use_fiemap=false", user.stdout.split())

        no_auth = self.evaluate("TARGET_BUILD_VARIANT=user", "PS4_ADB_AUTH_REQUIRED=false")
        self.assertNotEqual(no_auth.returncode, 0)
        self.assertIn("only supported on eng/userdebug builds", no_auth.stderr)

    def test_kernel_loglevel_is_variant_scoped(self):
        source = Path(__file__).resolve().parents[2] / "device/sony/ps4"
        shutil.copy(source / "BoardConfig.mk", self.ruby.parent)
        (self.ruby.parent / "native-bridge").mkdir()
        (self.ruby.parent / "native-bridge/BoardConfig.mk").write_text("")
        board = self.root / "board.mk"
        board.write_text("include device/sony/ps4/BoardConfig.mk\n"
                         "all:\n\t@echo $(BOARD_KERNEL_CMDLINE)\n")
        for variant, level in (("eng", "8"), ("userdebug", "8"), ("user", "7")):
            for on_tv in ("", "true"):
                with self.subTest(variant=variant, on_tv=on_tv):
                    result = subprocess.run(["make", "-s", "-f", board.name,
                                             f"TARGET_BUILD_VARIANT={variant}",
                                             f"PS4_KERNEL_LOG_ON_TV={on_tv}"],
                                            cwd=self.root, capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    words = result.stdout.split()
                    self.assertEqual([w for w in words if w.startswith("loglevel=")],
                                     ["loglevel=" + level])
                    self.assertFalse(any(w.startswith(("netconsole=", "ip=")) for w in words))
                    # Preserve mode setting and silence the framebuffer and cursor.
                    self.assertIn("console=tty0", words)
                    for arg in ("ps4_silent_hdmi", "vt.color=0x00", "vt.global_cursor_default=0"):
                        self.assertEqual(arg in words, on_tv != "true")

    def test_only_complete_matching_inputs_select_overlay(self):
        digest = hashlib.sha256(b"test").hexdigest()
        (self.ruby / "17068098.sha256").write_text(
            "".join(f"{digest}  {p}\n" for p in self.paths))
        (self.ruby / "17068098-libraries.sha256").write_text(
            "".join(f"{digest}  {p}\n" for p in self.library_paths))
        for path in self.paths + self.library_paths:
            apk = self.ruby / "inputs" / path
            apk.parent.mkdir(parents=True)
            apk.write_bytes(b"test")
        result = self.evaluate()
        self.assertEqual(result.returncode, 0, result.stderr)
        for path in self.paths:
            self.assertIn(Path(path).stem, result.stdout.split())
        self.assertIn("device/sony/ps4/ruby/overlay", result.stdout)
        for token in ("fw.max_users=2", "setupwizard.theme=glif_expressive", "Ps4RubyLauncherOverlay",
                      "Ps4LocalSearch"):
            self.assertIn(token, result.stdout.split())
        for part in ("product", "system_ext"):
            self.assertIn(f"privapp-permissions-ps4-ruby-{part}.xml", result.stdout.split())
        self.assertIn("vendor.google.libraries.desktop.serviceability.xml", result.stdout.split())
        self.assertIn("system/framework/vendor.google.libraries.desktop.serviceability.jar", result.stdout)
        library = self.ruby / "inputs" / self.library_paths[0]
        library.write_bytes(b"changed")
        self.assertNotEqual(self.evaluate().returncode, 0)
        library.unlink()
        self.assertNotEqual(self.evaluate().returncode, 0)
        library.write_bytes(b"test")
        apk = self.ruby / "inputs" / self.paths[-1]
        apk.write_bytes(b"changed")
        self.assertNotEqual(self.evaluate().returncode, 0)
        apk.unlink()
        self.assertNotEqual(self.evaluate().returncode, 0)

    def test_partition_permission_scope(self):
        source = Path(__file__).resolve().parents[2] / "device/sony/ps4/ruby"
        expected = {
            "product": {
                "com.google.android.setupwizard": (13, 18),
                "com.google.android.factory.taskmanager": (2, 0),
            },
            "system_ext": {
                "com.google.android.desktop.identity.login": (3, 0),
                "com.google.android.desktop.setupwizard": (9, 4),
                "com.google.android.apps.nexuslauncher": (12, 10),
            },
        }
        for part, packages in expected.items():
            root = ET.parse(source / f"privapp-permissions-ps4-ruby-{part}.xml").getroot()
            self.assertEqual(root.tag, "permissions")
            self.assertCountEqual((app.get("package") for app in root), packages.keys())
            for app in root:
                self.assertEqual(app.tag, "privapp-permissions")
                grants = {p.get("name") for p in app.findall("permission")}
                denied = {p.get("name") for p in app.findall("deny-permission")}
                self.assertEqual(len(app), len(grants | denied))
                self.assertEqual((len(grants), len(denied)), packages[app.get("package")])
                for name in ("MASTER_CLEAR", "READ_WIFI_CREDENTIAL", "REBOOT", "SHUTDOWN"):
                    self.assertNotIn("android.permission." + name, grants)

    def test_serviceability_library_registration(self):
        source = Path(__file__).resolve().parents[2] / "device/sony/ps4/ruby"
        root = ET.parse(source / "vendor.google.libraries.desktop.serviceability.xml").getroot()
        library, = root.findall("library")
        self.assertEqual(library.get("name"), "vendor.google.libraries.desktop.serviceability")
        self.assertEqual(library.get("file"),
                         "/system/framework/vendor.google.libraries.desktop.serviceability.jar")
